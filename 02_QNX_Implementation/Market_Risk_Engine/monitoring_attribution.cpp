#include "monitoring_attribution.hpp"
#include "math_calendar_utils.hpp"

#include <algorithm>
#include <map>
#include <set>
#include <stdexcept>
#include <tuple>
#include <utility>
#include <vector>

namespace b13
{

void add_parallel_monitoring(SimulationResult& result)
{
    // 1. Correlation evolution across all 1,225 pairs at every checkpoint
    std::vector<PairCorrelationReplayRow> pairs = result.pair_correlation_replay;
    std::stable_sort(pairs.begin(), pairs.end(),
                     [](const PairCorrelationReplayRow& a, const PairCorrelationReplayRow& b) {
                         return std::tie(a.session_date, a.asset_ticker, a.peer_asset_ticker, a.clock_et) <
                                std::tie(b.session_date, b.asset_ticker, b.peer_asset_ticker, b.clock_et);
                     });

    for (std::size_t i = 1; i < pairs.size(); ++i)
    {
        const auto& p0 = pairs[i - 1];
        const auto& p1 = pairs[i];
        if (std::tie(p0.session_date, p0.asset_ticker, p0.peer_asset_ticker, p0.clock_et) ==
            std::tie(p1.session_date, p1.asset_ticker, p1.peer_asset_ticker, p1.clock_et))
        {
            throw std::runtime_error("Duplicate pair/clock in pair_correlation_replay.");
        }
    }

    std::vector<CorrEvolutionRow> evolution;
    evolution.reserve(pairs.size());

    for (std::size_t i = 0; i < pairs.size(); ++i)
    {
        const auto& cur = pairs[i];
        const bool same_key = (i > 0) &&
                              (pairs[i - 1].session_date == cur.session_date) &&
                              (pairs[i - 1].asset_ticker == cur.asset_ticker) &&
                              (pairs[i - 1].peer_asset_ticker == cur.peer_asset_ticker);

        CorrEvolutionRow ev;
        ev.base = cur;
        ev.pearson_threshold = PAIR_LIMIT;

        if (same_key)
        {
            ev.previous_clock_et = pairs[i - 1].clock_et;
            ev.previous_pearson = pairs[i - 1].asset_correlation;
        }

        const bool comparable = is_finite(cur.asset_correlation) && is_finite(ev.previous_pearson);
        const bool current_above = is_finite(cur.asset_correlation) && (cur.asset_correlation > PAIR_LIMIT);
        const bool old_above = is_finite(ev.previous_pearson) && (ev.previous_pearson > PAIR_LIMIT);

        if (comparable)
        {
            ev.delta_pearson = cur.asset_correlation - ev.previous_pearson;
            ev.pearson_increase = (ev.delta_pearson > 0.0);
            ev.crosses_above_075 = (current_above && !old_above);
            ev.falls_below_or_equal_075 = (!current_above && old_above);
        }

        if (cur.clock_et == "09:30")
        {
            ev.correlation_change = "BASE_APERTURA";
        }
        else if (!comparable)
        {
            ev.correlation_change = "NOT_EVALUABLE";
        }
        else if (current_above && !old_above)
        {
            ev.correlation_change = "SUPERA_075";
        }
        else if (!current_above && old_above)
        {
            ev.correlation_change = "SCENDE_A_075_O_MENO";
        }
        else if (ev.delta_pearson > 0.0)
        {
            ev.correlation_change = "INCREASES";
        }
        else if (ev.delta_pearson < 0.0)
        {
            ev.correlation_change = "DECREASES";
        }
        else
        {
            ev.correlation_change = "INVARIATA";
        }

        evolution.push_back(std::move(ev));
    }

    std::stable_sort(evolution.begin(), evolution.end(),
                     [](const CorrEvolutionRow& a, const CorrEvolutionRow& b) {
                         return std::tie(a.base.session_date, a.base.clock_et,
                                         a.base.asset_ticker, a.base.peer_asset_ticker) <
                                std::tie(b.base.session_date, b.base.clock_et,
                                         b.base.asset_ticker, b.base.peer_asset_ticker);
                     });

    std::vector<CorrEvolutionRow> report_evo;
    for (const auto& ev : evolution)
    {
        const bool above = is_finite(ev.base.asset_correlation) && (ev.base.asset_correlation > PAIR_LIMIT);
        const bool inc = ev.pearson_increase.value_or(false);
        const bool fell = ev.falls_below_or_equal_075.value_or(false);
        if (above || inc || fell)
        {
            report_evo.push_back(ev);
        }
    }

    result.correlation_evolution_all_pairs = std::move(evolution);
    result.correlation_evolution_report = std::move(report_evo);

    // 2. Dual track membership (focus_opening_gap & focus_asset_intraday)
    std::map<std::string, std::vector<std::string>> clocks_by_day;
    for (const auto& q : result.checkpoint_replay)
    {
        if (q.clock_et != "09:35")
        {
            clocks_by_day[q.session_date].push_back(q.clock_et);
        }
    }

    std::map<std::pair<std::string, std::string>, std::set<std::string>> anchors_by_day_clock;
    for (const auto& a : result.consensus_correlation_anchors)
    {
        anchors_by_day_clock[{a.session_date, a.clock_et}].insert(a.consensus_asset);
    }

    std::map<std::pair<std::string, std::string>, std::map<std::string, std::set<std::string>>> peers_by_day_clock;
    for (const auto& p : result.consensus_correlated_peers)
    {
        peers_by_day_clock[{p.session_date, p.clock_et}][p.peer_asset_ticker].insert(p.consensus_asset);
    }

    std::map<std::pair<std::string, std::string>, const OpeningConsensusGapRow*> opening_map;
    for (const auto& o : result.opening_consensus_gap)
    {
        opening_map[{o.session_date, o.asset_ticker}] = &o;
    }

    std::map<std::tuple<std::string, std::string, std::string>, const AssetReplayRow*> asset_map;
    for (const auto& a : result.asset_replay)
    {
        asset_map[{a.session_date, a.clock_et, a.asset_ticker}] = &a;
    }

    auto join_set = [](const std::set<std::string>& s) -> std::string {
        std::string out;
        bool first = true;
        for (const auto& item : s)
        {
            if (!first) out += ", ";
            out += item;
            first = false;
        }
        return out;
    };

    result.focus_opening_gap.clear();
    result.focus_asset_intraday.clear();

    for (const auto& kv : clocks_by_day)
    {
        const std::string& day = kv.first;
        std::map<std::string, std::string> first_seen;
        std::map<std::string, std::set<std::string>> seen_links;

        for (const std::string& clock : kv.second)
        {
            const std::set<std::string> empty_direct;
            auto da_it = anchors_by_day_clock.find({day, clock});
            const auto& direct = (da_it != anchors_by_day_clock.end()) ? da_it->second : empty_direct;

            const std::map<std::string, std::set<std::string>> empty_links;
            auto pl_it = peers_by_day_clock.find({day, clock});
            const auto& active_links = (pl_it != peers_by_day_clock.end()) ? pl_it->second : empty_links;

            for (const auto& lk : active_links)
            {
                seen_links[lk.first].insert(lk.second.begin(), lk.second.end());
            }

            std::set<std::string> union_now = direct;
            for (const auto& lk : active_links)
            {
                union_now.insert(lk.first);
            }
            for (const auto& t : union_now)
            {
                if (first_seen.find(t) == first_seen.end())
                {
                    first_seen[t] = clock;
                }
            }

            for (const auto& fs : first_seen)
            {
                const std::string& t = fs.first;
                const std::string& first_clk = fs.second;

                auto cur_it = active_links.find(t);
                const std::set<std::string> current_links =
                    (cur_it != active_links.end()) ? cur_it->second : std::set<std::string>{};
                auto his_it = seen_links.find(t);
                const std::set<std::string> history_links =
                    (his_it != seen_links.end()) ? his_it->second : std::set<std::string>{};

                const bool is_direct = (direct.count(t) > 0);
                const bool peer_cur = !current_links.empty();
                const std::string role =
                    is_direct ? "DIRECT" : (peer_cur ? "CORRELATED_ATTUALE" : "CORRELATED_GIA_OSSERVATO");

                if (clock == "09:30")
                {
                    auto om_it = opening_map.find({day, t});
                    if (om_it == opening_map.end())
                    {
                        throw std::runtime_error("Missing opening_consensus_gap row for focus_opening_gap.");
                    }
                    FocusOpeningGapRow fg;
                    fg.session_date = day;
                    fg.asset_ticker = t;
                    fg.tracking_role = role;
                    fg.first_tracked_clock_et = first_clk;
                    fg.direct_consensus_asset = is_direct;
                    fg.peer_above_075_current = peer_cur;
                    fg.current_consensus_links = join_set(current_links);
                    fg.observed_consensus_links = join_set(history_links);
                    fg.opening = *(om_it->second);
                    fg.clock_et = "09:35";
                    result.focus_opening_gap.push_back(std::move(fg));
                }
                else if (clock == "11:30" || clock == "13:00" ||
                         clock == "14:30" || clock == "16:00")
                {
                    auto am_it = asset_map.find({day, clock, t});
                    if (am_it == asset_map.end())
                    {
                        throw std::runtime_error("Missing asset_replay row for focus_asset_intraday.");
                    }
                    FocusAssetIntradayRow fi;
                    fi.session_date = day;
                    fi.clock_et = clock;
                    fi.asset_ticker = t;
                    fi.tracking_role = role;
                    fi.first_tracked_clock_et = first_clk;
                    fi.direct_consensus_asset = is_direct;
                    fi.peer_above_075_current = peer_cur;
                    fi.current_consensus_links = join_set(current_links);
                    fi.observed_consensus_links = join_set(history_links);
                    fi.asset = *(am_it->second);
                    fi.trend_sell_spread_threshold_pct = -0.5;
                    fi.trend_buy_spread_threshold_pct = 0.5;
                    fi.trend_spread_p95_pct = spread_p95(clock);
                    fi.trend_spread_tukey_pct = spread_extreme(clock);
                    fi.trend_return_threshold_pct = TREND_RETURN_THRESHOLD_PCT;
                    fi.dd_diagnostic_only = (clock == "14:30");
                    result.focus_asset_intraday.push_back(std::move(fi));
                }
            }
        }
    }
}

void build_alert_asset_map(SimulationResult& result)
{
    std::set<std::string> alert_days;
    std::map<std::string, bool> episode_at_close_by_day;

    for (const auto& d : result.daily_replay)
    {
        episode_at_close_by_day[d.session_date] = d.episode_at_close;
        const std::string op_up = to_upper_ascii(trim(d.operational_day));
        if (op_up == "ALLERTA" || op_up == "ALERT" ||
            d.episode_at_open || d.episode_at_close)
        {
            alert_days.insert(d.session_date);
        }
    }

    using Key = std::pair<std::string, std::string>; // (session_date, ticker)
    std::map<Key, std::vector<std::pair<std::string, std::string>>> direct_sources;
    std::set<std::string> active_episode_assets;

    auto add_direct = [&](const std::string& day,
                          const std::string& ticker,
                          const std::string& source,
                          const std::string& clock) {
        direct_sources[{day, ticker}].emplace_back(source, clock);
    };

    for (const std::string& day : alert_days)
    {
        for (const std::string& ticker : active_episode_assets)
        {
            add_direct(day, ticker, "ALLERTA_PERSISTENTE", "INHERITED");
        }

        std::set<std::string> active_clocks;
        std::map<std::string, const CheckpointReplayRow*> cp_by_clock;
        for (const auto& q : result.checkpoint_replay)
        {
            if (q.session_date == day)
            {
                cp_by_clock[q.clock_et] = &q;
                if (q.episode_active)
                {
                    active_clocks.insert(q.clock_et);
                }
            }
        }

        for (const auto& a : result.consensus_correlation_anchors)
        {
            if (a.session_date == day)
            {
                add_direct(day, a.consensus_asset, "CONSENSUS", a.clock_et);
            }
        }

        for (const std::string& clock : active_clocks)
        {
            auto cp_it = cp_by_clock.find(clock);
            if (cp_it == cp_by_clock.end()) continue;
            const auto& q = *(cp_it->second);

            const bool tr_yes = is_yes_str(q.trend_risk);
            const bool rv_yes = is_yes_str(q.rv_risk);
            const bool dd_yes = is_yes_str(q.dd_risk);

            for (const auto& ax : result.asset_replay)
            {
                if (ax.session_date != day || ax.clock_et != clock) continue;

                if (tr_yes && ax.preliminary_trend == "SELL")
                {
                    add_direct(day, ax.asset_ticker, "TREND_SELL", clock);
                }
                if (rv_yes && ax.rv_critical.value_or(false))
                {
                    add_direct(day, ax.asset_ticker, "REALIZED_VOLATILITY", clock);
                }
                if (dd_yes && ax.dd_critical.value_or(false))
                {
                    add_direct(day, ax.asset_ticker, "DRAWDOWN", clock);
                }
                if (ax.individual_sell.value_or(false))
                {
                    add_direct(day, ax.asset_ticker, "TREND_SELL_INDIVIDUALE", clock);
                }
            }
        }

        std::set<std::string> current_assets;
        for (const auto& kv : direct_sources)
        {
            if (kv.first.first == day)
            {
                current_assets.insert(kv.first.second);
            }
        }
        const bool ep_open = episode_at_close_by_day[day];
        active_episode_assets = ep_open ? current_assets : std::set<std::string>{};
    }

    auto join_sorted_set = [](const std::set<std::string>& s) -> std::string {
        std::string out;
        bool first = true;
        for (const auto& v : s)
        {
            if (!first) out += ", ";
            out += v;
            first = false;
        }
        return out;
    };

    std::vector<AlertAssetMapRow> rows;
    for (const auto& kv : direct_sources)
    {
        std::set<std::string> srcs;
        std::set<std::string> clks;
        for (const auto& ev : kv.second)
        {
            srcs.insert(ev.first);
            clks.insert(ev.second);
        }
        AlertAssetMapRow r;
        r.session_date = kv.first.first;
        r.asset_ticker = kv.first.second;
        r.role = "DIRECT";
        r.origine_segnale = join_sorted_set(srcs);
        r.checkpoint_et = join_sorted_set(clks);
        r.asset_diretto_collegato = kv.first.second;
        r.pearson_massimo = nan_val();
        r.soglia_pearson = PAIR_LIMIT;
        rows.push_back(std::move(r));
    }

    for (const auto& kv : direct_sources)
    {
        const std::string& day = kv.first.first;
        const std::string& ticker = kv.first.second;

        struct PeerAgg
        {
            double max_pearson = nan_val();
            std::set<std::string> clocks;
        };
        std::map<std::string, PeerAgg> peer_map;

        for (const auto& p : result.pair_correlation_replay)
        {
            if (p.session_date != day) continue;
            if (!is_finite(p.asset_correlation) || p.asset_correlation <= PAIR_LIMIT) continue;

            std::string peer;
            if (p.asset_ticker == ticker) peer = p.peer_asset_ticker;
            else if (p.peer_asset_ticker == ticker) peer = p.asset_ticker;
            else continue;

            if (peer == ticker) continue;
            auto& agg = peer_map[peer];
            if (!is_finite(agg.max_pearson) || p.asset_correlation > agg.max_pearson)
            {
                agg.max_pearson = p.asset_correlation;
            }
            agg.clocks.insert(p.clock_et);
        }

        for (const auto& pm : peer_map)
        {
            AlertAssetMapRow r;
            r.session_date = day;
            r.asset_ticker = pm.first;
            r.role = "CORRELATED";
            r.origine_segnale = "CORRELAZIONE_PEARSON";
            r.checkpoint_et = join_sorted_set(pm.second.clocks);
            r.asset_diretto_collegato = ticker;
            r.pearson_massimo = pm.second.max_pearson;
            r.soglia_pearson = PAIR_LIMIT;
            rows.push_back(std::move(r));
        }
    }

    std::sort(rows.begin(), rows.end(),
              [](const AlertAssetMapRow& a, const AlertAssetMapRow& b) {
                  if (a.session_date != b.session_date) return a.session_date < b.session_date;
                  if (a.role != b.role) return a.role < b.role;
                  if (a.asset_diretto_collegato != b.asset_diretto_collegato)
                      return a.asset_diretto_collegato < b.asset_diretto_collegato;

                  const bool af = is_finite(a.pearson_massimo);
                  const bool bf = is_finite(b.pearson_massimo);
                  if (af != bf) return af; // finite before NaN
                  if (af && a.pearson_massimo != b.pearson_massimo)
                      return a.pearson_massimo > b.pearson_massimo;
                  return a.asset_ticker < b.asset_ticker;
              });

    result.alert_asset_map = std::move(rows);
}

} // namespace b13