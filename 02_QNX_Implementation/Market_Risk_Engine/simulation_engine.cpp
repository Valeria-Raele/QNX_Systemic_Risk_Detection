#include "simulation_engine.hpp"
#include "consensus_engine.hpp"
#include "math_calendar_utils.hpp"

#include <algorithm>
#include <cmath>
#include <map>
#include <set>
#include <stdexcept>
#include <tuple>
#include <unordered_map>
#include <utility>

namespace b13
{

namespace
{

struct CorrStats
{
    int pairs_valid = 0;
    int pairs_above_075 = 0;
    int pairs_critical = 0;
    double correlation_breadth_pct = nan_val();
    double pair_coverage_pct = nan_val();
};

CorrStats compute_corr_stats(const std::vector<PairCorrelationReplayRow>& frame, int pairs_expected)
{
    CorrStats st;
    for (const auto& r : frame)
    {
        if (is_finite(r.asset_correlation))
        {
            ++st.pairs_valid;
            if (r.asset_correlation > PAIR_LIMIT)
            {
                ++st.pairs_above_075;
                if (is_finite(r.asset_window_return_pct) &&
                    is_finite(r.peer_window_return_pct) &&
                    r.asset_window_return_pct < 0.0 &&
                    r.peer_window_return_pct < 0.0)
                {
                    ++st.pairs_critical;
                }
            }
        }
    }
    st.correlation_breadth_pct = pct(static_cast<double>(st.pairs_above_075),
                                     static_cast<double>(st.pairs_valid));
    st.pair_coverage_pct = pct(static_cast<double>(st.pairs_valid),
                               static_cast<double>(pairs_expected));
    return st;
}

std::pair<bool, std::string> episode_open(bool active,
                                          std::optional<bool> consensus,
                                          std::optional<bool> previous_pm)
{
    if (consensus.has_value() && *consensus)
    {
        return {true, active ? "CONSENSUS_RENEWED" : "NEW_CONSENSUS"};
    }
    if (active && consensus.has_value() && !(*consensus) &&
        previous_pm.has_value() && !(*previous_pm))
    {
        return {false, "CLOSURE: CONSENSUS NO + PREVIOUS AFTERNOON NORMAL"};
    }
    if (active)
    {
        if (previous_pm.has_value() && *previous_pm)
        {
            return {true, "CONTINUES: CRITICAL AFTERNOON"};
        }
        return {true, "CONTINUES: DATA NOT EVALUABLE"};
    }
    if (consensus.has_value() && !(*consensus))
    {
        return {false, "NO CONSENSUS"};
    }
    return {false, "CONSENSUS NOT EVALUABLE"};
}

} // namespace

SimulationResult simulate(const RawTables& raw)
{
    const auto sessions = build_xnys_sessions_2026();
    if (static_cast<int>(sessions.size()) != EXPECTED_SESSIONS)
    {
        throw std::runtime_error("Expected 42 XNYS sessions.");
    }

    // Tickers sorted alphabetically; weights indexed by ticker_idx
    std::vector<std::string> tickers;
    tickers.reserve(raw.portfolio.size());
    std::map<std::string, double> weight_map;
    for (const auto& p : raw.portfolio)
    {
        tickers.push_back(p.asset_ticker);
        weight_map[p.asset_ticker] = p.simulated_initial_weight_pct / 100.0;
    }
    std::sort(tickers.begin(), tickers.end());
    tickers.erase(std::unique(tickers.begin(), tickers.end()), tickers.end());

    const int n = static_cast<int>(tickers.size());
    const int pairs_expected = n * (n - 1) / 2;
    if (n != EXPECTED_ASSETS || pairs_expected != EXPECTED_PAIRS)
    {
        throw std::runtime_error("Expected 50 unique portfolio tickers.");
    }

    std::unordered_map<std::string, int> ticker_idx;
    std::vector<double> weights(n, 0.0);
    for (int i = 0; i < n; ++i)
    {
        ticker_idx[tickers[i]] = i;
        weights[i] = weight_map[tickers[i]];
    }

    // Index raw 5m bars
    std::set<std::pair<std::string, std::int64_t>> raw_keys;
    std::map<std::string, std::vector<const MarketBar5m*>> bars_by_session;
    std::map<std::pair<std::string, std::int64_t>, const MarketBar5m*> bar_by_asset_ts;
    for (const auto& b : raw.market_5m)
    {
        if (ticker_idx.find(b.asset_ticker) == ticker_idx.end())
        {
            throw std::runtime_error("intraday_market_5m contains unknown ticker: " + b.asset_ticker);
        }
        if (!raw_keys.emplace(b.asset_ticker, b.timestamp_utc).second)
        {
            throw std::runtime_error("Duplicate key in intraday_market_5m.");
        }
        bars_by_session[b.session_date].push_back(&b);
        bar_by_asset_ts[{b.asset_ticker, b.timestamp_utc}] = &b;
    }

    // Index opening gap
    std::set<std::pair<std::string, std::string>> gap_keys;
    std::map<std::string, std::vector<const OpeningGapInput*>> gap_by_session;
    for (const auto& g : raw.opening_gap)
    {
        if (!gap_keys.emplace(g.asset_ticker, g.session_date).second)
        {
            throw std::runtime_error("Duplicate key in intraday_opening_gap.");
        }
        gap_by_session[g.session_date].push_back(&g);
    }

    // Build non-offsetting price-adjusted consensus
    ConsensusEngineOutput cons_out = build_old_rules_price_adjusted_consensus(raw, tickers);
    const double peak_thr = cons_out.pa_collective_thresholds.peak_threshold_pp;
    const double extreme_thr = cons_out.pa_collective_thresholds.extreme_threshold_pp;
    const double etf_extreme_thr = cons_out.pa_etf_event_thresholds.extreme_threshold_pp;
    if (!is_finite(peak_thr) || !is_finite(extreme_thr) || !is_finite(etf_extreme_thr))
    {
        throw std::runtime_error("Consensus or ETF event thresholds are not estimable.");
    }

    std::map<std::string, std::map<std::string, PriceAdjustedConsensusRow>> cons_by_day_ticker;
    for (const auto& r : cons_out.audit)
    {
        if (r.holdings_date < r.alert_date)
        {
            cons_by_day_ticker[r.alert_date][r.asset_ticker] = r;
        }
    }

    std::map<std::string, DailyConsensusOutRow> daily_cons_by_day;
    for (const auto& d : cons_out.daily_out)
    {
        if (d.holdings_date < d.alert_date)
        {
            daily_cons_by_day[d.alert_date] = d;
        }
    }

    // Map Residual_Reallocation_PP for static_etf_weight_events
    std::map<std::tuple<std::string, std::string, std::string>, double> pa_res_map;
    for (const auto& pe : raw.pa_weight_events)
    {
        if (pe.has_in_top50_col && !pe.in_top50) continue;
        if (ticker_idx.find(pe.asset_ticker) == ticker_idx.end()) continue;
        if (pe.price_adjustment_evaluable && is_finite(pe.residual_reallocation_pp))
        {
            pa_res_map[{pe.alert_date, pe.asset_ticker, pe.etf_ticker}] = pe.residual_reallocation_pp;
        }
    }

    std::map<std::string, std::vector<ConsensusEtfEventOutRow>> events_by_day;
    for (const auto& ev : raw.etf_weight_events)
    {
        if (ev.holdings_date < ev.alert_date &&
            ticker_idx.find(ev.asset_ticker) != ticker_idx.end())
        {
            ConsensusEtfEventOutRow out_ev;
            out_ev.raw_cells = ev.raw_cells;
            out_ev.alert_date = ev.alert_date;
            out_ev.holdings_date = ev.holdings_date;
            out_ev.asset_ticker = ev.asset_ticker;
            out_ev.etf_ticker = ev.etf_ticker;
            out_ev.change_pp = ev.change_pp;
            auto it = pa_res_map.find({ev.alert_date, ev.asset_ticker, ev.etf_ticker});
            if (it != pa_res_map.end())
            {
                out_ev.residual_reallocation_pp = it->second;
                out_ev.extreme_individual = (std::fabs(it->second) > etf_extreme_thr);
            }
            out_ev.high_directional_reliability =
                is_finite(ev.change_pp) && (std::fabs(ev.change_pp) >= ETF_RELIABLE_PP);
            out_ev.max_directional_reliability =
                is_finite(ev.change_pp) && (std::fabs(ev.change_pp) >= ETF_MAX_RELIABLE_PP);
            events_by_day[ev.alert_date].push_back(std::move(out_ev));
        }
    }

    // Prepare trend_following (sort by Timestamp_UTC, compute VR_P95_Previous, Prev_Close, Return, Volume_Anomaly)
    std::vector<TrendRow> trend_sorted = raw.trend_following;
    std::stable_sort(trend_sorted.begin(), trend_sorted.end(),
                     [](const TrendRow& a, const TrendRow& b) {
                         return a.timestamp_utc < b.timestamp_utc;
                     });

    {
        std::set<std::pair<std::string, std::int64_t>> tkeys;
        std::map<std::pair<std::string, std::string>, std::vector<double>> vr_history;
        std::map<std::tuple<std::string, std::string, std::string>, double> prev_close_map;

        for (auto& tr : trend_sorted)
        {
            if (ticker_idx.find(tr.asset_ticker) == ticker_idx.end())
            {
                throw std::runtime_error("intraday_trend_following contains unknown ticker.");
            }
            if (!tkeys.emplace(tr.asset_ticker, tr.timestamp_utc).second)
            {
                throw std::runtime_error("Duplicate key in intraday_trend_following.");
            }

            auto& hist = vr_history[{tr.asset_ticker, tr.clock}];
            if (static_cast<int>(hist.size()) >= VOLUME_MIN_HISTORY)
            {
                tr.vr_p95_previous = quantile_linear(hist, 0.95);
            }
            if (is_finite(tr.volume_ratio))
            {
                hist.push_back(tr.volume_ratio);
            }

            const auto wkey = std::make_tuple(tr.asset_ticker, tr.session_date, tr.operational_window);
            auto pc_it = prev_close_map.find(wkey);
            if (pc_it != prev_close_map.end())
            {
                tr.prev_close = pc_it->second;
                if ((tr.clock == "13:00" || tr.clock == "16:00") &&
                    is_finite(tr.close) && is_finite(tr.prev_close) && tr.prev_close != 0.0)
                {
                    tr.return_between_checkpoints_pct = (tr.close / tr.prev_close - 1.0) * 100.0;
                }
            }
            prev_close_map[wkey] = tr.close;

            if (is_finite(tr.volume_ratio) && is_finite(tr.vr_p95_previous))
            {
                tr.volume_anomaly = (tr.volume_ratio > tr.vr_p95_previous);
            }
        }
    }

    std::map<std::pair<std::string, std::int64_t>, const TrendRow*> trend_by_key;
    for (const auto& tr : trend_sorted)
    {
        trend_by_key[{tr.asset_ticker, tr.timestamp_utc}] = &tr;
    }

    std::map<std::pair<std::string, std::int64_t>, const RvRow*> rv_by_key;
    {
        std::set<std::pair<std::string, std::int64_t>> rkeys;
        for (const auto& r : raw.realized_volatility)
        {
            if (ticker_idx.find(r.asset_ticker) == ticker_idx.end())
            {
                throw std::runtime_error("intraday_realized_volatility contains unknown ticker.");
            }
            if (!rkeys.emplace(r.asset_ticker, r.timestamp_utc).second)
            {
                throw std::runtime_error("Duplicate key in intraday_realized_volatility.");
            }
            rv_by_key[{r.asset_ticker, r.timestamp_utc}] = &r;
        }
    }

    std::map<std::pair<std::string, std::int64_t>, const DdRow*> dd_by_key;
    {
        std::set<std::pair<std::string, std::int64_t>> dkeys;
        for (const auto& d : raw.drawdown)
        {
            if (ticker_idx.find(d.asset_ticker) == ticker_idx.end())
            {
                throw std::runtime_error("intraday_drawdown contains unknown ticker.");
            }
            if (!dkeys.emplace(d.asset_ticker, d.timestamp_utc).second)
            {
                throw std::runtime_error("Duplicate key in intraday_drawdown.");
            }
            dd_by_key[{d.asset_ticker, d.timestamp_utc}] = &d;
        }
    }

    std::map<std::string, std::vector<PairCorrelationReplayRow>> corr_by_session;
    {
        std::set<std::tuple<std::string, std::string, std::string>> ckeys;
        for (const auto& c : raw.pair_correlation)
        {
            if (!ckeys.emplace(c.session_date, c.asset_ticker, c.peer_asset_ticker).second)
            {
                throw std::runtime_error("Duplicate key in intraday_asset_pair_correlation.");
            }
            PairCorrelationReplayRow pr;
            pr.session_date = c.session_date;
            pr.asset_ticker = c.asset_ticker;
            pr.peer_asset_ticker = c.peer_asset_ticker;
            pr.correlation_pairs = c.correlation_pairs;
            pr.expected_correlation_pairs = c.expected_correlation_pairs;
            pr.asset_correlation = c.asset_correlation;
            pr.asset_window_return_pct = c.asset_window_return_pct;
            pr.peer_window_return_pct = c.peer_window_return_pct;
            pr.correlation_above_075 = c.correlation_above_075;
            pr.pair_critical = c.pair_critical;
            corr_by_session[c.session_date].push_back(std::move(pr));
        }
        if (static_cast<int>(raw.pair_correlation.size()) != EXPECTED_SESSIONS * pairs_expected)
        {
            throw std::runtime_error("intraday_asset_pair_correlation row count mismatch.");
        }
    }

    const auto holdings_by_day = build_daily_holdings_matrices(raw, sessions, tickers);

    SimulationResult res;
    res.dataset_id = raw.manifest.dataset_id;
    res.price_adjusted_consensus_audit = cons_out.audit;
    res.etf_event_raw_headers = raw.etf_weight_events_headers;

    std::string state = "NORMAL";
    int clean = 0;
    bool episode = false;
    std::optional<bool> prior_pm;
    std::map<std::string, AnchorMeta> anchors;
    std::vector<double> corr_history_causal;

    auto track_peers = [&](const std::vector<PairCorrelationReplayRow>& frame,
                           const std::string& day,
                           const std::string& clock,
                           const std::string& source,
                           const std::string& source_day) {
        std::vector<std::pair<std::string, AnchorMeta>> sorted_anchors(anchors.begin(), anchors.end());
        std::sort(sorted_anchors.begin(), sorted_anchors.end(),
                  [](const auto& a, const auto& b) {
                      const double abs_a = std::fabs(a.second.anchor_consensus_pp);
                      const double abs_b = std::fabs(b.second.anchor_consensus_pp);
                      if (abs_a != abs_b) return abs_a > abs_b;
                      return a.first < b.first;
                  });

        for (const auto& kv : sorted_anchors)
        {
            const std::string& ticker = kv.first;
            const AnchorMeta& meta = kv.second;

            struct PeerCandidate
            {
                std::string peer;
                double corr = nan_val();
                double asset_ret = nan_val();
                double peer_ret = nan_val();
            };
            int valid_count = 0;
            std::vector<PeerCandidate> above;

            for (const auto& r : frame)
            {
                if (r.asset_ticker == ticker)
                {
                    if (is_finite(r.asset_correlation))
                    {
                        ++valid_count;
                        if (r.asset_correlation > PAIR_LIMIT)
                        {
                            above.push_back({r.peer_asset_ticker, r.asset_correlation,
                                             r.asset_window_return_pct, r.peer_window_return_pct});
                        }
                    }
                }
                else if (r.peer_asset_ticker == ticker)
                {
                    if (is_finite(r.asset_correlation))
                    {
                        ++valid_count;
                        if (r.asset_correlation > PAIR_LIMIT)
                        {
                            above.push_back({r.asset_ticker, r.asset_correlation,
                                             r.peer_window_return_pct, r.asset_window_return_pct});
                        }
                    }
                }
            }

            std::sort(above.begin(), above.end(),
                      [](const PeerCandidate& a, const PeerCandidate& b) {
                          if (a.corr != b.corr) return a.corr > b.corr;
                          return a.peer < b.peer;
                      });

            ConsensusAnchorRow ar;
            ar.session_date = day;
            ar.clock_et = clock;
            ar.correlation_source = source;
            ar.source_session_date = source_day;
            ar.consensus_asset = ticker;
            ar.anchor_date = meta.anchor_date;
            ar.anchor_consensus_pp = meta.anchor_consensus_pp;
            ar.anchor_threshold_pp = meta.anchor_threshold_pp;
            ar.anchor_extreme = meta.anchor_extreme;
            ar.valid_peers = valid_count;
            ar.peers_above_075 = static_cast<int>(above.size());
            if (!above.empty())
            {
                ar.top_peer = above.front().peer;
                ar.top_pearson = above.front().corr;
            }
            res.consensus_correlation_anchors.push_back(std::move(ar));

            int rank = 1;
            for (const auto& c : above)
            {
                ConsensusPeerRow pr;
                pr.session_date = day;
                pr.clock_et = clock;
                pr.correlation_source = source;
                pr.source_session_date = source_day;
                pr.consensus_asset = ticker;
                pr.anchor_date = meta.anchor_date;
                pr.anchor_consensus_pp = meta.anchor_consensus_pp;
                pr.anchor_threshold_pp = meta.anchor_threshold_pp;
                pr.anchor_extreme = meta.anchor_extreme;
                pr.rank = rank++;
                pr.peer_asset_ticker = c.peer;
                pr.pearson = c.corr;
                pr.consensus_asset_return_pct = c.asset_ret;
                pr.peer_return_pct = c.peer_ret;
                pr.pair_critical = (c.asset_ret < 0.0 && c.peer_ret < 0.0);
                res.consensus_correlated_peers.push_back(std::move(pr));
            }
        }
    };

    auto partial_pairs = [&](const std::string& day,
                             std::int64_t op,
                             std::int64_t at) -> std::vector<PairCorrelationReplayRow> {
        // grid = pd.date_range(op + 5min, at, freq='5min')[1:]
        std::vector<std::int64_t> grid;
        for (std::int64_t ts = op + 600; ts <= at; ts += 300)
        {
            grid.push_back(ts);
        }
        const int g_len = static_cast<int>(grid.size());
        std::unordered_map<std::int64_t, int> grid_idx;
        for (int g = 0; g < g_len; ++g)
        {
            grid_idx[grid[g]] = g;
        }

        // r: g_len x n
        std::vector<std::vector<double>> mat(g_len, std::vector<double>(n, nan_val()));
        auto s_it = bars_by_session.find(day);
        if (s_it != bars_by_session.end())
        {
            for (const auto* bar : s_it->second)
            {
                auto gi = grid_idx.find(bar->timestamp_utc);
                if (gi == grid_idx.end()) continue;
                auto ti = ticker_idx.find(bar->asset_ticker);
                if (ti == ticker_idx.end()) continue;
                mat[gi->second][ti->second] = is_finite(bar->log_return_5m) ? bar->log_return_5m : nan_val();
            }
        }

        std::vector<bool> complete(n, false);
        std::vector<double> totals(n, nan_val());
        std::vector<double> means(n, 0.0);
        std::vector<double> stds(n, 0.0);

        for (int a = 0; a < n; ++a)
        {
            if (g_len == 0) continue;
            bool all_obs = true;
            double sum = 0.0;
            for (int g = 0; g < g_len; ++g)
            {
                const double v = mat[g][a];
                if (!is_finite(v))
                {
                    all_obs = false;
                    break;
                }
                sum += v;
            }
            if (all_obs)
            {
                totals[a] = sum;
                if (g_len >= 2)
                {
                    const double mu = sum / static_cast<double>(g_len);
                    double sq = 0.0;
                    for (int g = 0; g < g_len; ++g)
                    {
                        const double d = mat[g][a] - mu;
                        sq += d * d;
                    }
                    const double sd = std::sqrt(sq / static_cast<double>(g_len - 1));
                    if (sd > 1e-12)
                    {
                        complete[a] = true;
                        means[a] = mu;
                        stds[a] = sd;
                    }
                }
            }
        }

        std::vector<PairCorrelationReplayRow> out;
        out.reserve(pairs_expected);
        const std::string at_str = format_utc_timestamp(at);

        for (int i = 0; i < n; ++i)
        {
            for (int j = i + 1; j < n; ++j)
            {
                int cnt = 0;
                for (int g = 0; g < g_len; ++g)
                {
                    if (is_finite(mat[g][i]) && is_finite(mat[g][j]))
                    {
                        ++cnt;
                    }
                }

                double corr_val = nan_val();
                if (complete[i] && complete[j])
                {
                    double cov_sum = 0.0;
                    for (int g = 0; g < g_len; ++g)
                    {
                        cov_sum += (mat[g][i] - means[i]) * (mat[g][j] - means[j]);
                    }
                    double r_ij = cov_sum / (static_cast<double>(g_len - 1) * stds[i] * stds[j]);
                    if (r_ij > 1.0) r_ij = 1.0;
                    if (r_ij < -1.0) r_ij = -1.0;
                    corr_val = r_ij;
                }

                const bool valid = is_finite(corr_val);
                PairCorrelationReplayRow row;
                row.session_date = day;
                row.timestamp_utc = at_str;
                row.asset_ticker = tickers[i];
                row.peer_asset_ticker = tickers[j];
                row.correlation_pairs = cnt;
                row.expected_correlation_pairs = g_len;
                row.asset_correlation = corr_val;
                if (valid)
                {
                    row.asset_window_return_pct = std::expm1(totals[i]) * 100.0;
                    row.peer_window_return_pct = std::expm1(totals[j]) * 100.0;
                    row.correlation_above_075 = (corr_val > PAIR_LIMIT);
                    row.pair_critical = (corr_val > PAIR_LIMIT) && (totals[i] < 0.0) && (totals[j] < 0.0);
                }
                out.push_back(std::move(row));
            }
        }
        return out;
    };

    for (const auto& sess : sessions)
    {
        const std::string& day = sess.session_date;
        const std::int64_t op = sess.open_utc;
        const std::int64_t close = sess.close_utc;
        const std::string& closeclock = sess.close_et;
        const std::string carried = state;

        // Consensus for day
        std::vector<double> c_val(n, nan_val());
        std::vector<int> c_ewc(n, 0);
        std::vector<int> c_eui(n, 0);
        std::vector<double> thr_vec(n, nan_val());
        std::vector<std::optional<bool>> extreme_vec(n);

        auto c_day_it = cons_by_day_ticker.find(day);
        for (int i = 0; i < n; ++i)
        {
            auto thr_it = cons_out.pa_asset_thresholds.find(tickers[i]);
            if (thr_it != cons_out.pa_asset_thresholds.end())
            {
                thr_vec[i] = thr_it->second;
            }
            if (c_day_it != cons_by_day_ticker.end())
            {
                auto it = c_day_it->second.find(tickers[i]);
                if (it != c_day_it->second.end())
                {
                    c_val[i] = it->second.consensus_published_change_pp;
                    c_ewc[i] = it->second.consensus_etfs_with_changes;
                    c_eui[i] = it->second.consensus_etfs_with_usable_interval;
                }
            }
            if (is_finite(c_val[i]) && is_finite(thr_vec[i]))
            {
                extreme_vec[i] = (std::fabs(c_val[i]) > thr_vec[i]);
            }
        }

        double collective = nan_val();
        auto dc_it = daily_cons_by_day.find(day);
        if (dc_it != daily_cons_by_day.end())
        {
            collective = dc_it->second.mean_absolute_daily_change_pp;
        }
        std::optional<bool> cp;
        std::optional<bool> ce;
        std::optional<bool> ca;
        if (is_finite(collective))
        {
            cp = (collective > peak_thr);
            ce = (collective > extreme_thr);
            ca = (*cp || *ce);
        }

        const bool episode_before = episode;
        const std::optional<bool> previous_pm = prior_pm;
        std::string opening_reason;
        std::tie(episode, opening_reason) = episode_open(episode, ca, previous_pm);
        if (!episode)
        {
            anchors.clear();
        }
        if (ca.has_value() && *ca)
        {
            if (state == "NORMAL") state = "CAUTION";
            clean = 0;

            std::vector<std::pair<double, int>> ranked;
            for (int i = 0; i < n; ++i)
            {
                if (is_finite(c_val[i]))
                {
                    ranked.emplace_back(std::fabs(c_val[i]), i);
                }
            }
            std::stable_sort(ranked.begin(), ranked.end(),
                             [](const auto& a, const auto& b) {
                                 if (a.first != b.first) return a.first > b.first;
                                 return a.second < b.second;
                             });
            const std::size_t top_k = std::min<std::size_t>(5, ranked.size());
            for (std::size_t k = 0; k < top_k; ++k)
            {
                const int idx = ranked[k].second;
                AnchorMeta meta;
                meta.anchor_date = day;
                meta.anchor_consensus_pp = c_val[idx];
                meta.anchor_threshold_pp = thr_vec[idx];
                meta.anchor_extreme = extreme_vec[idx];
                anchors[tickers[idx]] = meta;
            }
        }
        const bool episode_at_open = episode;

        // ETF events for day
        std::vector<ConsensusEtfEventOutRow> day_events;
        auto ev_it = events_by_day.find(day);
        if (ev_it != events_by_day.end())
        {
            day_events = ev_it->second;
            res.consensus_etf_events.insert(
                res.consensus_etf_events.end(), day_events.begin(), day_events.end());
        }

        // Previous session correlation
        const std::string& prevday = sess.previous_session_date;
        std::vector<PairCorrelationReplayRow> prior;
        auto pc_it = corr_by_session.find(prevday);
        if (pc_it != corr_by_session.end())
        {
            prior = pc_it->second;
        }
        const CorrStats prior_stats = compute_corr_stats(prior, pairs_expected);
        for (auto pr : prior)
        {
            pr.source_session_date = prevday;
            pr.session_date = day;
            pr.clock_et = "09:30";
            pr.correlation_source = "PREVIOUS_SESSION";
            res.pair_correlation_replay.push_back(std::move(pr));
        }
        track_peers(prior, day, "09:30", "PREVIOUS_SESSION", prevday);

        // Opening gap
        std::map<std::string, const OpeningGapInput*> gap_map;
        auto g_it = gap_by_session.find(day);
        if (g_it != gap_by_session.end())
        {
            for (const auto* g : g_it->second)
            {
                if (g->available_from_utc <= op + 300)
                {
                    gap_map[g->asset_ticker] = g;
                }
            }
        }

        std::vector<OpeningConsensusGapRow> day_opening;
        day_opening.reserve(n);
        double weighted_gap_sum = 0.0;
        bool all_gap_valid = true;
        int gap_valid_cnt = 0;
        int gap_concordant_cnt = 0;
        int gap_evaluable_cnt = 0;

        for (int i = 0; i < n; ++i)
        {
            OpeningConsensusGapRow o;
            o.session_date = day;
            o.asset_ticker = tickers[i];
            o.consensus_pp = c_val[i];
            o.consensus_extreme_threshold_pp = thr_vec[i];
            o.consensus_extreme = extreme_vec[i];
            o.consensus_etfs_with_changes = c_ewc[i];
            o.consensus_etfs_with_usable_interval = c_eui[i];

            auto gm = gap_map.find(tickers[i]);
            if (gm != gap_map.end())
            {
                o.opening_gap_pct = gm->second->opening_gap_pct;
                o.gap_available_utc = gm->second->available_from_utc_str;
            }

            if (is_finite(o.opening_gap_pct))
            {
                ++gap_valid_cnt;
                weighted_gap_sum += o.opening_gap_pct * weights[i];
            }
            else
            {
                all_gap_valid = false;
            }

            o.consensus_direction = direction_str(o.consensus_pp);
            o.gap_direction = direction_str(o.opening_gap_pct);
            if (is_finite(o.consensus_pp) && is_finite(o.opening_gap_pct) &&
                o.consensus_pp != 0.0 && o.opening_gap_pct != 0.0)
            {
                const bool conc = ((o.consensus_pp > 0.0) == (o.opening_gap_pct > 0.0));
                o.gap_concordant = conc;
                ++gap_evaluable_cnt;
                if (conc) ++gap_concordant_cnt;
            }
            if (o.consensus_extreme.has_value() && *o.consensus_extreme)
            {
                o.gap_concordant_on_extreme = o.gap_concordant;
            }
            o.initial_weight_pct = weights[i] * 100.0;

            auto anc_it = anchors.find(tickers[i]);
            if (anc_it != anchors.end())
            {
                o.tracked_consensus_asset = true;
                o.anchor_date = anc_it->second.anchor_date;
                o.anchor_consensus_pp = anc_it->second.anchor_consensus_pp;
                if (is_finite(o.anchor_consensus_pp) && is_finite(o.opening_gap_pct) &&
                    o.anchor_consensus_pp != 0.0 && o.opening_gap_pct != 0.0)
                {
                    o.gap_concordant_with_anchor =
                        ((o.anchor_consensus_pp > 0.0) == (o.opening_gap_pct > 0.0));
                }
            }
            day_opening.push_back(o);
            res.opening_consensus_gap.push_back(std::move(o));
        }

        const double weighted_gap = all_gap_valid ? weighted_gap_sum : nan_val();

        // 09:30 & 09:35 checkpoints
        {
            CheckpointReplayRow p0;
            p0.session_date = day;
            p0.clock_et = "09:30";
            p0.integrated_diagnostic_before = carried;
            p0.integrated_diagnostic_after = state;
            p0.consensus_active = state_bool_str(ca);
            p0.consensus_collective_pp = collective;
            p0.correlation_source = "PREVIOUS_SESSION";
            p0.correlation_source_date = prevday;
            std::optional<bool> prior_corr_risk;
            if (prior_stats.pairs_valid >= static_cast<int>(std::ceil(MIN_COVERAGE * pairs_expected)))
            {
                prior_corr_risk = (prior_stats.correlation_breadth_pct > CORR_BREADTH);
            }
            p0.prior_correlation_risk = state_bool_str(prior_corr_risk);
            p0.pairs_valid = prior_stats.pairs_valid;
            p0.pairs_above_075 = prior_stats.pairs_above_075;
            p0.pairs_critical = prior_stats.pairs_critical;
            p0.correlation_breadth_pct = prior_stats.correlation_breadth_pct;
            p0.pair_coverage_pct = prior_stats.pair_coverage_pct;
            p0.episode_active = episode;
            p0.episode_reason = opening_reason;
            p0.previous_pm_relevant = state_bool_str(previous_pm);
            res.checkpoint_replay.push_back(std::move(p0));

            CheckpointReplayRow p1;
            p1.session_date = day;
            p1.clock_et = "09:35";
            p1.integrated_diagnostic_before = state;
            p1.integrated_diagnostic_after = state;
            p1.consensus_active = state_bool_str(ca);
            p1.gap_valid = gap_valid_cnt;
            p1.gap_concordant = gap_concordant_cnt;
            p1.gap_evaluable = gap_evaluable_cnt;
            p1.episode_active = episode;
            p1.episode_reason = "OPENING GAP ONLY";
            res.checkpoint_replay.push_back(std::move(p1));
        }

        std::vector<CheckpointReplayRow> today_points;
        std::vector<std::optional<bool>> days_rv;
        std::vector<AssetReplayRow> today_assets;
        bool saw_risk = false;
        bool saw_integrated = false;

        std::vector<double> opening_bar(n, nan_val());
        for (int i = 0; i < n; ++i)
        {
            auto ob_it = bar_by_asset_ts.find({tickers[i], op + 300});
            if (ob_it != bar_by_asset_ts.end())
            {
                opening_bar[i] = ob_it->second->open;
            }
        }

        for (const char* clock_cstr : CLOCKS)
        {
            const std::string clock(clock_cstr);
            const std::int64_t at = ny_local_to_utc_sec(day, clock);
            if (at > close)
            {
                continue;
            }
            const std::string before = state;

            std::vector<const TrendRow*> a_rows(n, nullptr);
            std::vector<const RvRow*> b_rows(n, nullptr);
            std::vector<const DdRow*> h_rows(n, nullptr);
            for (int i = 0; i < n; ++i)
            {
                auto it_t = trend_by_key.find({tickers[i], at});
                if (it_t != trend_by_key.end()) a_rows[i] = it_t->second;
                auto it_r = rv_by_key.find({tickers[i], at});
                if (it_r != rv_by_key.end()) b_rows[i] = it_r->second;
                auto it_d = dd_by_key.find({tickers[i], at});
                if (it_d != dd_by_key.end()) h_rows[i] = it_d->second;
            }

            // Trend
            int ns = 0, nb = 0, nps = 0, npb = 0, tv = 0;
            int v_valid = 0, v_above = 0;
            double v_max = nan_val();
            std::vector<std::string> pre_vec(n);
            std::vector<std::string> tsig_vec(n);
            std::vector<double> sp_vec(n, nan_val());
            std::vector<double> vr_vec(n, nan_val());
            std::vector<double> vr_p95_vec(n, nan_val());
            std::vector<std::optional<bool>> vflag_vec(n);
            std::vector<double> ret_vec(n, nan_val());
            std::vector<bool> validtrend_vec(n, false);
            std::vector<bool> shock_vec(n, false);
            std::vector<bool> vol_vec(n, false);
            std::vector<bool> ind_sell_vec(n, false);
            std::vector<bool> ind_buy_vec(n, false);

            const double sp_p95 = spread_p95(clock);
            const double sp_ext = spread_extreme(clock);

            for (int i = 0; i < n; ++i)
            {
                if (!a_rows[i]) continue;
                const auto& tr = *a_rows[i];
                sp_vec[i] = tr.sma_difference_pct;
                std::string pre = tr.preliminary_trend;
                if (pre == "BEARISH") pre = "SELL";
                else if (pre == "BULLISH") pre = "BUY";
                pre_vec[i] = pre;
                tsig_vec[i] = tr.trend_signal;
                vr_vec[i] = tr.volume_ratio;
                vr_p95_vec[i] = tr.vr_p95_previous;
                vflag_vec[i] = tr.volume_anomaly;
                ret_vec[i] = tr.return_between_checkpoints_pct;

                if (is_finite(tr.volume_ratio))
                {
                    if (!is_finite(v_max) || tr.volume_ratio > v_max) v_max = tr.volume_ratio;
                }
                if (tr.volume_anomaly.has_value())
                {
                    ++v_valid;
                    if (*tr.volume_anomaly) ++v_above;
                }

                const bool vt = is_finite(sp_vec[i]) &&
                                (pre == "SELL" || pre == "BUY" || pre == "HOLD");
                validtrend_vec[i] = vt;
                if (vt) ++tv;

                const bool is_sell = (pre == "SELL");
                const bool is_buy = (pre == "BUY");
                const bool is_ps = (tr.trend_signal == "BEARISH");
                const bool is_pb = (tr.trend_signal == "BULLISH");
                if (is_sell) ++ns;
                if (is_buy) ++nb;
                if (is_ps) ++nps;
                if (is_pb) ++npb;

                const bool shk = is_finite(sp_vec[i]) && (std::fabs(sp_vec[i]) > sp_ext);
                const bool vcond = is_finite(sp_vec[i]) && (std::fabs(sp_vec[i]) >= sp_p95) &&
                                   tr.volume_anomaly.value_or(false);
                shock_vec[i] = shk;
                vol_vec[i] = vcond;

                const bool r_sell = is_finite(ret_vec[i]) && (ret_vec[i] <= -TREND_RETURN_THRESHOLD_PCT);
                const bool r_buy = is_finite(ret_vec[i]) && (ret_vec[i] >= TREND_RETURN_THRESHOLD_PCT);

                ind_sell_vec[i] = vt && (is_ps || (is_sell && (shk || vcond || r_sell)));
                ind_buy_vec[i] = vt && (is_pb || (is_buy && (shk || vcond || r_buy)));
            }

            std::optional<bool> trend_risk;
            std::optional<bool> trend_recovery;
            if (static_cast<double>(tv) >= MIN_COVERAGE * static_cast<double>(n))
            {
                trend_risk = (ns >= sell_limit(clock) || nps >= 2);
                trend_recovery = (nb >= buy_limit(clock) || npb >= 2);
            }

            // RV
            std::vector<std::optional<bool>> rf_vec(n);
            std::vector<double> rv_pct_vec(n, nan_val());
            std::vector<double> rv_p95_vec(n, nan_val());
            int rn = 0, rv_crit_cnt = 0;
            double rv_max = nan_val();
            for (int i = 0; i < n; ++i)
            {
                if (!b_rows[i]) continue;
                rv_pct_vec[i] = b_rows[i]->realized_volatility_90m_pct;
                rv_p95_vec[i] = b_rows[i]->rv_threshold_p95;
                rf_vec[i] = b_rows[i]->rv_critical;
                days_rv.push_back(rf_vec[i]);
                if (is_finite(rv_pct_vec[i]))
                {
                    if (!is_finite(rv_max) || rv_pct_vec[i] > rv_max) rv_max = rv_pct_vec[i];
                }
                if (rf_vec[i].has_value())
                {
                    ++rn;
                    if (*rf_vec[i]) ++rv_crit_cnt;
                }
            }
            const double rrate = rate_pct(rf_vec);
            std::optional<bool> rv_risk;
            if (static_cast<double>(rn) >= MIN_COVERAGE * static_cast<double>(n))
            {
                rv_risk = (rrate > RV_BREADTH);
            }

            // DD
            std::vector<double> dd_pct_vec(n, nan_val());
            std::vector<double> dd_loss_vec(n, nan_val());
            std::vector<double> dd_dt_vec(n, nan_val());
            std::vector<std::optional<bool>> dd_df_vec(n);
            std::vector<double> dd_rec_vec(n, nan_val());
            int dn = 0, dd_crit_cnt = 0;
            int dd_cur_valid = 0, dd_cur_above_floor = 0;
            double dd_cur_max = nan_val();

            for (int i = 0; i < n; ++i)
            {
                if (!h_rows[i]) continue;
                const auto& h = *h_rows[i];
                dd_pct_vec[i] = h.drawdown_pct;
                dd_rec_vec[i] = h.window_recovery_pp;

                if (is_finite(h.drawdown_pct))
                {
                    ++dd_cur_valid;
                    const double neg_dd = -h.drawdown_pct;
                    if (neg_dd > DD_FLOOR) ++dd_cur_above_floor;
                    if (!is_finite(dd_cur_max) || neg_dd > dd_cur_max) dd_cur_max = neg_dd;
                }

                if (clock == "11:30")
                {
                    dd_loss_vec[i] = is_finite(h.drawdown_pct) ? -h.drawdown_pct : nan_val();
                    dd_dt_vec[i] = h.drawdown_threshold_p95_1130;
                    dd_df_vec[i] = h.drawdown_critical_1130;
                }
                else if (clock == "13:00" || clock == "16:00")
                {
                    dd_loss_vec[i] = h.window_max_loss_pct;
                    dd_dt_vec[i] = h.drawdown_threshold_p95;
                    dd_df_vec[i] = h.drawdown_critical;
                }
                else
                {
                    dd_loss_vec[i] = is_finite(h.drawdown_pct) ? -h.drawdown_pct : nan_val();
                }

                if (dd_df_vec[i].has_value())
                {
                    ++dn;
                    if (*dd_df_vec[i]) ++dd_crit_cnt;
                }
            }
            const double drate = rate_pct(dd_df_vec);
            std::optional<bool> dd_risk;
            if (static_cast<double>(dn) >= MIN_COVERAGE * static_cast<double>(n))
            {
                dd_risk = (drate > DD_BREADTH);
            }

            // Correlation
            std::vector<PairCorrelationReplayRow> p_frame;
            std::string source;
            if (at == close)
            {
                auto it_c = corr_by_session.find(day);
                if (it_c != corr_by_session.end()) p_frame = it_c->second;
                source = "DAILY_FROZEN";
            }
            else
            {
                p_frame = partial_pairs(day, op, at);
                source = "INTRADAY_PROGRESSIVE";
            }

            for (auto pr : p_frame)
            {
                pr.clock_et = clock;
                pr.correlation_source = source;
                res.pair_correlation_replay.push_back(std::move(pr));
            }

            const CorrStats cs = compute_corr_stats(p_frame, pairs_expected);
            const bool corr_ok = (static_cast<double>(cs.pairs_valid) >= MIN_COVERAGE * static_cast<double>(pairs_expected));
            std::optional<bool> cr;
            if (corr_ok)
            {
                cr = (cs.correlation_breadth_pct > CORR_BREADTH);
            }

            // Voting
            std::vector<std::optional<bool>> applicable;
            applicable.push_back(trend_risk);
            applicable.push_back(rv_risk);
            if (clock != "14:30") applicable.push_back(dd_risk);
            if (at == close || PARTIAL_CORR_VOTE) applicable.push_back(cr);

            int votes = 0;
            int missing = 0;
            for (const auto& v : applicable)
            {
                if (!v.has_value()) ++missing;
                else if (*v) ++votes;
            }
            const bool directional = (trend_risk.value_or(false) || dd_risk.value_or(false));
            const bool integrated = (votes >= FAMILIES_TO_ALARM && directional);

            saw_integrated = saw_integrated || integrated;
            saw_risk = saw_risk || (votes > 0);
            const bool new_intraday_episode = integrated && !episode;
            if (integrated) episode = true;

            track_peers(p_frame, day, clock, source, day);

            if (integrated)
            {
                state = "ALLARME";
                clean = 0;
            }
            else if (votes > 0)
            {
                if (state == "NORMAL") state = "CAUTION";
                clean = 0;
            }
            else if (missing == 0)
            {
                ++clean;
                if (clean >= CLEAN_TO_CLEAR) state = "NORMAL";
            }
            else
            {
                clean = 0;
            }

            // Portfolio open-to-checkpoint performance
            double perf_sum = 0.0;
            double weight_cov = 0.0;
            bool all_perf_valid = true;
            for (int i = 0; i < n; ++i)
            {
                double close_p = nan_val();
                auto cb_it = bar_by_asset_ts.find({tickers[i], at});
                if (cb_it != bar_by_asset_ts.end()) close_p = cb_it->second->close;

                if (is_finite(close_p) && is_finite(opening_bar[i]) && opening_bar[i] != 0.0)
                {
                    const double pf = (close_p / opening_bar[i] - 1.0) * 100.0;
                    perf_sum += pf * weights[i];
                    weight_cov += weights[i] * 100.0;
                }
                else
                {
                    all_perf_valid = false;
                }
            }
            const double portfolio_perf = all_perf_valid ? perf_sum : nan_val();

            CheckpointReplayRow cp_row;
            cp_row.session_date = day;
            cp_row.clock_et = clock;
            cp_row.portfolio_open_to_checkpoint_pct = portfolio_perf;
            cp_row.portfolio_price_weight_coverage_pct = weight_cov;
            cp_row.integrated_diagnostic_before = before;
            cp_row.integrated_diagnostic_after = state;
            cp_row.consensus_active = state_bool_str(ca);
            cp_row.trend_valid = tv;
            cp_row.sell = ns;
            cp_row.buy = nb;
            cp_row.sell_persistent = nps;
            cp_row.buy_persistent = npb;
            cp_row.trend_risk = state_bool_str(trend_risk);
            cp_row.trend_recovery = state_bool_str(trend_recovery);
            cp_row.rv_valid = rn;
            cp_row.rv_critical = rv_crit_cnt;
            cp_row.rv_critical_pct = rrate;
            cp_row.rv_risk = state_bool_str(rv_risk);
            cp_row.dd_valid = dn;
            cp_row.dd_critical = dd_crit_cnt;
            cp_row.dd_critical_pct = drate;
            cp_row.dd_risk = (clock != "14:30") ? state_bool_str(dd_risk) : "SOLO_DIAGNOSTICA";
            cp_row.correlation_source = source;
            cp_row.correlation_risk = state_bool_str(cr);
            cp_row.correlation_provisional = (at != close);
            cp_row.pairs_valid = cs.pairs_valid;
            cp_row.pairs_above_075 = cs.pairs_above_075;
            cp_row.pairs_critical = cs.pairs_critical;
            cp_row.correlation_breadth_pct = cs.correlation_breadth_pct;
            cp_row.pair_coverage_pct = cs.pair_coverage_pct;
            cp_row.risk_families = votes;
            cp_row.families_not_evaluable = missing;
            cp_row.applicable_families = static_cast<int>(applicable.size());
            cp_row.directional_risk = directional;
            cp_row.integrated_alarm = integrated;
            cp_row.clean_streak = clean;
            cp_row.episode_active = episode;
            cp_row.episode_reason =
                new_intraday_episode ? "NEW INTRADAY ALARM" : (episode ? "ALERT ONGOING" : "NO ALERT");
            cp_row.sell_limit = sell_limit(clock);
            cp_row.buy_limit = buy_limit(clock);
            cp_row.volume_valid = v_valid;
            cp_row.volume_above_p95 = v_above;
            cp_row.dd_current_valid = dd_cur_valid;
            cp_row.dd_current_above_floor = dd_cur_above_floor;
            cp_row.dd_current_max_pct = dd_cur_max;
            cp_row.rv_max_pct = rv_max;
            cp_row.volume_max = v_max;

            res.checkpoint_replay.push_back(cp_row);
            today_points.push_back(cp_row);

            // Peer degrees per asset at this checkpoint
            std::vector<int> deg_above(n, 0);
            std::vector<int> deg_crit(n, 0);
            for (const auto& pr : p_frame)
            {
                if (is_finite(pr.asset_correlation) && pr.asset_correlation > PAIR_LIMIT)
                {
                    auto ia = ticker_idx.find(pr.asset_ticker);
                    auto ib = ticker_idx.find(pr.peer_asset_ticker);
                    if (ia != ticker_idx.end() && ib != ticker_idx.end())
                    {
                        ++deg_above[ia->second];
                        ++deg_above[ib->second];
                        if (is_finite(pr.asset_window_return_pct) &&
                            is_finite(pr.peer_window_return_pct) &&
                            pr.asset_window_return_pct < 0.0 &&
                            pr.peer_window_return_pct < 0.0)
                        {
                            ++deg_crit[ia->second];
                            ++deg_crit[ib->second];
                        }
                    }
                }
            }

            for (int i = 0; i < n; ++i)
            {
                AssetReplayRow ar;
                ar.session_date = day;
                ar.clock_et = clock;
                ar.asset_ticker = tickers[i];
                ar.consensus_pp = c_val[i];
                ar.initial_weight_pct = weights[i] * 100.0;
                ar.sma_spread_pct = sp_vec[i];
                ar.preliminary_trend = pre_vec[i];
                ar.trend_signal = tsig_vec[i];
                ar.volume_ratio = vr_vec[i];
                ar.volume_p95_previous = vr_p95_vec[i];
                ar.volume_anomaly = vflag_vec[i];
                ar.return_between_checkpoints_pct = ret_vec[i];

                if (validtrend_vec[i])
                {
                    ar.individual_sell = ind_sell_vec[i];
                    ar.individual_buy = ind_buy_vec[i];
                    ar.trend_shock = shock_vec[i];
                    ar.trend_volume_condition = vol_vec[i];
                }
                ar.rv_pct = rv_pct_vec[i];
                ar.rv_p95 = rv_p95_vec[i];
                ar.rv_critical = rf_vec[i];
                if (is_finite(rv_pct_vec[i]))
                {
                    ar.rv_above_floor = (rv_pct_vec[i] > RV_FLOOR);
                }
                ar.drawdown_pct = dd_pct_vec[i];
                ar.dd_loss_pct = dd_loss_vec[i];
                ar.dd_p95 = dd_dt_vec[i];
                ar.dd_critical = dd_df_vec[i];
                if (is_finite(dd_loss_vec[i]))
                {
                    ar.dd_above_floor = (dd_loss_vec[i] > DD_FLOOR);
                }
                ar.recovery_pp = dd_rec_vec[i];
                ar.correlated_peers_above_075 = deg_above[i];
                ar.critical_correlated_peers = deg_crit[i];

                if (is_finite(c_val[i]) && c_val[i] != 0.0 &&
                    (pre_vec[i] == "SELL" || pre_vec[i] == "BUY"))
                {
                    ar.consensus_trend_concordance = (pre_vec[i] == direction_str(c_val[i]));
                }

                res.asset_replay.push_back(ar);
                today_assets.push_back(std::move(ar));
            }
        }

        const double rv_day = days_rv.empty() ? nan_val() : rate_pct(days_rv);

        std::vector<CheckpointReplayRow> pm;
        for (const auto& q : today_points)
        {
            if (q.clock_et == "14:30" || q.clock_et == "16:00")
            {
                pm.push_back(q);
            }
        }
        if (pm.empty() && !today_points.empty())
        {
            pm.push_back(today_points.back());
        }

        if (!pm.empty())
        {
            bool any_risk_pm = false;
            bool all_eval_pm = true;
            for (const auto& q : pm)
            {
                if (q.risk_families.value_or(0) > 0) any_risk_pm = true;
                if (q.families_not_evaluable.value_or(0) != 0) all_eval_pm = false;
            }
            if (any_risk_pm) prior_pm = true;
            else if (all_eval_pm) prior_pm = false;
            else prior_pm = std::nullopt;
        }
        else
        {
            prior_pm = std::nullopt;
        }

        const bool signal_day =
            episode_at_open || episode || saw_risk || (ca.has_value() && *ca);

        bool any_incomplete = false;
        int max_fam = 0;
        int incomplete_cnt = 0;
        std::string first_alarm_et;
        for (const auto& q : today_points)
        {
            const int rf = q.risk_families.value_or(0);
            const int fne = q.families_not_evaluable.value_or(0);
            if (rf > max_fam) max_fam = rf;
            if (fne > 0)
            {
                any_incomplete = true;
                ++incomplete_cnt;
            }
            if (q.integrated_alarm.value_or(false) && first_alarm_et.empty())
            {
                first_alarm_et = q.clock_et;
            }
        }

        std::string day_label = "NO SIGNAL";
        if (episode_at_open || episode) day_label = "ALERT";
        else if (saw_risk) day_label = "INTRADAY WATCH";
        else if (!ca.has_value() || any_incomplete) day_label = "DATA NOT EVALUABLE";

        // Causal Pre-Alert instrument
        std::set<std::string> stressed_1a;
        for (const auto& ta : today_assets)
        {
            if (ta.individual_sell.value_or(false) ||
                ta.rv_critical.value_or(false) ||
                ta.dd_critical.value_or(false))
            {
                stressed_1a.insert(ta.asset_ticker);
            }
        }

        std::set<std::string> corr_peers;
        if (!stressed_1a.empty())
        {
            auto cc_it = corr_by_session.find(day);
            if (cc_it != corr_by_session.end())
            {
                for (const auto& r : cc_it->second)
                {
                    if (is_finite(r.asset_correlation) && r.asset_correlation > PAIR_LIMIT)
                    {
                        const bool a_in = stressed_1a.count(r.asset_ticker) > 0;
                        const bool b_in = stressed_1a.count(r.peer_asset_ticker) > 0;
                        if (a_in && !b_in) corr_peers.insert(r.peer_asset_ticker);
                        else if (b_in && !a_in) corr_peers.insert(r.asset_ticker);
                    }
                }
            }
        }

        std::set<std::string> assets_tot = stressed_1a;
        assets_tot.insert(corr_peers.begin(), corr_peers.end());
        const int n_a1 = static_cast<int>(stressed_1a.size());
        const int n_atot = static_cast<int>(assets_tot.size());
        const double leva_asset = (n_a1 > 0) ? (static_cast<double>(n_atot) / static_cast<double>(n_a1)) : nan_val();

        int n_e1 = 0;
        int n_etot = 0;
        double massa_1a = nan_val();
        double massa_tot = nan_val();
        double leva_etf = nan_val();
        double leva_massa = nan_val();

        auto hm_it = holdings_by_day.find(day);
        if (hm_it != holdings_by_day.end())
        {
            const auto& mat = hm_it->second;
            const std::size_t n_etfs = mat.etf_list.size();
            std::vector<double> w1(n_etfs, 0.0);
            std::vector<double> wt(n_etfs, 0.0);

            for (int i = 0; i < n; ++i)
            {
                const bool in_1a = stressed_1a.count(tickers[i]) > 0;
                const bool in_tot = assets_tot.count(tickers[i]) > 0;
                if (!in_1a && !in_tot) continue;
                for (std::size_t j = 0; j < n_etfs; ++j)
                {
                    const double w = mat.weights[i][j];
                    if (in_1a) w1[j] += w;
                    if (in_tot) wt[j] += w;
                }
            }

            double sum_w1 = 0.0, sum_wt = 0.0;
            for (std::size_t j = 0; j < n_etfs; ++j)
            {
                if (w1[j] > 0.0) ++n_e1;
                if (wt[j] > 0.0) ++n_etot;
                sum_w1 += w1[j];
                sum_wt += wt[j];
            }
            massa_1a = (n_a1 > 0 && n_etfs > 0) ? (sum_w1 / static_cast<double>(n_etfs)) : 0.0;
            massa_tot = (n_atot > 0 && n_etfs > 0) ? (sum_wt / static_cast<double>(n_etfs)) : 0.0;
            leva_etf = (n_e1 > 0) ? (static_cast<double>(n_etot) / static_cast<double>(n_e1)) : nan_val();
            leva_massa = (n_a1 > 0 && massa_1a > 0.0) ? (massa_tot / massa_1a) : nan_val();
        }
        else
        {
            std::set<std::string> e1_set, et_set;
            for (const auto& ev : day_events)
            {
                if (stressed_1a.count(ev.asset_ticker) > 0) e1_set.insert(ev.etf_ticker);
                if (assets_tot.count(ev.asset_ticker) > 0) et_set.insert(ev.etf_ticker);
            }
            n_e1 = static_cast<int>(e1_set.size());
            n_etot = static_cast<int>(et_set.size());
            leva_etf = (n_e1 > 0) ? (static_cast<double>(n_etot) / static_cast<double>(n_e1)) : nan_val();
        }

        double leva_domino = nan_val();
        {
            std::vector<double> parts;
            if (is_finite(leva_asset)) parts.push_back(leva_asset);
            if (is_finite(leva_massa)) parts.push_back(leva_massa);
            if (!parts.empty()) leva_domino = mean_valid(parts);
        }

        const double close_corr_pct =
            today_points.empty() ? nan_val() : today_points.back().correlation_breadth_pct;
        const double close_crit_pairs =
            (today_points.empty() || !today_points.back().pairs_critical.has_value())
                ? nan_val()
                : static_cast<double>(*today_points.back().pairs_critical);

        const double mediana_corr_prev =
            (static_cast<int>(corr_history_causal.size()) >= PREALERT_MIN_CORR_HISTORY)
                ? median_valid(corr_history_causal)
                : nan_val();
        const double leva_corr =
            (is_finite(close_corr_pct) && is_finite(mediana_corr_prev) && mediana_corr_prev > 0.0)
                ? (close_corr_pct / mediana_corr_prev)
                : nan_val();

        const bool ch_rete =
            is_finite(close_corr_pct) && close_corr_pct >= PREALERT_CORR_HIGH_PCT &&
            is_finite(leva_corr) && leva_corr >= PREALERT_CORR_LEVA_MIN &&
            ((is_finite(leva_domino) && leva_domino >= PREALERT_DOMINO_MIN) ||
             (is_finite(massa_tot) && massa_tot >= PREALERT_MASSA_MIN_PCT) ||
             (is_finite(close_crit_pairs) && close_crit_pairs >= static_cast<double>(PREALERT_PAIRS_CRIT_MIN)));

        const bool ch_intra =
            (max_fam == 1) &&
            ((is_finite(close_corr_pct) && close_corr_pct >= PREALERT_CORR_MOD_PCT) ||
             (n_atot >= PREALERT_ASSETS_TOT_MIN) ||
             (is_finite(leva_massa) && leva_massa >= PREALERT_MASSA_LEVA_MIN));

        const bool ch_cons =
            is_finite(collective) &&
            (collective >= PREALERT_CONS_STRONG_PP ||
             (collective >= PREALERT_CONS_ATT_PP &&
              ((is_finite(close_corr_pct) && close_corr_pct >= PREALERT_CORR_HIGH_PCT) ||
               n_etot >= PREALERT_ETF_TOT_MIN)));

        std::vector<std::string> pre_channels;
        if (ch_rete) pre_channels.push_back("RETE_LEVA");
        if (ch_intra) pre_channels.push_back("INTRADAY_RETE");
        if (ch_cons) pre_channels.push_back("CONSENSUS_PREP");
        const bool pre_active = !pre_channels.empty();

        std::string pre_grade = "NO";
        if (pre_channels.size() >= 2 ||
            (ch_rete && ((is_finite(leva_corr) && leva_corr >= 2.5) ||
                         (is_finite(close_corr_pct) && close_corr_pct >= 5.0))) ||
            (ch_cons && is_finite(collective) && collective >= PREALERT_CONS_STRONG_PP))
        {
            pre_grade = "HIGH_CALLOUT";
        }
        else if (pre_active)
        {
            pre_grade = "MODERATE_CALLOUT";
        }

        std::string escalation_level = "NORMAL";
        if ((ca.has_value() && *ca) || saw_integrated) escalation_level = "FULL_ALERT";
        else if (episode_at_open || episode) escalation_level = pre_active ? "PROPAGATION" : "ALERT_ONGOING";
        else if (pre_active) escalation_level = "PRE_ALERT";
        else if (max_fam == 1) escalation_level = "CAUTION";

        if (is_finite(close_corr_pct))
        {
            corr_history_causal.push_back(close_corr_pct);
        }

        std::string pre_channels_joined = "NONE";
        if (!pre_channels.empty())
        {
            pre_channels_joined.clear();
            for (std::size_t k = 0; k < pre_channels.size(); ++k)
            {
                if (k > 0) pre_channels_joined += " | ";
                pre_channels_joined += pre_channels[k];
            }
        }

        int ind_ext_cnt = 0, ext_buy_cnt = 0, ext_sell_cnt = 0;
        int cons_valid_cnt = 0;
        for (int i = 0; i < n; ++i)
        {
            if (is_finite(c_val[i])) ++cons_valid_cnt;
            if (extreme_vec[i].value_or(false))
            {
                ++ind_ext_cnt;
                if (c_val[i] > 0.0) ++ext_buy_cnt;
                else if (c_val[i] < 0.0) ++ext_sell_cnt;
            }
        }

        int etf_15_cnt = 0, etf_20_cnt = 0;
        for (const auto& ev : day_events)
        {
            if (ev.high_directional_reliability) ++etf_15_cnt;
            if (ev.max_directional_reliability) ++etf_20_cnt;
        }

        int pm_max_fam = 0;
        for (const auto& q : pm)
        {
            const int rf = q.risk_families.value_or(0);
            if (rf > pm_max_fam) pm_max_fam = rf;
        }

        DailyReplayRow dr;
        dr.session_date = day;
        dr.close_et = closeclock;
        dr.integrated_diagnostic_at_open = carried;
        dr.consensus_active = state_bool_str(ca);
        dr.consensus_collective_pp = collective;
        dr.consensus_collective_peak = state_bool_str(cp);
        dr.consensus_collective_extreme = state_bool_str(ce);
        dr.consensus_assets_valid = cons_valid_cnt;
        dr.consensus_individual_extremes = ind_ext_cnt;
        dr.consensus_extreme_buy = ext_buy_cnt;
        dr.consensus_extreme_sell = ext_sell_cnt;
        dr.etf_events_above_1_5 = etf_15_cnt;
        dr.etf_events_above_2 = etf_20_cnt;
        dr.portfolio_weighted_opening_gap_pct = weighted_gap;
        dr.opening_gap_valid = gap_valid_cnt;
        dr.gap_concordant = gap_concordant_cnt;
        dr.gap_evaluable = gap_evaluable_cnt;
        dr.prior_corr_breadth_pct = prior_stats.correlation_breadth_pct;
        dr.daily_rv_critical_pct = rv_day;
        if (is_finite(rv_day)) dr.daily_rv_above_20 = (rv_day > 20.0);
        dr.any_intraday_family = saw_risk;
        dr.integrated_alarm_any = saw_integrated;
        dr.max_risk_families = max_fam;
        dr.first_integrated_alarm_et = first_alarm_et;
        dr.intraday_incomplete_checkpoints = incomplete_cnt;
        dr.operational_day = day_label;
        dr.signal_day = signal_day;
        dr.episode_before_open = episode_before;
        dr.episode_at_open = episode_at_open;
        dr.episode_at_close = episode;
        dr.opening_episode_reason = opening_reason;
        dr.previous_pm_relevant = state_bool_str(previous_pm);
        dr.pm_relevant = state_bool_str(prior_pm);
        dr.pm_max_families = pm_max_fam;
        dr.close_correlation_breadth_pct = close_corr_pct;
        dr.close_critical_pairs = close_crit_pairs;
        dr.portfolio_open_to_close_pct =
            today_points.empty() ? nan_val() : today_points.back().portfolio_open_to_checkpoint_pct;
        dr.integrated_diagnostic_at_close = state;
        dr.carry_next_session = episode && (!prior_pm.has_value() || *prior_pm);
        dr.scenario = "CONSENSUS_" + state_bool_str(ca) + "__INTEGRATO_" +
                      (saw_integrated ? "SI" : "NO");
        dr.pre_allerta_attiva = state_bool_str(std::optional<bool>(pre_active));
        dr.pre_allerta_grado = pre_grade;
        dr.pre_allerta_canali = pre_channels_joined;
        dr.pre_allerta_livello = escalation_level;
        dr.pre_allerta_asset_1a_istanza = n_a1;
        dr.pre_allerta_asset_totali_corr = n_atot;
        dr.pre_allerta_etf_1a_istanza = n_e1;
        dr.pre_allerta_etf_totali_corr = n_etot;
        dr.pre_allerta_massa_1a_avg_etf_pct = massa_1a;
        dr.pre_allerta_massa_tot_avg_etf_pct = massa_tot;
        dr.pre_allerta_leva_asset_x = leva_asset;
        dr.pre_allerta_leva_etf_x = leva_etf;
        dr.pre_allerta_leva_massa_x = leva_massa;
        dr.pre_allerta_leva_corr_vs_mediana_x = leva_corr;
        dr.pre_allerta_leva_domino_x = leva_domino;

        res.daily_replay.push_back(std::move(dr));
    }

    // scenario_summary
    {
        std::map<std::pair<std::string, bool>, int> counts;
        for (const auto& d : res.daily_replay)
        {
            ++counts[{d.consensus_active, d.integrated_alarm_any}];
        }
        for (const auto& kv : counts)
        {
            res.scenario_summary.push_back({kv.first.first, kv.first.second, kv.second});
        }
    }

    // thresholds table
    {
        auto add = [&](const std::string& p, double v) {
            res.thresholds.push_back({p, v});
        };
        add("Collective_Consensus_Peak_PP", peak_thr);
        add("Collective_Consensus_Extreme_PP", extreme_thr);
        add("RV_Breadth_Pct", RV_BREADTH);
        add("RV_Floor_Pct", RV_FLOOR);
        add("DD_Floor_Pct", DD_FLOOR);
        add("ETF_Individual_Extreme_PP", etf_extreme_thr);
        add("ETF_Individual_Reliable_PP", ETF_RELIABLE_PP);
        add("ETF_Individual_Max_Reliable_PP", ETF_MAX_RELIABLE_PP);
        add("Trend_Return_Pct", TREND_RETURN_THRESHOLD_PCT);
        add("Volume_Min_History", static_cast<double>(VOLUME_MIN_HISTORY));
        add("DD_Breadth_Pct_EXPERIMENTAL", DD_BREADTH);
        add("Correlation_Breadth_Pct", CORR_BREADTH);
        add("Pearson", PAIR_LIMIT);
        add("Minimum_Coverage_EXPERIMENTAL", MIN_COVERAGE);
        add("Families_To_Alarm_EXPERIMENTAL", static_cast<double>(FAMILIES_TO_ALARM));
        add("Clean_To_Clear_EXPERIMENTAL", static_cast<double>(CLEAN_TO_CLEAR));
        add("Partial_Corr_Vote_EXPERIMENTAL", PARTIAL_CORR_VOTE ? 1.0 : 0.0);

        for (const char* c : CLOCKS) add(std::string("SELL_") + c, static_cast<double>(sell_limit(c)));
        for (const char* c : CLOCKS) add(std::string("BUY_") + c, static_cast<double>(buy_limit(c)));
        for (const char* c : CLOCKS) add(std::string("Spread_P95_") + c, spread_p95(c));
        for (const char* c : CLOCKS) add(std::string("Spread_Tukey_") + c, spread_extreme(c));

        add("PreAlert_Corr_Mod_Pct", PREALERT_CORR_MOD_PCT);
        add("PreAlert_Corr_High_Pct", PREALERT_CORR_HIGH_PCT);
        add("PreAlert_Corr_Leva_Min_x", PREALERT_CORR_LEVA_MIN);
        add("PreAlert_Domino_Min_x", PREALERT_DOMINO_MIN);
        add("PreAlert_Massa_Min_Pct", PREALERT_MASSA_MIN_PCT);
        add("PreAlert_Massa_Leva_Min_x", PREALERT_MASSA_LEVA_MIN);
        add("PreAlert_Pairs_Crit_Min", static_cast<double>(PREALERT_PAIRS_CRIT_MIN));
        add("PreAlert_Assets_Tot_Min", static_cast<double>(PREALERT_ASSETS_TOT_MIN));
        add("PreAlert_ETF_Tot_Min", static_cast<double>(PREALERT_ETF_TOT_MIN));
        add("PreAlert_Consensus_Att_PP", PREALERT_CONS_ATT_PP);
        add("PreAlert_Consensus_Strong_PP", PREALERT_CONS_STRONG_PP);
        add("PreAlert_Min_Corr_History", static_cast<double>(PREALERT_MIN_CORR_HISTORY));
    }

    // sensitivity_families
    for (int k : {1, 2, 3, 4})
    {
        int checkpoints = 0;
        std::set<std::string> sess_set;
        for (const auto& q : res.checkpoint_replay)
        {
            if (q.clock_et == "11:30" || q.clock_et == "13:00" ||
                q.clock_et == "14:30" || q.clock_et == "16:00")
            {
                if (q.risk_families.value_or(0) >= k && q.directional_risk.value_or(false))
                {
                    ++checkpoints;
                    sess_set.insert(q.session_date);
                }
            }
        }
        res.sensitivity_families.push_back({k, checkpoints, static_cast<int>(sess_set.size())});
    }

    // frozen_asset_consensus_thresholds
    for (const auto& t : tickers)
    {
        res.frozen_asset_consensus_thresholds.push_back({t, cons_out.pa_asset_thresholds[t]});
    }

    return res;
}

} // namespace b13