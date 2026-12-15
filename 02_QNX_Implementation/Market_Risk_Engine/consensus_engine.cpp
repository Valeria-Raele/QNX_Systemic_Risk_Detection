#include "consensus_engine.hpp"
#include "math_calendar_utils.hpp"

#include <algorithm>
#include <cmath>
#include <map>
#include <set>
#include <stdexcept>
#include <tuple>
#include <utility>

namespace b13
{

DistributionThresholds compute_distribution_thresholds(const std::vector<double>& values)
{
    std::vector<double> v;
    v.reserve(values.size());
    for (double val : values)
    {
        if (is_finite(val))
        {
            v.push_back(val);
        }
    }

    DistributionThresholds out;
    if (v.empty())
    {
        out.n_observations = 0;
        out.extreme_method = "Not estimable";
        return out;
    }

    const double mu = mean_valid(v);
    const double sd = (v.size() >= 2) ? std_ddof1(v) : nan_val();
    const double q1 = quantile_linear(v, 0.25);
    const double q3 = quantile_linear(v, 0.75);
    const double iqr = q3 - q1;

    const bool has_sd = (v.size() >= 3 && is_finite(sd) && sd > 0.0);
    const double peak_thr = has_sd ? (mu + 2.0 * sd) : nan_val();
    const double three_sigma = has_sd ? (mu + 3.0 * sd) : nan_val();
    const double tukey_thr = (has_sd && iqr > 0.0) ? (q3 + 3.0 * iqr) : nan_val();
    const double extreme_thr = is_finite(tukey_thr) ? tukey_thr : three_sigma;

    std::string method = "Not estimable";
    if (is_finite(tukey_thr))
    {
        method = "Tukey Q3 + 3 IQR";
    }
    else if (is_finite(three_sigma))
    {
        method = "Mean + 3 sigma (IQR = 0)";
    }

    out.n_observations = static_cast<int>(v.size());
    out.mean_absolute_pp = mu;
    out.std_absolute_pp = sd;
    out.peak_threshold_pp = peak_thr;
    out.three_sigma_pp = three_sigma;
    out.tukey_outer_pp = tukey_thr;
    out.extreme_threshold_pp = extreme_thr;
    out.extreme_method = method;
    return out;
}

ConsensusEngineOutput build_old_rules_price_adjusted_consensus(
    const RawTables& raw,
    const std::vector<std::string>& tickers)
{
    const std::set<std::string> ticker_set(tickers.begin(), tickers.end());

    // Validate consensus uniqueness & portfolio membership
    std::set<std::pair<std::string, std::string>> cons_keys;
    for (const auto& r : raw.active_etf_consensus)
    {
        if (!cons_keys.emplace(r.alert_date, r.asset_ticker).second)
        {
            throw std::runtime_error("Duplicate BOX 5 consensus for date/asset.");
        }
        if (ticker_set.find(r.asset_ticker) == ticker_set.end())
        {
            throw std::runtime_error("BOX 5 consensus contains assets outside the BOX 13 portfolio.");
        }
    }

    // Validate price-adjusted events uniqueness, In_Top50 filter, and membership
    std::set<std::tuple<std::string, std::string, std::string>> pe_keys;
    std::vector<PaWeightEventRow> pe_filtered;
    pe_filtered.reserve(raw.pa_weight_events.size());
    for (const auto& ev : raw.pa_weight_events)
    {
        if (!pe_keys.emplace(ev.alert_date, ev.asset_ticker, ev.etf_ticker).second)
        {
            throw std::runtime_error("Duplicate BOX 6 price-adjusted events by date/asset/ETF.");
        }
        if (ev.has_in_top50_col && !ev.in_top50)
        {
            continue;
        }
        if (ticker_set.find(ev.asset_ticker) == ticker_set.end())
        {
            throw std::runtime_error("The price-adjusted table contains assets outside the BOX 13 portfolio.");
        }
        pe_filtered.push_back(ev);
    }

    struct EventSummary
    {
        std::set<std::string> etfs;
        int evaluable_count = 0;
        int valid_res_count = 0;
        double sum_res = 0.0;
        double sum_abs_res = 0.0;
        double sum_pos_res = 0.0;
        double sum_neg_abs_res = 0.0;
        std::vector<std::pair<double, std::string>> valid_events; // (residual, etf_ticker)
    };

    using Key = std::pair<std::string, std::string>;
    std::map<Key, EventSummary> event_summaries;
    std::vector<double> all_valid_abs_etf_residuals;

    for (const auto& ev : pe_filtered)
    {
        auto& es = event_summaries[{ev.alert_date, ev.asset_ticker}];
        es.etfs.insert(ev.etf_ticker);
        if (ev.price_adjustment_evaluable)
        {
            ++es.evaluable_count;
            if (is_finite(ev.residual_reallocation_pp))
            {
                const double rv = ev.residual_reallocation_pp;
                ++es.valid_res_count;
                es.sum_res += rv;
                es.sum_abs_res += std::fabs(rv);
                es.sum_pos_res += (rv > 0.0 ? rv : 0.0);
                es.sum_neg_abs_res += (rv < 0.0 ? -rv : 0.0);
                es.valid_events.emplace_back(rv, ev.etf_ticker);
                all_valid_abs_etf_residuals.push_back(std::fabs(rv));
            }
        }
    }

    struct AggSummary
    {
        int valid_events = 0;
        double residual_sum = 0.0;
    };
    std::map<Key, AggSummary> agg_summaries;
    for (const auto& pa : raw.pa_asset_consensus)
    {
        auto& ag = agg_summaries[{pa.alert_date, pa.asset_ticker}];
        ag.valid_events += pa.etfs;
        if (is_finite(pa.sum_residual_pp))
        {
            ag.residual_sum += pa.sum_residual_pp;
        }
    }

    std::map<std::string, double> old_asset_thresholds;
    for (const auto& s : raw.asset_consensus_summary)
    {
        old_asset_thresholds[s.asset_ticker] = s.extreme_threshold_pp;
    }

    ConsensusEngineOutput result;
    result.audit.reserve(raw.active_etf_consensus.size());

    for (const auto& c : raw.active_etf_consensus)
    {
        if (c.number_of_etfs != EXPECTED_ETFS)
        {
            throw std::runtime_error("The expected BOX 13 scope is 34 ETFs: Number_of_ETFs is not constant/equal.");
        }

        PriceAdjustedConsensusRow row;
        row.alert_date = c.alert_date;
        row.holdings_date = c.holdings_date;
        row.asset_ticker = c.asset_ticker;
        row.consensus_etfs_with_changes = c.consensus_etfs_with_changes;
        row.consensus_etfs_with_usable_interval = c.consensus_etfs_with_usable_interval;
        row.number_of_etfs = c.number_of_etfs;
        row.consensus_normal_original_pp = c.consensus_published_change_pp;

        const Key key{c.alert_date, c.asset_ticker};
        auto es_it = event_summaries.find(key);
        double top_sign_val = nan_val();
        if (es_it != event_summaries.end())
        {
            auto& es = es_it->second;
            row.pa_total_events = static_cast<int>(es.etfs.size());
            row.pa_evaluable_events = es.evaluable_count;
            row.pa_non_evaluable_events = row.pa_total_events - row.pa_evaluable_events;
            if (es.valid_res_count > 0)
            {
                row.pa_residual_sum_pp = es.sum_res;
                row.pa_abs_residual_sum_pp = es.sum_abs_res;
                row.pa_positive_residual_sum_pp = es.sum_pos_res;
                row.pa_negative_abs_residual_sum_pp = es.sum_neg_abs_res;

                std::sort(es.valid_events.begin(), es.valid_events.end(),
                          [](const std::pair<double, std::string>& a,
                             const std::pair<double, std::string>& b) {
                              const double abs_a = std::fabs(a.first);
                              const double abs_b = std::fabs(b.first);
                              if (abs_a != abs_b) return abs_a > abs_b;
                              return a.second < b.second;
                          });
                top_sign_val = (es.valid_events.front().first < 0.0) ? -1.0 : 1.0;
            }
        }

        auto ag_it = agg_summaries.find(key);
        if (ag_it != agg_summaries.end())
        {
            row.pa_aggregate_valid_events = ag_it->second.valid_events;
            row.pa_aggregate_residual_sum_pp = ag_it->second.residual_sum;
        }

        row.pa_event_count_match = (row.pa_total_events == row.consensus_etfs_with_changes);
        const double res_sum_or_zero = is_finite(row.pa_residual_sum_pp) ? row.pa_residual_sum_pp : 0.0;
        row.pa_aggregate_match =
            (row.pa_evaluable_events == row.pa_aggregate_valid_events) &&
            (std::fabs(res_sum_or_zero - row.pa_aggregate_residual_sum_pp) <= 1e-8);

        const bool usable = (row.consensus_etfs_with_usable_interval > 0);
        const bool no_event_zero =
            usable && (row.consensus_etfs_with_changes == 0) && (row.pa_total_events == 0);
        const bool has_valid =
            (row.pa_evaluable_events > 0) && is_finite(row.pa_abs_residual_sum_pp);

        row.pa_input_status = "NOT EVALUABLE: no valid price-adjusted event";

        if (no_event_zero)
        {
            row.consensus_published_change_pp = 0.0;
            row.consensus_price_adjusted_net_pp = 0.0;
            row.pa_input_status = "ZERO: no published event, usable interval";
        }
        else if (has_valid)
        {
            const double net_s = row.pa_residual_sum_pp;
            double dominant_sign = 1.0;
            if (net_s > 0.0) dominant_sign = 1.0;
            else if (net_s < 0.0) dominant_sign = -1.0;
            else if (is_finite(top_sign_val)) dominant_sign = top_sign_val;

            const double denom = static_cast<double>(row.number_of_etfs);
            row.consensus_price_adjusted_net_pp = row.pa_residual_sum_pp / denom;
            row.consensus_published_change_pp = dominant_sign * (row.pa_abs_residual_sum_pp / denom);

            const bool fully_clean =
                (row.pa_non_evaluable_events == 0) &&
                row.pa_event_count_match &&
                row.pa_aggregate_match;
            row.pa_input_status = fully_clean
                ? "COMPLETE: all events evaluable / 34 ETFs (non-offsetting)"
                : "PARTIAL: non-offsetting sum of valid events only / 34 ETFs";
        }

        if (row.pa_total_events > 0)
        {
            row.pa_valid_event_coverage_pct =
                100.0 * static_cast<double>(row.pa_evaluable_events) / static_cast<double>(row.pa_total_events);
        }
        else if (no_event_zero)
        {
            row.pa_valid_event_coverage_pct = 100.0;
        }

        if (is_finite(row.consensus_published_change_pp))
        {
            const double denom = static_cast<double>(row.number_of_etfs);
            const double pos_v = is_finite(row.pa_positive_residual_sum_pp) ? row.pa_positive_residual_sum_pp : 0.0;
            const double neg_v = is_finite(row.pa_negative_abs_residual_sum_pp) ? row.pa_negative_abs_residual_sum_pp : 0.0;
            row.pa_positive_share_pp = pos_v / denom;
            row.pa_negative_share_pp = neg_v / denom;
        }

        auto old_it = old_asset_thresholds.find(row.asset_ticker);
        if (old_it != old_asset_thresholds.end())
        {
            row.old_tukey_threshold_pp = old_it->second;
        }

        result.audit.push_back(std::move(row));
    }

    // Group daily averages across all available assets
    std::map<Key, std::vector<const PriceAdjustedConsensusRow*>> daily_groups;
    for (const auto& r : result.audit)
    {
        daily_groups[{r.holdings_date, r.alert_date}].push_back(&r);
    }

    std::vector<double> daily_abs_changes;
    daily_abs_changes.reserve(daily_groups.size());

    for (const auto& kv : daily_groups)
    {
        DailyConsensusOutRow d;
        d.holdings_date = kv.first.first;
        d.alert_date = kv.first.second;

        std::vector<double> net_vals;
        std::vector<double> abs_vals;
        std::vector<double> inc_vals;
        std::vector<double> red_vals;
        std::set<std::string> distinct_assets;

        for (const auto* r : kv.second)
        {
            if (d.etfs_with_usable_interval == 0 && kv.second.front() == r)
            {
                d.etfs_with_usable_interval = r->consensus_etfs_with_usable_interval;
            }
            distinct_assets.insert(r->asset_ticker);
            if (is_finite(r->consensus_price_adjusted_net_pp))
            {
                net_vals.push_back(r->consensus_price_adjusted_net_pp);
            }
            if (is_finite(r->consensus_published_change_pp))
            {
                abs_vals.push_back(std::fabs(r->consensus_published_change_pp));
                ++d.assets_with_usable_signal;
                if (r->consensus_published_change_pp > 0.0) ++d.assets_increased;
                else if (r->consensus_published_change_pp < 0.0) ++d.assets_reduced;
            }
            if (is_finite(r->pa_positive_share_pp))
            {
                inc_vals.push_back(r->pa_positive_share_pp);
            }
            if (is_finite(r->pa_negative_share_pp))
            {
                red_vals.push_back(r->pa_negative_share_pp);
            }
        }
        d.etfs_with_usable_interval = kv.second.front()->consensus_etfs_with_usable_interval;
        d.mean_daily_change_pp = mean_valid(net_vals);
        d.mean_absolute_daily_change_pp = mean_valid(abs_vals);
        d.mean_increment_pp = mean_valid(inc_vals);
        d.mean_reduction_pp = mean_valid(red_vals);
        d.assets_total = static_cast<int>(distinct_assets.size());
        d.assets_coverage_pct =
            (d.assets_total > 0) ? (100.0 * static_cast<double>(d.assets_with_usable_signal) / static_cast<double>(d.assets_total)) : nan_val();

        if (is_finite(d.mean_absolute_daily_change_pp))
        {
            daily_abs_changes.push_back(d.mean_absolute_daily_change_pp);
        }
        result.daily_out.push_back(std::move(d));
    }

    result.pa_collective_thresholds = compute_distribution_thresholds(daily_abs_changes);
    result.pa_etf_event_thresholds = compute_distribution_thresholds(all_valid_abs_etf_residuals);

    std::map<std::string, std::vector<double>> asset_abs_series;
    for (const auto& r : result.audit)
    {
        if (is_finite(r.consensus_published_change_pp))
        {
            asset_abs_series[r.asset_ticker].push_back(std::fabs(r.consensus_published_change_pp));
        }
    }
    for (const auto& t : tickers)
    {
        const auto it = asset_abs_series.find(t);
        const std::vector<double> empty_v;
        const auto thr = compute_distribution_thresholds(it != asset_abs_series.end() ? it->second : empty_v);
        result.pa_asset_thresholds[t] = thr.extreme_threshold_pp;
    }

    for (auto& r : result.audit)
    {
        const double pa_thr = result.pa_asset_thresholds[r.asset_ticker];
        r.pa_tukey_threshold_pp = pa_thr;
        if (is_finite(r.consensus_published_change_pp) && is_finite(pa_thr))
        {
            r.old_rules_individual_extreme = (std::fabs(r.consensus_published_change_pp) > pa_thr);
        }
    }

    return result;
}

std::map<std::string, DailyHoldingsMatrix> build_daily_holdings_matrices(
    const RawTables& raw,
    const std::vector<SessionInfo>& sessions,
    const std::vector<std::string>& tickers)
{
    std::map<std::string, DailyHoldingsMatrix> daily_mats;
    if (!raw.has_holdings_tables || raw.holdings.empty())
    {
        return daily_mats;
    }

    std::set<std::string> etf_set;
    for (const auto& h : raw.holdings)
    {
        if (!h.etf_ticker.empty())
        {
            etf_set.insert(h.etf_ticker);
        }
    }
    std::vector<std::string> etf_list(etf_set.begin(), etf_set.end());

    std::map<std::string, int> ticker_idx;
    for (std::size_t i = 0; i < tickers.size(); ++i)
    {
        ticker_idx[tickers[i]] = static_cast<int>(i);
    }
    std::map<std::string, int> etf_idx;
    for (std::size_t j = 0; j < etf_list.size(); ++j)
    {
        etf_idx[etf_list[j]] = static_cast<int>(j);
    }

    // Current state map per ETF: [etf_idx][asset] -> weight_pct
    std::vector<std::map<std::string, double>> state_by_etf(etf_list.size());
    for (const auto& h : raw.holdings)
    {
        if (ticker_idx.find(h.asset_ticker) == ticker_idx.end()) continue;
        auto ej = etf_idx.find(h.etf_ticker);
        if (ej == etf_idx.end()) continue;
        if (h.weight_pct > 0.0)
        {
            state_by_etf[static_cast<std::size_t>(ej->second)][h.asset_ticker] = h.weight_pct;
        }
    }

    struct Step
    {
        std::string holdings_date;
        std::string asset_ticker;
        double prev_weight;
    };
    std::vector<std::vector<Step>> steps_by_etf(etf_list.size());
    for (const auto& c : raw.changes)
    {
        if (ticker_idx.find(c.asset_ticker) == ticker_idx.end()) continue;
        auto ej = etf_idx.find(c.etf_ticker);
        if (ej == etf_idx.end()) continue;
        steps_by_etf[static_cast<std::size_t>(ej->second)].push_back(
            Step{c.holdings_date, c.asset_ticker, c.previous_weight_pct});
    }
    for (auto& steps : steps_by_etf)
    {
        std::stable_sort(steps.begin(), steps.end(),
                         [](const Step& a, const Step& b) {
                             return a.holdings_date > b.holdings_date;
                         });
    }

    std::vector<std::size_t> pos_by_etf(etf_list.size(), 0);
    std::vector<std::string> days_desc;
    days_desc.reserve(sessions.size());
    for (const auto& s : sessions)
    {
        days_desc.push_back(s.session_date);
    }
    std::sort(days_desc.begin(), days_desc.end(), std::greater<std::string>());

    for (const auto& day : days_desc)
    {
        DailyHoldingsMatrix mat;
        mat.tickers = tickers;
        mat.etf_list = etf_list;
        mat.weights.assign(tickers.size(), std::vector<double>(etf_list.size(), 0.0));

        for (std::size_t j = 0; j < etf_list.size(); ++j)
        {
            const auto& steps = steps_by_etf[j];
            std::size_t k = pos_by_etf[j];
            auto& cur = state_by_etf[j];
            while (k < steps.size() && steps[k].holdings_date > day)
            {
                if (steps[k].prev_weight > 0.0)
                {
                    cur[steps[k].asset_ticker] = steps[k].prev_weight;
                }
                else
                {
                    cur.erase(steps[k].asset_ticker);
                }
                ++k;
            }
            pos_by_etf[j] = k;

            for (const auto& kv : cur)
            {
                auto it = ticker_idx.find(kv.first);
                if (it != ticker_idx.end())
                {
                    mat.weights[static_cast<std::size_t>(it->second)][j] = kv.second;
                }
            }
        }

        daily_mats[day] = std::move(mat);
    }

    return daily_mats;
}

} // namespace b13