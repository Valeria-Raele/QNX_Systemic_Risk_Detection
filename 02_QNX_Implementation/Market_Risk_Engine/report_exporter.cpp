#include "report_exporter.hpp"
#include "math_calendar_utils.hpp"
#include <zlib.h>

#include <algorithm>
#include <array>
#include <cerrno>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <ctime>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <map>
#include <set>
#include <sstream>
#include <tuple>
#include <utility>
#include <vector>

#ifdef _WIN32
#include <direct.h>
#else
#include <sys/stat.h>
#include <sys/types.h>
#endif

namespace b13
{

namespace
{

bool make_single_dir(const std::string& path)
{
    if (path.empty()) return true;
#ifdef _WIN32
    const int rc = _mkdir(path.c_str());
    return rc == 0 || errno == EEXIST;
#else
    const int rc = mkdir(path.c_str(), 0755);
    return rc == 0 || errno == EEXIST;
#endif
}

bool ensure_directory(const std::string& dir_path)
{
    std::string clean = dir_path;
    while (!clean.empty() && (clean.back() == '/' || clean.back() == '\\'))
    {
        clean.pop_back();
    }
    if (clean.empty()) return true;

    std::string current;
    for (std::size_t i = 0; i < clean.size(); ++i)
    {
        const char c = clean[i];
        current.push_back(c);
        if ((c == '/' || c == '\\') && current.size() > 1)
        {
            if (current.back() == ':' || (current.size() == 3 && current[1] == ':'))
                continue;
            make_single_dir(current.substr(0, current.size() - 1));
        }
    }
    return make_single_dir(clean);
}

std::string join_path(const std::string& dir, const std::string& file)
{
    std::string clean = dir;
    while (!clean.empty() && (clean.back() == '/' || clean.back() == '\\'))
    {
        clean.pop_back();
    }
    if (clean.empty()) return file;
    return clean + "/" + file;
}

std::string csv_escape(const std::string& cell)
{
    bool needs_quotes = false;
    for (char c : cell)
    {
        if (c == ',' || c == '"' || c == '\n' || c == '\r')
        {
            needs_quotes = true;
            break;
        }
    }
    if (!needs_quotes) return cell;
    std::string out = "\"";
    for (char c : cell)
    {
        if (c == '"') out += "\"\"";
        else out.push_back(c);
    }
    out.push_back('"');
    return out;
}

struct StrTable
{
    std::vector<std::string> headers;
    std::vector<std::vector<std::string>> rows;
};

std::string to_csv_string(const StrTable& tbl)
{
    std::ostringstream oss;
    for (std::size_t j = 0; j < tbl.headers.size(); ++j)
    {
        if (j > 0) oss << ',';
        oss << csv_escape(tbl.headers[j]);
    }
    oss << '\n';
    for (const auto& r : tbl.rows)
    {
        for (std::size_t j = 0; j < tbl.headers.size(); ++j)
        {
            if (j > 0) oss << ',';
            if (j < r.size()) oss << csv_escape(r[j]);
        }
        oss << '\n';
    }
    return oss.str();
}

std::string fmt_bool_py(bool v)
{
    return v ? "True" : "False";
}

double get_threshold(const SimulationResult& res, const std::string& param)
{
    for (const auto& t : res.thresholds)
    {
        if (t.parameter == param) return t.value;
    }
    return nan_val();
}

// ============================================================
// Table serializers (exact BOX 13 column names & order)
// ============================================================

StrTable build_daily_replay_table(const SimulationResult& res)
{
    StrTable t;
    t.headers = {
        "Session_Date", "Close_ET", "Integrated_Diagnostic_At_Open", "Consensus_Active",
        "Consensus_Collective_PP", "Consensus_Collective_Peak", "Consensus_Collective_Extreme",
        "Consensus_Assets_Valid", "Consensus_Individual_Extremes", "Consensus_Extreme_BUY",
        "Consensus_Extreme_SELL", "ETF_Events_Above_1_5", "ETF_Events_Above_2",
        "Portfolio_Weighted_Opening_Gap_Pct", "Opening_Gap_Valid", "Gap_Concordant",
        "Gap_Evaluable", "Prior_Corr_Breadth_Pct", "Daily_RV_Critical_Pct",
        "Daily_RV_Above_20", "Any_Intraday_Family", "Integrated_Alarm_Any",
        "Max_Risk_Families", "First_Integrated_Alarm_ET", "Intraday_Incomplete_Checkpoints",
        "Operational_Day", "Signal_Day", "Episode_Before_Open", "Episode_At_Open",
        "Episode_At_Close", "Opening_Episode_Reason", "Previous_PM_Relevant", "PM_Relevant",
        "PM_Max_Families", "Close_Correlation_Breadth_Pct", "Close_Critical_Pairs",
        "Portfolio_Open_To_Close_Pct", "Integrated_Diagnostic_At_Close", "Carry_Next_Session",
        "Scenario", "Pre_Allerta_Attiva", "Pre_Allerta_Grado", "Pre_Allerta_Canali",
        "Pre_Allerta_Livello", "Pre_Allerta_Asset_1a_Istanza", "Pre_Allerta_Asset_Totali_Corr",
        "Pre_Allerta_ETF_1a_Istanza", "Pre_Allerta_ETF_Totali_Corr",
        "Pre_Allerta_Massa_1a_Avg_ETF_Pct", "Pre_Allerta_Massa_Tot_Avg_ETF_Pct",
        "Pre_Allerta_Leva_Asset_x", "Pre_Allerta_Leva_ETF_x", "Pre_Allerta_Leva_Massa_x",
        "Pre_Allerta_Leva_Corr_Vs_Mediana_x", "Pre_Allerta_Leva_Domino_x"
    };
    for (const auto& d : res.daily_replay)
    {
        t.rows.push_back({
            d.session_date, d.close_et, d.integrated_diagnostic_at_open, d.consensus_active,
            fmt_csv_double(d.consensus_collective_pp), d.consensus_collective_peak, d.consensus_collective_extreme,
            std::to_string(d.consensus_assets_valid), std::to_string(d.consensus_individual_extremes),
            std::to_string(d.consensus_extreme_buy), std::to_string(d.consensus_extreme_sell),
            std::to_string(d.etf_events_above_1_5), std::to_string(d.etf_events_above_2),
            fmt_csv_double(d.portfolio_weighted_opening_gap_pct), std::to_string(d.opening_gap_valid),
            std::to_string(d.gap_concordant), std::to_string(d.gap_evaluable),
            fmt_csv_double(d.prior_corr_breadth_pct), fmt_csv_double(d.daily_rv_critical_pct),
            fmt_csv_opt_bool(d.daily_rv_above_20), fmt_bool_py(d.any_intraday_family),
            fmt_bool_py(d.integrated_alarm_any), std::to_string(d.max_risk_families),
            d.first_integrated_alarm_et, std::to_string(d.intraday_incomplete_checkpoints),
            d.operational_day, fmt_bool_py(d.signal_day), fmt_bool_py(d.episode_before_open),
            fmt_bool_py(d.episode_at_open), fmt_bool_py(d.episode_at_close),
            d.opening_episode_reason, d.previous_pm_relevant, d.pm_relevant,
            std::to_string(d.pm_max_families), fmt_csv_double(d.close_correlation_breadth_pct),
            fmt_csv_double(d.close_critical_pairs), fmt_csv_double(d.portfolio_open_to_close_pct),
            d.integrated_diagnostic_at_close, fmt_bool_py(d.carry_next_session),
            d.scenario, d.pre_allerta_attiva, d.pre_allerta_grado, d.pre_allerta_canali,
            d.pre_allerta_livello, std::to_string(d.pre_allerta_asset_1a_istanza),
            std::to_string(d.pre_allerta_asset_totali_corr), std::to_string(d.pre_allerta_etf_1a_istanza),
            std::to_string(d.pre_allerta_etf_totali_corr),
            fmt_csv_double(d.pre_allerta_massa_1a_avg_etf_pct),
            fmt_csv_double(d.pre_allerta_massa_tot_avg_etf_pct),
            fmt_csv_double(d.pre_allerta_leva_asset_x), fmt_csv_double(d.pre_allerta_leva_etf_x),
            fmt_csv_double(d.pre_allerta_leva_massa_x),
            fmt_csv_double(d.pre_allerta_leva_corr_vs_mediana_x),
            fmt_csv_double(d.pre_allerta_leva_domino_x)
        });
    }
    return t;
}

StrTable build_checkpoint_replay_table(const SimulationResult& res)
{
    StrTable t;
    t.headers = {
        "Session_Date", "Clock_ET", "Portfolio_Open_To_Checkpoint_Pct",
        "Portfolio_Price_Weight_Coverage_Pct", "Integrated_Diagnostic_Before",
        "Integrated_Diagnostic_After", "Consensus_Active", "Consensus_Collective_PP",
        "Correlation_Source", "Correlation_Source_Date", "Prior_Correlation_Risk",
        "Pairs_Valid", "Pairs_Above_075", "Pairs_Critical", "Correlation_Breadth_Pct",
        "Pair_Coverage_Pct", "Episode_Active", "Episode_Reason", "Previous_PM_Relevant",
        "Gap_Valid", "Gap_Concordant", "Gap_Evaluable", "Trend_Valid", "SELL", "BUY",
        "SELL_Persistent", "BUY_Persistent", "Trend_Risk", "Trend_Recovery", "RV_Valid",
        "RV_Critical", "RV_Critical_Pct", "RV_Risk", "DD_Valid", "DD_Critical",
        "DD_Critical_Pct", "DD_Risk", "Correlation_Risk", "Correlation_Provisional",
        "Risk_Families", "Families_Not_Evaluable", "Applicable_Families",
        "Directional_Risk", "Integrated_Alarm", "Clean_Streak", "SELL_Limit", "BUY_Limit",
        "Volume_Valid", "Volume_Above_P95", "DD_Current_Valid", "DD_Current_Above_Floor",
        "DD_Current_Max_Pct", "RV_Max_Pct", "Volume_Max"
    };
    for (const auto& q : res.checkpoint_replay)
    {
        t.rows.push_back({
            q.session_date, q.clock_et, fmt_csv_double(q.portfolio_open_to_checkpoint_pct),
            fmt_csv_double(q.portfolio_price_weight_coverage_pct),
            q.integrated_diagnostic_before, q.integrated_diagnostic_after,
            q.consensus_active, fmt_csv_double(q.consensus_collective_pp),
            q.correlation_source, q.correlation_source_date, q.prior_correlation_risk,
            fmt_csv_opt_int(q.pairs_valid), fmt_csv_opt_int(q.pairs_above_075),
            fmt_csv_opt_int(q.pairs_critical), fmt_csv_double(q.correlation_breadth_pct),
            fmt_csv_double(q.pair_coverage_pct), fmt_bool_py(q.episode_active),
            q.episode_reason, q.previous_pm_relevant,
            fmt_csv_opt_int(q.gap_valid), fmt_csv_opt_int(q.gap_concordant),
            fmt_csv_opt_int(q.gap_evaluable), fmt_csv_opt_int(q.trend_valid),
            fmt_csv_opt_int(q.sell), fmt_csv_opt_int(q.buy),
            fmt_csv_opt_int(q.sell_persistent), fmt_csv_opt_int(q.buy_persistent),
            q.trend_risk, q.trend_recovery, fmt_csv_opt_int(q.rv_valid),
            fmt_csv_opt_int(q.rv_critical), fmt_csv_double(q.rv_critical_pct), q.rv_risk,
            fmt_csv_opt_int(q.dd_valid), fmt_csv_opt_int(q.dd_critical),
            fmt_csv_double(q.dd_critical_pct), q.dd_risk, q.correlation_risk,
            fmt_csv_opt_bool(q.correlation_provisional), fmt_csv_opt_int(q.risk_families),
            fmt_csv_opt_int(q.families_not_evaluable), fmt_csv_opt_int(q.applicable_families),
            fmt_csv_opt_bool(q.directional_risk), fmt_csv_opt_bool(q.integrated_alarm),
            fmt_csv_opt_int(q.clean_streak), fmt_csv_opt_int(q.sell_limit),
            fmt_csv_opt_int(q.buy_limit), fmt_csv_opt_int(q.volume_valid),
            fmt_csv_opt_int(q.volume_above_p95), fmt_csv_opt_int(q.dd_current_valid),
            fmt_csv_opt_int(q.dd_current_above_floor), fmt_csv_double(q.dd_current_max_pct),
            fmt_csv_double(q.rv_max_pct), fmt_csv_double(q.volume_max)
        });
    }
    return t;
}

StrTable build_asset_replay_table(const SimulationResult& res)
{
    StrTable t;
    t.headers = {
        "Session_Date", "Clock_ET", "Asset_Ticker", "Consensus_PP", "Initial_Weight_Pct",
        "SMA_Spread_Pct", "Preliminary_Trend", "Trend_Signal", "Volume_Ratio",
        "Volume_P95_Previous", "Volume_Anomaly", "Return_Between_Checkpoints_Pct",
        "Individual_SELL", "Individual_BUY", "Trend_Shock", "Trend_Volume_Condition",
        "RV_Pct", "RV_P95", "RV_Critical", "RV_Above_Floor", "Drawdown_Pct",
        "DD_Loss_Pct", "DD_P95", "DD_Critical", "DD_Above_Floor", "Recovery_PP",
        "Correlated_Peers_Above_075", "Critical_Correlated_Peers",
        "Consensus_Trend_Concordance"
    };
    for (const auto& a : res.asset_replay)
    {
        t.rows.push_back({
            a.session_date, a.clock_et, a.asset_ticker, fmt_csv_double(a.consensus_pp),
            fmt_csv_double(a.initial_weight_pct), fmt_csv_double(a.sma_spread_pct),
            a.preliminary_trend, a.trend_signal, fmt_csv_double(a.volume_ratio),
            fmt_csv_double(a.volume_p95_previous), fmt_csv_opt_bool(a.volume_anomaly),
            fmt_csv_double(a.return_between_checkpoints_pct),
            fmt_csv_opt_bool(a.individual_sell), fmt_csv_opt_bool(a.individual_buy),
            fmt_csv_opt_bool(a.trend_shock), fmt_csv_opt_bool(a.trend_volume_condition),
            fmt_csv_double(a.rv_pct), fmt_csv_double(a.rv_p95),
            fmt_csv_opt_bool(a.rv_critical), fmt_csv_opt_bool(a.rv_above_floor),
            fmt_csv_double(a.drawdown_pct), fmt_csv_double(a.dd_loss_pct),
            fmt_csv_double(a.dd_p95), fmt_csv_opt_bool(a.dd_critical),
            fmt_csv_opt_bool(a.dd_above_floor), fmt_csv_double(a.recovery_pp),
            std::to_string(a.correlated_peers_above_075),
            std::to_string(a.critical_correlated_peers),
            fmt_csv_opt_bool(a.consensus_trend_concordance)
        });
    }
    return t;
}

StrTable build_opening_gap_table(const SimulationResult& res)
{
    StrTable t;
    t.headers = {
        "Session_Date", "Asset_Ticker", "Consensus_PP", "Consensus_Extreme_Threshold_PP",
        "Consensus_Extreme", "Consensus_ETFs_With_Changes",
        "Consensus_ETFs_With_Usable_Interval", "Opening_Gap_Pct", "Gap_Available_UTC",
        "Consensus_Direction", "Gap_Direction", "Gap_Concordant",
        "Gap_Concordant_On_Extreme", "Initial_Weight_Pct", "Tracked_Consensus_Asset",
        "Anchor_Date", "Anchor_Consensus_PP", "Gap_Concordant_With_Anchor"
    };
    for (const auto& o : res.opening_consensus_gap)
    {
        t.rows.push_back({
            o.session_date, o.asset_ticker, fmt_csv_double(o.consensus_pp),
            fmt_csv_double(o.consensus_extreme_threshold_pp),
            fmt_csv_opt_bool(o.consensus_extreme),
            std::to_string(o.consensus_etfs_with_changes),
            std::to_string(o.consensus_etfs_with_usable_interval),
            fmt_csv_double(o.opening_gap_pct), o.gap_available_utc,
            o.consensus_direction, o.gap_direction, fmt_csv_opt_bool(o.gap_concordant),
            fmt_csv_opt_bool(o.gap_concordant_on_extreme),
            fmt_csv_double(o.initial_weight_pct), fmt_bool_py(o.tracked_consensus_asset),
            o.anchor_date, fmt_csv_double(o.anchor_consensus_pp),
            fmt_csv_opt_bool(o.gap_concordant_with_anchor)
        });
    }
    return t;
}

StrTable build_etf_events_table(const SimulationResult& res)
{
    StrTable t;
    t.headers = res.etf_event_raw_headers;
    t.headers.push_back("Residual_Reallocation_PP");
    t.headers.push_back("Extreme_Individual");
    t.headers.push_back("High_Directional_Reliability");
    t.headers.push_back("Max_Directional_Reliability");
    for (const auto& ev : res.consensus_etf_events)
    {
        std::vector<std::string> r = ev.raw_cells;
        r.resize(res.etf_event_raw_headers.size());
        r.push_back(fmt_csv_double(ev.residual_reallocation_pp));
        r.push_back(fmt_bool_py(ev.extreme_individual));
        r.push_back(fmt_bool_py(ev.high_directional_reliability));
        r.push_back(fmt_bool_py(ev.max_directional_reliability));
        t.rows.push_back(std::move(r));
    }
    return t;
}

std::vector<std::string> pair_replay_headers()
{
    return {
        "Session_Date", "Timestamp_UTC", "Asset_Ticker", "Peer_Asset_Ticker",
        "Correlation_Pairs", "Expected_Correlation_Pairs", "Asset_Correlation",
        "Asset_Window_Return_Pct", "Peer_Window_Return_Pct", "Correlation_Above_075",
        "Pair_Critical", "Source_Session_Date", "Clock_ET", "Correlation_Source"
    };
}

void fill_pair_replay_row(const PairCorrelationReplayRow& p, std::vector<std::string>& out)
{
    out.clear();
    out.push_back(p.session_date);
    out.push_back(p.timestamp_utc);
    out.push_back(p.asset_ticker);
    out.push_back(p.peer_asset_ticker);
    out.push_back(std::to_string(p.correlation_pairs));
    out.push_back(std::to_string(p.expected_correlation_pairs));
    out.push_back(fmt_csv_double(p.asset_correlation));
    out.push_back(fmt_csv_double(p.asset_window_return_pct));
    out.push_back(fmt_csv_double(p.peer_window_return_pct));
    out.push_back(fmt_csv_opt_bool(p.correlation_above_075));
    out.push_back(fmt_csv_opt_bool(p.pair_critical));
    out.push_back(p.source_session_date);
    out.push_back(p.clock_et);
    out.push_back(p.correlation_source);
}

StrTable build_pa_audit_table(const SimulationResult& res)
{
    StrTable t;
    t.headers = {
        "Alert_Date", "Holdings_Date", "Asset_Ticker", "Consensus_Published_Change_PP",
        "Consensus_ETFs_With_Changes", "Consensus_ETFs_With_Usable_Interval", "Number_of_ETFs",
        "PA_Total_Events", "PA_Evaluable_Events", "PA_NonEvaluable_Events",
        "PA_Residual_Sum_PP", "PA_Abs_Residual_Sum_PP", "PA_Positive_Residual_Sum_PP",
        "PA_Negative_Abs_Residual_Sum_PP", "PA_Aggregate_Valid_Events",
        "PA_Aggregate_Residual_Sum_PP", "PA_Event_Count_Match", "PA_Aggregate_Match",
        "Consensus_Normal_Original_PP", "Consensus_Price_Adjusted_Net_PP",
        "PA_Input_Status", "PA_Valid_Event_Coverage_Pct", "PA_Positive_Share_PP",
        "PA_Negative_Share_PP", "Old_Tukey_Threshold_PP", "PA_Tukey_Threshold_PP",
        "Old_Rules_Individual_Extreme"
    };
    for (const auto& r : res.price_adjusted_consensus_audit)
    {
        t.rows.push_back({
            r.alert_date, r.holdings_date, r.asset_ticker,
            fmt_csv_double(r.consensus_published_change_pp),
            std::to_string(r.consensus_etfs_with_changes),
            std::to_string(r.consensus_etfs_with_usable_interval),
            std::to_string(r.number_of_etfs),
            std::to_string(r.pa_total_events), std::to_string(r.pa_evaluable_events),
            std::to_string(r.pa_non_evaluable_events),
            fmt_csv_double(r.pa_residual_sum_pp), fmt_csv_double(r.pa_abs_residual_sum_pp),
            fmt_csv_double(r.pa_positive_residual_sum_pp),
            fmt_csv_double(r.pa_negative_abs_residual_sum_pp),
            std::to_string(r.pa_aggregate_valid_events),
            fmt_csv_double(r.pa_aggregate_residual_sum_pp),
            fmt_bool_py(r.pa_event_count_match), fmt_bool_py(r.pa_aggregate_match),
            fmt_csv_double(r.consensus_normal_original_pp),
            fmt_csv_double(r.consensus_price_adjusted_net_pp),
            r.pa_input_status, fmt_csv_double(r.pa_valid_event_coverage_pct),
            fmt_csv_double(r.pa_positive_share_pp), fmt_csv_double(r.pa_negative_share_pp),
            fmt_csv_double(r.old_tukey_threshold_pp), fmt_csv_double(r.pa_tukey_threshold_pp),
            fmt_csv_opt_bool(r.old_rules_individual_extreme)
        });
    }
    return t;
}

StrTable build_anchors_table(const SimulationResult& res)
{
    StrTable t;
    t.headers = {
        "Session_Date", "Clock_ET", "Correlation_Source", "Source_Session_Date",
        "Consensus_Asset", "Anchor_Date", "Anchor_Consensus_PP", "Anchor_Threshold_PP",
        "Anchor_Extreme", "Valid_Peers", "Peers_Above_075", "Top_Peer", "Top_Pearson"
    };
    for (const auto& a : res.consensus_correlation_anchors)
    {
        t.rows.push_back({
            a.session_date, a.clock_et, a.correlation_source, a.source_session_date,
            a.consensus_asset, a.anchor_date, fmt_csv_double(a.anchor_consensus_pp),
            fmt_csv_double(a.anchor_threshold_pp), fmt_csv_opt_bool(a.anchor_extreme),
            std::to_string(a.valid_peers), std::to_string(a.peers_above_075),
            a.top_peer, fmt_csv_double(a.top_pearson)
        });
    }
    return t;
}

StrTable build_peers_table(const SimulationResult& res)
{
    StrTable t;
    t.headers = {
        "Session_Date", "Clock_ET", "Correlation_Source", "Source_Session_Date",
        "Consensus_Asset", "Anchor_Date", "Anchor_Consensus_PP", "Anchor_Threshold_PP",
        "Anchor_Extreme", "Rank", "Peer_Asset_Ticker", "Pearson",
        "Consensus_Asset_Return_Pct", "Peer_Return_Pct", "Pair_Critical"
    };
    for (const auto& p : res.consensus_correlated_peers)
    {
        t.rows.push_back({
            p.session_date, p.clock_et, p.correlation_source, p.source_session_date,
            p.consensus_asset, p.anchor_date, fmt_csv_double(p.anchor_consensus_pp),
            fmt_csv_double(p.anchor_threshold_pp), fmt_csv_opt_bool(p.anchor_extreme),
            std::to_string(p.rank), p.peer_asset_ticker, fmt_csv_double(p.pearson),
            fmt_csv_double(p.consensus_asset_return_pct),
            fmt_csv_double(p.peer_return_pct), fmt_bool_py(p.pair_critical)
        });
    }
    return t;
}

StrTable build_scenario_table(const SimulationResult& res)
{
    StrTable t;
    t.headers = {"Consensus_Active", "Integrated_Alarm_Any", "Sessions"};
    for (const auto& s : res.scenario_summary)
    {
        t.rows.push_back({s.consensus_active, fmt_bool_py(s.integrated_alarm_any), std::to_string(s.sessions)});
    }
    return t;
}

StrTable build_thresholds_table(const SimulationResult& res)
{
    StrTable t;
    t.headers = {"Parameter", "Value"};
    for (const auto& x : res.thresholds)
    {
        t.rows.push_back({x.parameter, fmt_csv_double(x.value)});
    }
    return t;
}

StrTable build_sensitivity_table(const SimulationResult& res)
{
    StrTable t;
    t.headers = {"Required_Families", "Checkpoints_With_Directional_Convergence", "Sessions_With_Directional_Convergence"};
    for (const auto& s : res.sensitivity_families)
    {
        t.rows.push_back({
            std::to_string(s.required_families),
            std::to_string(s.checkpoints_with_directional_convergence),
            std::to_string(s.sessions_with_directional_convergence)
        });
    }
    return t;
}

StrTable build_frozen_thresholds_table(const SimulationResult& res)
{
    StrTable t;
    t.headers = {"Asset_Ticker", "Extreme_Threshold_PP"};
    for (const auto& x : res.frozen_asset_consensus_thresholds)
    {
        t.rows.push_back({x.asset_ticker, fmt_csv_double(x.extreme_threshold_pp)});
    }
    return t;
}

std::vector<std::string> corr_evo_headers()
{
    return {
        "Session_Date", "Timestamp_UTC", "Asset_Ticker", "Peer_Asset_Ticker",
        "Correlation_Pairs", "Expected_Correlation_Pairs", "Asset_Correlation",
        "Asset_Window_Return_Pct", "Peer_Window_Return_Pct", "Correlation_Above_075",
        "Pair_Critical", "Source_Session_Date", "Clock_ET", "Correlation_Source",
        "Previous_Clock_ET", "Previous_Pearson", "Delta_Pearson", "Pearson_Increase",
        "Crosses_Above_075", "Falls_Below_Or_Equal_075", "Correlation_Change",
        "Pearson_Threshold"
    };
}

void fill_corr_evo_row(const CorrEvolutionRow& e, std::vector<std::string>& out)
{
    const auto& p = e.base;
    out.clear();
    out.push_back(p.session_date);
    out.push_back(p.timestamp_utc);
    out.push_back(p.asset_ticker);
    out.push_back(p.peer_asset_ticker);
    out.push_back(std::to_string(p.correlation_pairs));
    out.push_back(std::to_string(p.expected_correlation_pairs));
    out.push_back(fmt_csv_double(p.asset_correlation));
    out.push_back(fmt_csv_double(p.asset_window_return_pct));
    out.push_back(fmt_csv_double(p.peer_window_return_pct));
    out.push_back(fmt_csv_opt_bool(p.correlation_above_075));
    out.push_back(fmt_csv_opt_bool(p.pair_critical));
    out.push_back(p.source_session_date);
    out.push_back(p.clock_et);
    out.push_back(p.correlation_source);
    out.push_back(e.previous_clock_et);
    out.push_back(fmt_csv_double(e.previous_pearson));
    out.push_back(fmt_csv_double(e.delta_pearson));
    out.push_back(fmt_csv_opt_bool(e.pearson_increase));
    out.push_back(fmt_csv_opt_bool(e.crosses_above_075));
    out.push_back(fmt_csv_opt_bool(e.falls_below_or_equal_075));
    out.push_back(e.correlation_change);
    out.push_back(fmt_csv_double(e.pearson_threshold));
}

StrTable build_focus_gap_table(const SimulationResult& res)
{
    StrTable t;
    t.headers = {
        "Session_Date", "Asset_Ticker", "Tracking_Role", "First_Tracked_Clock_ET",
        "Direct_Consensus_Asset", "Peer_Above_075_Current", "Current_Consensus_Links",
        "Observed_Consensus_Links", "Consensus_PP", "Consensus_Extreme_Threshold_PP",
        "Consensus_Extreme", "Consensus_ETFs_With_Changes",
        "Consensus_ETFs_With_Usable_Interval", "Opening_Gap_Pct", "Gap_Available_UTC",
        "Consensus_Direction", "Gap_Direction", "Gap_Concordant",
        "Gap_Concordant_On_Extreme", "Initial_Weight_Pct", "Tracked_Consensus_Asset",
        "Anchor_Date", "Anchor_Consensus_PP", "Gap_Concordant_With_Anchor", "Clock_ET"
    };
    for (const auto& f : res.focus_opening_gap)
    {
        const auto& o = f.opening;
        t.rows.push_back({
            f.session_date, f.asset_ticker, f.tracking_role, f.first_tracked_clock_et,
            fmt_bool_py(f.direct_consensus_asset), fmt_bool_py(f.peer_above_075_current),
            f.current_consensus_links, f.observed_consensus_links,
            fmt_csv_double(o.consensus_pp), fmt_csv_double(o.consensus_extreme_threshold_pp),
            fmt_csv_opt_bool(o.consensus_extreme),
            std::to_string(o.consensus_etfs_with_changes),
            std::to_string(o.consensus_etfs_with_usable_interval),
            fmt_csv_double(o.opening_gap_pct), o.gap_available_utc,
            o.consensus_direction, o.gap_direction, fmt_csv_opt_bool(o.gap_concordant),
            fmt_csv_opt_bool(o.gap_concordant_on_extreme), fmt_csv_double(o.initial_weight_pct),
            fmt_bool_py(o.tracked_consensus_asset), o.anchor_date,
            fmt_csv_double(o.anchor_consensus_pp), fmt_csv_opt_bool(o.gap_concordant_with_anchor),
            f.clock_et
        });
    }
    return t;
}

StrTable build_focus_intraday_table(const SimulationResult& res)
{
    StrTable t;
    t.headers = {
        "Session_Date", "Clock_ET", "Asset_Ticker", "Tracking_Role",
        "First_Tracked_Clock_ET", "Direct_Consensus_Asset", "Peer_Above_075_Current",
        "Current_Consensus_Links", "Observed_Consensus_Links", "Consensus_PP",
        "Initial_Weight_Pct", "SMA_Spread_Pct", "Preliminary_Trend", "Trend_Signal",
        "Volume_Ratio", "Volume_P95_Previous", "Volume_Anomaly",
        "Return_Between_Checkpoints_Pct", "Individual_SELL", "Individual_BUY",
        "Trend_Shock", "Trend_Volume_Condition", "RV_Pct", "RV_P95", "RV_Critical",
        "RV_Above_Floor", "Drawdown_Pct", "DD_Loss_Pct", "DD_P95", "DD_Critical",
        "DD_Above_Floor", "Recovery_PP", "Correlated_Peers_Above_075",
        "Critical_Correlated_Peers", "Consensus_Trend_Concordance",
        "Trend_SELL_Spread_Threshold_Pct", "Trend_BUY_Spread_Threshold_Pct",
        "Trend_Spread_P95_Pct", "Trend_Spread_Tukey_Pct", "Trend_Return_Threshold_Pct",
        "DD_Diagnostic_Only"
    };
    for (const auto& f : res.focus_asset_intraday)
    {
        const auto& a = f.asset;
        t.rows.push_back({
            f.session_date, f.clock_et, f.asset_ticker, f.tracking_role,
            f.first_tracked_clock_et, fmt_bool_py(f.direct_consensus_asset),
            fmt_bool_py(f.peer_above_075_current), f.current_consensus_links,
            f.observed_consensus_links, fmt_csv_double(a.consensus_pp),
            fmt_csv_double(a.initial_weight_pct), fmt_csv_double(a.sma_spread_pct),
            a.preliminary_trend, a.trend_signal, fmt_csv_double(a.volume_ratio),
            fmt_csv_double(a.volume_p95_previous), fmt_csv_opt_bool(a.volume_anomaly),
            fmt_csv_double(a.return_between_checkpoints_pct),
            fmt_csv_opt_bool(a.individual_sell), fmt_csv_opt_bool(a.individual_buy),
            fmt_csv_opt_bool(a.trend_shock), fmt_csv_opt_bool(a.trend_volume_condition),
            fmt_csv_double(a.rv_pct), fmt_csv_double(a.rv_p95),
            fmt_csv_opt_bool(a.rv_critical), fmt_csv_opt_bool(a.rv_above_floor),
            fmt_csv_double(a.drawdown_pct), fmt_csv_double(a.dd_loss_pct),
            fmt_csv_double(a.dd_p95), fmt_csv_opt_bool(a.dd_critical),
            fmt_csv_opt_bool(a.dd_above_floor), fmt_csv_double(a.recovery_pp),
            std::to_string(a.correlated_peers_above_075),
            std::to_string(a.critical_correlated_peers),
            fmt_csv_opt_bool(a.consensus_trend_concordance),
            fmt_csv_double(f.trend_sell_spread_threshold_pct),
            fmt_csv_double(f.trend_buy_spread_threshold_pct),
            fmt_csv_double(f.trend_spread_p95_pct),
            fmt_csv_double(f.trend_spread_tukey_pct),
            fmt_csv_double(f.trend_return_threshold_pct),
            fmt_bool_py(f.dd_diagnostic_only)
        });
    }
    return t;
}

StrTable build_alert_asset_map_table(const SimulationResult& res)
{
    StrTable t;
    t.headers = {
        "Session_Date", "Asset_Ticker", "Role", "Origine_Segnale",
        "Checkpoint_ET", "Asset_Diretto_Collegato", "Pearson_Massimo", "Soglia_Pearson"
    };
    for (const auto& a : res.alert_asset_map)
    {
        t.rows.push_back({
            a.session_date, a.asset_ticker, a.role, a.origine_segnale,
            a.checkpoint_et, a.asset_diretto_collegato,
            fmt_csv_double(a.pearson_massimo), fmt_csv_double(a.soglia_pearson)
        });
    }
    return t;
}

// ============================================================
// HTML & Text report rendering helpers
// ============================================================

std::string render_html_table(const StrTable& t)
{
    std::ostringstream oss;
    oss << "<div class=\"wrap\"><table border=\"0\" class=\"dataframe\"><thead><tr style=\"text-align: right;\">";
    for (const auto& h : t.headers)
    {
        oss << "<th>" << html_escape(h) << "</th>";
    }
    oss << "</tr></thead><tbody>";
    for (const auto& r : t.rows)
    {
        oss << "<tr>";
        for (std::size_t j = 0; j < t.headers.size(); ++j)
        {
            const std::string& val = (j < r.size() && !r[j].empty()) ? r[j] : "N/D";
            oss << "<td>" << html_escape(val) << "</td>";
        }
        oss << "</tr>";
    }
    oss << "</tbody></table></div>";
    return oss.str();
}

std::string render_text_table(const StrTable& t)
{
    std::vector<std::size_t> widths(t.headers.size(), 0);
    for (std::size_t j = 0; j < t.headers.size(); ++j)
    {
        widths[j] = t.headers[j].size();
    }
    for (const auto& r : t.rows)
    {
        for (std::size_t j = 0; j < t.headers.size(); ++j)
        {
            const std::string v = (j < r.size() && !r[j].empty()) ? r[j] : "NaN";
            if (v.size() > widths[j]) widths[j] = v.size();
        }
    }
    std::ostringstream oss;
    for (std::size_t j = 0; j < t.headers.size(); ++j)
    {
        if (j > 0) oss << "  ";
        oss << std::left << std::setw(static_cast<int>(widths[j])) << t.headers[j];
    }
    oss << '\n';
    for (const auto& r : t.rows)
    {
        for (std::size_t j = 0; j < t.headers.size(); ++j)
        {
            if (j > 0) oss << "  ";
            const std::string v = (j < r.size() && !r[j].empty()) ? r[j] : "NaN";
            oss << std::left << std::setw(static_cast<int>(widths[j])) << v;
        }
        oss << '\n';
    }
    return oss.str();
}

StrTable checkpoint_view_table(const std::vector<const CheckpointReplayRow*>& intra)
{
    StrTable t;
    t.headers = {
        "ET", "SELL / threshold", "BUY / threshold", "Persist. S/B", "Vol. >P95",
        "RV >P95; %", "DD; %", "Corr. >.75; %", "Negative / negative pairs",
        "Fam. / appl.", "ND", "T/R/D/C", "Integrato", "Alert"
    };
    auto short_code = [](const std::string& v) -> std::string {
        if (v == "SI") return "S";
        if (v == "NO") return "N";
        if (v == "SOLO_DIAGNOSTICA") return "*";
        return "?";
    };
    for (const auto* r : intra)
    {
        std::string dd_str;
        if (r->clock_et == "14:30")
        {
            dd_str = count_pair_str(r->dd_current_above_floor, r->dd_current_valid) +
                     " >0.99*; max " + fmt_num(r->dd_current_max_pct) + "%";
        }
        else
        {
            dd_str = count_pair_str(r->dd_critical, r->dd_valid) + "; " +
                     fmt_num(r->dd_critical_pct) + "%";
        }
        const std::string trdc = short_code(r->trend_risk) + "/" +
                                 short_code(r->rv_risk) + "/" +
                                 short_code(r->dd_risk) + "/" +
                                 short_code(r->correlation_risk);
        t.rows.push_back({
            r->clock_et,
            std::to_string(r->sell.value_or(0)) + "/" + std::to_string(r->sell_limit.value_or(0)),
            std::to_string(r->buy.value_or(0)) + "/" + std::to_string(r->buy_limit.value_or(0)),
            std::to_string(r->sell_persistent.value_or(0)) + "/" + std::to_string(r->buy_persistent.value_or(0)),
            count_pair_str(r->volume_above_p95, r->volume_valid),
            count_pair_str(r->rv_critical, r->rv_valid) + "; " + fmt_num(r->rv_critical_pct) + "%",
            dd_str,
            count_pair_str(r->pairs_above_075, r->pairs_valid) + "; " + fmt_num(r->correlation_breadth_pct) + "%",
            fmt_num(r->pairs_critical.has_value() ? static_cast<double>(*r->pairs_critical) : nan_val(), 0),
            std::to_string(r->risk_families.value_or(0)) + "/" + std::to_string(r->applicable_families.value_or(0)),
            std::to_string(r->families_not_evaluable.value_or(0)),
            trdc,
            fmt_bool_yes_no(r->integrated_alarm),
            r->episode_active ? "YES" : "NO"
        });
    }
    return t;
}

void build_reports(const SimulationResult& res,
                   const std::string& legend,
                   std::string& out_html,
                   std::string& out_text)
{
    std::ostringstream html;
    std::ostringstream text;

    const double peak_val = get_threshold(res, "Collective_Consensus_Peak_PP");
    const double ext_val = get_threshold(res, "Collective_Consensus_Extreme_PP");
    const double cons_thr = std::min(peak_val, ext_val);

    text << "BOX 13 \xe2\x80\x94 REPLAY RETROSPETTIVO\n"
         << "Dataset_ID: " << res.dataset_id << "\n"
         << legend << "\n\nDAILY SUMMARY AND DETAILS\n";

    html << "<!doctype html><html lang=\"it\"><head><meta charset=\"utf-8\">"
         << "<meta name=\"viewport\" content=\"width=device-width,initial-scale=1\">"
         << "<title>BOX 13 \xe2\x80\x94 Replay operativo</title>"
         << "<style>body{font:14px system-ui,Arial,sans-serif;margin:24px;color:#182230;background:#fff}"
         << "h1{font-size:25px}h2{font-size:18px}h3{font-size:15px}p{line-height:1.55}"
         << "details{border:1px solid #d6dbe0;border-radius:6px;padding:8px 12px;margin:6px 0}"
         << "summary{cursor:pointer;font-weight:600}"
         << "table{border-collapse:collapse;font-size:12px;width:auto;max-width:100%;margin:8px 0}"
         << "th,td{padding:4px 6px;border-bottom:1px solid #dfe4ea;text-align:left;white-space:nowrap}"
         << "td:last-child{white-space:normal;max-width:640px;overflow-wrap:anywhere}"
         << "th{background:#f0f3f6;position:sticky;top:0}tr:nth-child(even){background:#fafbfc}"
         << ".wrap{overflow-x:auto}.muted{color:#59636e}.active{color:#9e2525}"
         << ".quiet{color:#59636e;padding:5px 12px}.intro{max-width:1100px}</style></head>"
         << "<body><h1>BOX 13 \xe2\x80\x94 Active ETF Consensus &amp; Intraday Risk Engine</h1>"
         << "<p>42 sedute | Dataset: " << html_escape(res.dataset_id)
         << " | Replay retrospettivo: soglie price-adjusted ricalibrate su intensit\xc3\xa0 non compensativa.</p>"
         << "<details open><summary>Legenda: valori, soglie e significato</summary><div class=\"intro\">";

    {
        std::istringstream ls(legend);
        std::string line;
        bool first = true;
        while (std::getline(ls, line))
        {
            if (first) { first = false; continue; }
            html << "<p>" << html_escape(line) << "</p>";
        }
    }
    html << "</div></details>";

    StrTable overview;
    overview.headers = {"Date", "Consensus", "Outcome", "Max fam.", "PM prec.", "PM oggi", "Closing alert", "Prosecuz. PM"};
    for (const auto& d : res.daily_replay)
    {
        overview.rows.push_back({
            format_date_dmy(d.session_date), d.consensus_active, d.operational_day,
            std::to_string(d.max_risk_families), d.previous_pm_relevant, d.pm_relevant,
            fmt_bool_py(d.episode_at_close), fmt_bool_py(d.carry_next_session)
        });
    }

    StrTable pre_view;
    pre_view.headers = {
        "Date", "Escalation level", "Pre-Alert", "Channels", "First-instance assets",
        "Total assets + correlated", "Total ETFs", "Total mass (%)",
        "Correlation leverage (x)", "Domino leverage (x)", "Official outcome"
    };
    for (const auto& d : res.daily_replay)
    {
        if (d.pre_allerta_attiva == "SI" || d.pre_allerta_livello != "NORMAL")
        {
            pre_view.rows.push_back({
                format_date_dmy(d.session_date), d.pre_allerta_livello, d.pre_allerta_grado,
                d.pre_allerta_canali, std::to_string(d.pre_allerta_asset_1a_istanza),
                std::to_string(d.pre_allerta_asset_totali_corr),
                std::to_string(d.pre_allerta_etf_totali_corr),
                fmt_num(d.pre_allerta_massa_tot_avg_etf_pct, 6),
                fmt_num(d.pre_allerta_leva_corr_vs_mediana_x, 6),
                fmt_num(d.pre_allerta_leva_domino_x, 6),
                d.operational_day
            });
        }
    }

    html << "<h2>Riepilogo delle 42 sedute</h2>" << render_html_table(overview)
         << "<h2>Strumento causale di Pre-Alert (Situazione Preparatoria)</h2>"
         << (pre_view.rows.empty() ? "<p>No session in pre-alert or caution.</p>" : render_html_table(pre_view))
         << "<h2>Day by day \xe2\x80\x94 expand sessions with signals</h2>";

    text << "\nCAUSAL PRE-ALERT INSTRUMENT (PREPARATORY SITUATION)\n"
         << (pre_view.rows.empty() ? "No sessions flagged.\n" : render_text_table(pre_view));

    for (const auto& day : res.daily_replay)
    {
        const std::string& dt = day.session_date;
        const std::string label = format_date_dmy(dt) + " \xe2\x80\x94 " + day.operational_day +
                                  " | Consensus " + day.consensus_active;
        text << "\n" << label << "\n";

        if (!day.signal_day)
        {
            const std::string info =
                (day.episode_before_open || day.operational_day != "NO SIGNAL")
                    ? day.opening_episode_reason
                    : "";
            html << "<div class=\"quiet\">" << html_escape(label)
                 << (!info.empty() ? (" \xe2\x80\x94 " + html_escape(info)) : "") << "</div>";
            if (!info.empty()) text << info << "\n";
        }

        const CheckpointReplayRow* prior = nullptr;
        std::vector<const CheckpointReplayRow*> intra;
        for (const auto& q : res.checkpoint_replay)
        {
            if (q.session_date != dt) continue;
            if (q.clock_et == "09:30") prior = &q;
            else if (q.clock_et == "11:30" || q.clock_et == "13:00" ||
                     q.clock_et == "14:30" || q.clock_et == "16:00")
            {
                intra.push_back(&q);
            }
        }

        std::vector<const OpeningConsensusGapRow*> current_ov;
        for (const auto& o : res.opening_consensus_gap)
        {
            if (o.session_date == dt && o.tracked_consensus_asset)
            {
                current_ov.push_back(&o);
            }
        }

        const bool gap_oper = day.episode_at_open;
        const std::string morning =
            "09:30 Consensus " + day.consensus_active +
            ", intensit\xc3\xa0 " + fmt_num(day.consensus_collective_pp, 6) + " p.p. / " +
            fmt_num(cons_thr, 6) + "; estremi " + std::to_string(day.consensus_individual_extremes) +
            " (BUY " + std::to_string(day.consensus_extreme_buy) +
            ", SELL " + std::to_string(day.consensus_extreme_sell) +
            "); corr. precedente " +
            (prior ? count_pair_str(prior->pairs_above_075, prior->pairs_valid) : "N/D") + ", " +
            fmt_num(prior ? prior->correlation_breadth_pct : nan_val()) + "% / 10.83%; " +
            day.opening_episode_reason;

        std::string gapline;
        if (gap_oper)
        {
            int ga_yes = 0, ga_eval = 0;
            for (const auto* o : current_ov)
            {
                if (o->gap_concordant_with_anchor.has_value())
                {
                    ++ga_eval;
                    if (*o->gap_concordant_with_anchor) ++ga_yes;
                }
            }
            gapline = "09:35 Gap portafoglio " + fmt_num(day.portfolio_weighted_opening_gap_pct) +
                      "% (diagnostico, non soglia); concordanti oggi " +
                      std::to_string(day.gap_concordant) + "/" + std::to_string(day.gap_evaluable) +
                      "; asset seguiti " + std::to_string(ga_yes) + "/" + std::to_string(ga_eval);
        }
        else
        {
            gapline = "09:35 Gap portafoglio " + fmt_num(day.portfolio_weighted_opening_gap_pct) +
                      "% (diagnostico, non operativo: nessuna allerta all\xe2\x80\x99" "apertura); concordanti oggi " +
                      std::to_string(day.gap_concordant) + "/" + std::to_string(day.gap_evaluable) + ".";
        }

        const std::string close_line =
            "Close " + day.close_et + ": allerta " + (day.episode_at_close ? "YES" : "NO") +
            "; pomeriggio rilevante " + day.pm_relevant +
            "; prosecuzione supportata/indeterminata " + (day.carry_next_session ? "YES" : "NO") +
            "; nuovo Consensus alla prossima apertura. RV giornaliera sopra P95: " +
            fmt_num(day.daily_rv_critical_pct) + "% / 20%.";

        const std::string preline =
            "Pre-Alert: " + day.pre_allerta_grado + " (" + day.pre_allerta_canali +
            ") | Livello: " + day.pre_allerta_livello +
            " | Asset 1\xc2\xaa ist./tot.: " + std::to_string(day.pre_allerta_asset_1a_istanza) +
            "/" + std::to_string(day.pre_allerta_asset_totali_corr) +
            " | ETF tot.: " + std::to_string(day.pre_allerta_etf_totali_corr) +
            " | Massa tot.: " + fmt_num(day.pre_allerta_massa_tot_avg_etf_pct) +
            "% | Leva corr./domino: " + fmt_num(day.pre_allerta_leva_corr_vs_mediana_x) +
            "x / " + fmt_num(day.pre_allerta_leva_domino_x) + "x";

        const StrTable view = checkpoint_view_table(intra);
        text << morning << "\n" << gapline << "\n" << preline << "\n" << render_text_table(view) << close_line << "\n";

        html << "<details><summary class=\"active\">" << html_escape(label)
             << " | Max fam. " << day.max_risk_families << " | PM " << html_escape(day.pm_relevant)
             << "</summary><p>" << html_escape(morning) << "</p><p>" << html_escape(gapline)
             << "</p><p>" << html_escape(preline) << "</p>";

        if (!current_ov.empty())
        {
            std::sort(current_ov.begin(), current_ov.end(),
                      [](const OpeningConsensusGapRow* a, const OpeningConsensusGapRow* b) {
                          return std::fabs(a->anchor_consensus_pp) > std::fabs(b->anchor_consensus_pp);
                      });
            StrTable opening_tbl;
            opening_tbl.headers = {"Asset", "Consensus oggi p.p.", "Tukey p.p.", "Estremo oggi",
                                   "Signal date", "Origin Consensus (p.p.)", "ETFs with changes"};
            if (gap_oper)
            {
                opening_tbl.headers.push_back("Gap %");
                opening_tbl.headers.push_back("Gap aligned with origin");
            }
            for (const auto* o : current_ov)
            {
                std::vector<std::string> row = {
                    o->asset_ticker, fmt_num(o->consensus_pp, 6),
                    fmt_num(o->consensus_extreme_threshold_pp, 6),
                    fmt_bool_yes_no(o->consensus_extreme),
                    format_date_dmy(o->anchor_date), fmt_num(o->anchor_consensus_pp, 6),
                    std::to_string(o->consensus_etfs_with_changes)
                };
                if (gap_oper)
                {
                    row.push_back(fmt_num(o->opening_gap_pct, 6));
                    row.push_back(fmt_bool_yes_no(o->gap_concordant_with_anchor));
                }
                opening_tbl.rows.push_back(std::move(row));
            }
            html << "<h3>Assets involved in Consensus (including those tracked from previous sessions)</h3>"
                 << render_html_table(opening_tbl);
            text << render_text_table(opening_tbl);
        }
        else
        {
            html << "<p>Directly involved assets and their correlated peers are summarized in the section dedicated to alert days.</p>";
        }

        StrTable fg_tbl;
        fg_tbl.headers = {"Asset", "Role", "Linked to", "Consensus today (p.p.)", "Gap %", "Concordant with direct signal"};
        for (const auto& f : res.focus_opening_gap)
        {
            if (f.session_date != dt) continue;
            fg_tbl.rows.push_back({
                f.asset_ticker, f.tracking_role, f.current_consensus_links,
                fmt_num(f.opening.consensus_pp, 6), fmt_num(f.opening.opening_gap_pct, 6),
                fmt_bool_yes_no(f.opening.gap_concordant_with_anchor)
            });
        }
        if (!fg_tbl.rows.empty())
        {
            html << "<h3>Opening Gap \xe2\x80\x94 direct and correlated assets at the open</h3>" << render_html_table(fg_tbl);
            text << "09:35 \xe2\x80\x94 OPENING GAP FOR TRACKED ASSETS\n" << render_text_table(fg_tbl);
        }

        html << "<h3>Portfolio track: 50 assets \xe2\x80\x94 intraday counters / thresholds</h3>"
             << render_html_table(view)
             << "<p class=\"muted\">* DD at 14:30: diagnostic data, not a vote. RV/DD/correlation: percentages to compare with 20%, 20%, and 10.83%, respectively. Volume: individual threshold. NE = families not evaluable.</p>";

        std::vector<std::string> day_clocks = {"09:30"};
        for (const auto* q : intra) day_clocks.push_back(q->clock_et);

        for (const std::string& clock : day_clocks)
        {
            std::vector<const ConsensusAnchorRow*> az;
            for (const auto& a : res.consensus_correlation_anchors)
            {
                if (a.session_date == dt && a.clock_et == clock) az.push_back(&a);
            }
            std::set<std::string> tracked_set;
            for (const auto* a : az) tracked_set.insert(a->consensus_asset);

            html << "<details><summary>" << clock << " \xe2\x80\x94 Asset correlati al Consensus (Pearson &gt; 0,75)</summary>";
            if (az.empty())
            {
                html << "<p>No Consensus assets to track. All pairs are available in the pair_correlation_replay CSV.</p>";
            }
            else
            {
                StrTable ptbl;
                ptbl.headers = {"Asset", "Origin Consensus (p.p.)", "Peer validi / 49", "Peer >0,75", "Peer ordinati"};
                for (const auto* z : az)
                {
                    std::vector<const ConsensusPeerRow*> top;
                    for (const auto& p : res.consensus_correlated_peers)
                    {
                        if (p.session_date == dt && p.clock_et == clock && p.consensus_asset == z->consensus_asset)
                        {
                            top.push_back(&p);
                        }
                    }
                    std::sort(top.begin(), top.end(), [](const ConsensusPeerRow* a, const ConsensusPeerRow* b) {
                        return a->rank < b->rank;
                    });
                    std::string names;
                    for (std::size_t k = 0; k < top.size(); ++k)
                    {
                        if (k > 0) names += ", ";
                        names += top[k]->peer_asset_ticker + " (" + fmt_num(top[k]->pearson, 4) + ")";
                        if (top[k]->pair_critical) names += " \xe2\x88\x92/\xe2\x88\x92";
                    }
                    if (names.empty())
                    {
                        names = (z->valid_peers == 0) ? "N/D" : "None above 0.75";
                    }
                    ptbl.rows.push_back({
                        z->consensus_asset, fmt_num(z->anchor_consensus_pp, 6),
                        std::to_string(z->valid_peers) + "/49",
                        std::to_string(z->peers_above_075), names
                    });
                }
                html << render_html_table(ptbl);
                text << clock << " \xe2\x80\x94 CORRELATED ASSETS\n" << render_text_table(ptbl);
            }
            html << "</details>";

            if (clock == "09:30") continue;

            std::vector<const CorrEvolutionRow*> ev_above, ev_exit, ev_rise;
            for (const auto& e : res.correlation_evolution_report)
            {
                if (e.base.session_date != dt || e.base.clock_et != clock) continue;
                if (is_finite(e.base.asset_correlation) && e.base.asset_correlation > PAIR_LIMIT)
                    ev_above.push_back(&e);
                if (e.falls_below_or_equal_075.value_or(false))
                    ev_exit.push_back(&e);
                if (e.pearson_increase.value_or(false) &&
                    is_finite(e.base.asset_correlation) && e.base.asset_correlation <= PAIR_LIMIT)
                    ev_rise.push_back(&e);
            }
            std::sort(ev_above.begin(), ev_above.end(), [](const CorrEvolutionRow* a, const CorrEvolutionRow* b) {
                if (a->base.asset_correlation != b->base.asset_correlation)
                    return a->base.asset_correlation > b->base.asset_correlation;
                return std::tie(a->base.asset_ticker, a->base.peer_asset_ticker) <
                       std::tie(b->base.asset_ticker, b->base.peer_asset_ticker);
            });
            std::sort(ev_exit.begin(), ev_exit.end(), [](const CorrEvolutionRow* a, const CorrEvolutionRow* b) {
                return a->delta_pearson < b->delta_pearson;
            });
            std::sort(ev_rise.begin(), ev_rise.end(), [](const CorrEvolutionRow* a, const CorrEvolutionRow* b) {
                return a->delta_pearson > b->delta_pearson;
            });

            auto make_evo_tbl = [](const std::vector<const CorrEvolutionRow*>& list) {
                StrTable t;
                t.headers = {"Asset A", "Asset B", "ET prec.", "Pearson prec.", "Pearson", "Delta", "Evoluzione", "Ribassista"};
                for (const auto* e : list)
                {
                    t.rows.push_back({
                        e->base.asset_ticker, e->base.peer_asset_ticker, e->previous_clock_et,
                        fmt_num(e->previous_pearson, 6), fmt_num(e->base.asset_correlation, 6),
                        fmt_num(e->delta_pearson, 6), e->correlation_change,
                        fmt_bool_yes_no(e->base.pair_critical)
                    });
                }
                return t;
            };

            std::vector<std::pair<std::string, StrTable>> pviews;
            pviews.emplace_back("All portfolio pairs above 0.75", make_evo_tbl(ev_above));
            pviews.emplace_back("Pairs that fell to 0.75 or below", make_evo_tbl(ev_exit));
            pviews.emplace_back("Pairs increasing but still at or below 0.75", make_evo_tbl(ev_rise));
            for (const auto& pv : pviews)
            {
                html << "<details><summary>" << clock << " \xe2\x80\x94 " << html_escape(pv.first)
                     << " (" << pv.second.rows.size() << ")</summary>" << render_html_table(pv.second) << "</details>";
                text << clock << " \xe2\x80\x94 " << pv.first << "\n" << render_text_table(pv.second);
            }

            StrTable ft_tbl, fm_tbl;
            ft_tbl.headers = {"Asset", "Role", "Correlated with", "Spread %", "Trend", "Persistence", "Individual SELL", "Individual BUY", "Return %"};
            fm_tbl.headers = {"Asset", "VR", "VR P95", "VR anomaly", "RV %", "RV P95", "RV critical", "DD loss %", "DD P95", "DD critical", "Recovery p.p."};
            for (const auto& f : res.focus_asset_intraday)
            {
                if (f.session_date != dt || f.clock_et != clock) continue;
                ft_tbl.rows.push_back({
                    f.asset_ticker, f.tracking_role, f.current_consensus_links,
                    fmt_num(f.asset.sma_spread_pct, 6), f.asset.preliminary_trend, f.asset.trend_signal,
                    fmt_bool_yes_no(f.asset.individual_sell), fmt_bool_yes_no(f.asset.individual_buy),
                    fmt_num(f.asset.return_between_checkpoints_pct, 6)
                });
                fm_tbl.rows.push_back({
                    f.asset_ticker, fmt_num(f.asset.volume_ratio, 6), fmt_num(f.asset.volume_p95_previous, 6),
                    fmt_bool_yes_no(f.asset.volume_anomaly), fmt_num(f.asset.rv_pct, 6),
                    fmt_num(f.asset.rv_p95, 6), fmt_bool_yes_no(f.asset.rv_critical),
                    fmt_num(f.asset.dd_loss_pct, 6), fmt_num(f.asset.dd_p95, 6),
                    fmt_bool_yes_no(f.asset.dd_critical), fmt_num(f.asset.recovery_pp, 6)
                });
            }
            if (!ft_tbl.rows.empty())
            {
                const std::string t1 =
                    "Trend Following \xe2\x80\x94 spread \xc2\xb1" "0,50%; P95 " + fmt_num(spread_p95(clock), 6) +
                    "%; Tukey " + fmt_num(spread_extreme(clock), 6) + "%; rendimento \xc2\xb1" "2%";
                const std::string t2 =
                    std::string("Volume Ratio, Realized Volatility, Drawdown e Recovery \xe2\x80\x94 soglie individuali") +
                    (clock == "14:30" ? " (DD diagnostic)" : "");
                html << "<h3>" << clock << " \xe2\x80\x94 Binario individuale: " << html_escape(t1) << "</h3>" << render_html_table(ft_tbl);
                html << "<h3>" << clock << " \xe2\x80\x94 Binario individuale: " << html_escape(t2) << "</h3>" << render_html_table(fm_tbl);
                text << clock << " \xe2\x80\x94 INDIVIDUAL TRACK: " << t1 << "\n" << render_text_table(ft_tbl);
                text << clock << " \xe2\x80\x94 INDIVIDUAL TRACK: " << t2 << "\n" << render_text_table(fm_tbl);
            }

            StrTable ax_tbl;
            ax_tbl.headers = {"Asset", "Spread %", "Trend", "Persistence", "VR", "VR P95", "VR anomaly",
                              "RV %", "RV P95", "RV critical", "DD loss %", "DD P95", "DD critical",
                              "Recovery p.p.", "Peer >.75"};
            for (const auto& ax : res.asset_replay)
            {
                if (ax.session_date != dt || ax.clock_et != clock) continue;
                const bool relevant =
                    (tracked_set.count(ax.asset_ticker) > 0) ||
                    ax.individual_sell.value_or(false) || ax.individual_buy.value_or(false) ||
                    ax.rv_critical.value_or(false) || ax.dd_critical.value_or(false) ||
                    ax.volume_anomaly.value_or(false);
                if (!relevant) continue;
                ax_tbl.rows.push_back({
                    ax.asset_ticker, fmt_num(ax.sma_spread_pct, 6), ax.preliminary_trend, ax.trend_signal,
                    fmt_num(ax.volume_ratio, 6), fmt_num(ax.volume_p95_previous, 6),
                    fmt_bool_yes_no(ax.volume_anomaly), fmt_num(ax.rv_pct, 6), fmt_num(ax.rv_p95, 6),
                    fmt_bool_yes_no(ax.rv_critical), fmt_num(ax.dd_loss_pct, 6), fmt_num(ax.dd_p95, 6),
                    fmt_bool_yes_no(ax.dd_critical), fmt_num(ax.recovery_pp, 6),
                    std::to_string(ax.correlated_peers_above_075)
                });
            }
            html << "<details><summary>" << clock << " \xe2\x80\x94 Valori e soglie individuali ("
                 << ax_tbl.rows.size() << " asset segnalati/seguiti)</summary>"
                 << render_html_table(ax_tbl) << "</details>";
            text << clock << " \xe2\x80\x94 VALORI INDIVIDUALI\n" << render_text_table(ax_tbl);
        }

        html << "<p><b>" << html_escape(close_line) << "</b></p></details>";
    }

    html << "<h2>Assets involved on alert days and correlated assets</h2>";
    text << "\nDIRECT AND CORRELATED ASSETS FOR EACH ALERT DAY\n";
    if (res.alert_asset_map.empty())
    {
        html << "<p>No assets can be attributed to alert days based on the available individual signals and correlations.</p>";
        text << "No assets can be attributed using the applied criteria.\n";
    }
    else
    {
        std::map<std::string, std::vector<const AlertAssetMapRow*>> map_by_day;
        for (const auto& r : res.alert_asset_map) map_by_day[r.session_date].push_back(&r);
        for (const auto& kv : map_by_day)
        {
            StrTable mt;
            mt.headers = {"Session_Date", "Asset_Ticker", "Role", "Origine_Segnale",
                          "Checkpoint_ET", "Asset_Diretto_Collegato", "Pearson_Massimo", "Soglia_Pearson"};
            for (const auto* r : kv.second)
            {
                mt.rows.push_back({
                    format_date_dmy(r->session_date), r->asset_ticker, r->role,
                    r->origine_segnale, r->checkpoint_et, r->asset_diretto_collegato,
                    fmt_num(r->pearson_massimo, 6), fmt_num(r->soglia_pearson, 6)
                });
            }
            html << "<h3>" << html_escape(format_date_dmy(kv.first)) << "</h3>" << render_html_table(mt);
            text << "\n" << format_date_dmy(kv.first) << "\n" << render_text_table(mt);
        }
    }

    const StrTable scen_t = build_scenario_table(res);
    const StrTable sens_t = build_sensitivity_table(res);
    html << "<h2>Scenari e confronto soglie</h2>" << render_html_table(scen_t)
         << render_html_table(sens_t)
         << "<p>Full CSV files: all assets, all pairs, all checkpoints, and all thresholds.</p></body></html>";
    text << "\nSCENARI\n" << render_text_table(scen_t)
         << "\nSENSITIVITY\n" << render_text_table(sens_t);

    out_html = html.str();
    out_text = text.str();
}

// ============================================================
// Low-memory streaming CSV & ZIP writer (CRC-32 + STORE method 0)
// ============================================================

std::uint32_t crc32_update(std::uint32_t crc, const char* data, std::size_t len)
{
    for (std::size_t i = 0; i < len; ++i)
    {
        crc ^= static_cast<unsigned char>(data[i]);
        for (int k = 0; k < 8; ++k)
        {
            crc = (crc & 1u) ? ((crc >> 1) ^ 0xEDB88320u) : (crc >> 1);
        }
    }
    return crc;
}

void write_le16(std::ostream& os, std::uint16_t v)
{
    const unsigned char buf[2] = {
        static_cast<unsigned char>(v & 0xFFu),
        static_cast<unsigned char>((v >> 8) & 0xFFu)
    };
    os.write(reinterpret_cast<const char*>(buf), 2);
}

void write_le32(std::ostream& os, std::uint32_t v)
{
    const unsigned char buf[4] = {
        static_cast<unsigned char>(v & 0xFFu),
        static_cast<unsigned char>((v >> 8) & 0xFFu),
        static_cast<unsigned char>((v >> 16) & 0xFFu),
        static_cast<unsigned char>((v >> 24) & 0xFFu)
    };
    os.write(reinterpret_cast<const char*>(buf), 4);
}

class StreamingZipWriter
{
public:
    ~StreamingZipWriter()
    {
        if (zs_active_)
        {
            deflateEnd(&zs_);
            zs_active_ = false;
        }
    }

    bool open(const std::string& path)
    {
        out_.open(path, std::ios::binary | std::ios::trunc);
        return out_.good();
    }

    void begin_entry(const std::string& name)
    {
        cur_name_ = name;
        cur_offset_ = static_cast<std::uint32_t>(out_.tellp());
        cur_crc_ = 0xFFFFFFFFu;
        cur_uncompressed_ = 0;
        cur_compressed_ = 0;

        zs_ = z_stream{};
        if (deflateInit2(&zs_, Z_DEFAULT_COMPRESSION, Z_DEFLATED, -MAX_WBITS, 8, Z_DEFAULT_STRATEGY) != Z_OK)
        {
            out_.setstate(std::ios::badbit);
            zs_active_ = false;
            return;
        }
        zs_active_ = true;
        if (out_buf_.size() < 65536) out_buf_.resize(65536);

        write_le32(out_, 0x04034B50u);
        write_le16(out_, 20);
        write_le16(out_, 0x0800);
        write_le16(out_, 8); // DEFLATE
        write_le16(out_, 0);
        write_le16(out_, 0);
        write_le32(out_, 0);
        write_le32(out_, 0);
        write_le32(out_, 0);
        write_le16(out_, static_cast<std::uint16_t>(name.size()));
        write_le16(out_, 0);
        out_.write(name.data(), static_cast<std::streamsize>(name.size()));
    }

    void write_chunk(const char* data, std::size_t len)
    {
        if (len == 0 || !zs_active_) return;
        cur_crc_ = crc32_update(cur_crc_, data, len);
        cur_uncompressed_ += static_cast<std::uint32_t>(len);

        zs_.next_in = reinterpret_cast<Bytef*>(const_cast<char*>(data));
        zs_.avail_in = static_cast<uInt>(len);
        while (zs_.avail_in > 0)
        {
            zs_.next_out = reinterpret_cast<Bytef*>(out_buf_.data());
            zs_.avail_out = static_cast<uInt>(out_buf_.size());
            const int rc = deflate(&zs_, Z_NO_FLUSH);
            if (rc == Z_STREAM_ERROR)
            {
                out_.setstate(std::ios::badbit);
                return;
            }
            const std::size_t have = out_buf_.size() - static_cast<std::size_t>(zs_.avail_out);
            if (have > 0)
            {
                out_.write(out_buf_.data(), static_cast<std::streamsize>(have));
                cur_compressed_ += static_cast<std::uint32_t>(have);
            }
        }
    }

    void write_string(const std::string& s)
    {
        write_chunk(s.data(), s.size());
    }

    void end_entry()
    {
        if (zs_active_)
        {
            zs_.next_in = nullptr;
            zs_.avail_in = 0;
            int rc = Z_OK;
            do
            {
                zs_.next_out = reinterpret_cast<Bytef*>(out_buf_.data());
                zs_.avail_out = static_cast<uInt>(out_buf_.size());
                rc = deflate(&zs_, Z_FINISH);
                if (rc == Z_STREAM_ERROR)
                {
                    out_.setstate(std::ios::badbit);
                    break;
                }
                const std::size_t have = out_buf_.size() - static_cast<std::size_t>(zs_.avail_out);
                if (have > 0)
                {
                    out_.write(out_buf_.data(), static_cast<std::streamsize>(have));
                    cur_compressed_ += static_cast<std::uint32_t>(have);
                }
            } while (rc == Z_OK || (rc == Z_BUF_ERROR && zs_.avail_out == 0));
            deflateEnd(&zs_);
            zs_active_ = false;
        }

        const std::uint32_t final_crc = cur_crc_ ^ 0xFFFFFFFFu;
        const std::streampos end_pos = out_.tellp();
        out_.seekp(static_cast<std::streamoff>(cur_offset_) + 14);
        write_le32(out_, final_crc);
        write_le32(out_, cur_compressed_);
        write_le32(out_, cur_uncompressed_);
        out_.seekp(end_pos);
        centrals_.push_back({cur_name_, final_crc, cur_compressed_, cur_uncompressed_, cur_offset_});
    }

    void write_string_entry(const std::string& name, const std::string& data)
    {
        begin_entry(name);
        write_string(data);
        end_entry();
    }

    bool write_file_entry(const std::string& name, const std::string& file_path)
    {
        std::ifstream in(file_path, std::ios::binary);
        if (!in.good()) return false;
        begin_entry(name);
        std::vector<char> buf(65536);
        while (in.good())
        {
            in.read(buf.data(), static_cast<std::streamsize>(buf.size()));
            const std::streamsize got = in.gcount();
            if (got > 0) write_chunk(buf.data(), static_cast<std::size_t>(got));
        }
        end_entry();
        return out_.good();
    }

    bool finish()
    {
        const std::uint32_t cd_offset = static_cast<std::uint32_t>(out_.tellp());
        for (const auto& ce : centrals_)
        {
            write_le32(out_, 0x02014B50u);
            write_le16(out_, 20);
            write_le16(out_, 20);
            write_le16(out_, 0x0800);
            write_le16(out_, 8); // DEFLATE
            write_le16(out_, 0);
            write_le16(out_, 0);
            write_le32(out_, ce.crc);
            write_le32(out_, ce.comp_size);
            write_le32(out_, ce.uncomp_size);
            write_le16(out_, static_cast<std::uint16_t>(ce.name.size()));
            write_le16(out_, 0);
            write_le16(out_, 0);
            write_le16(out_, 0);
            write_le16(out_, 0);
            write_le32(out_, 0);
            write_le32(out_, ce.offset);
            out_.write(ce.name.data(), static_cast<std::streamsize>(ce.name.size()));
        }
        const std::uint32_t cd_size = static_cast<std::uint32_t>(out_.tellp()) - cd_offset;

        write_le32(out_, 0x06054B50u);
        write_le16(out_, 0);
        write_le16(out_, 0);
        write_le16(out_, static_cast<std::uint16_t>(centrals_.size()));
        write_le16(out_, static_cast<std::uint16_t>(centrals_.size()));
        write_le32(out_, cd_size);
        write_le32(out_, cd_offset);
        write_le16(out_, 0);
        out_.flush();
        return out_.good();
    }

private:
    struct CentralEntry
    {
        std::string name;
        std::uint32_t crc;
        std::uint32_t comp_size;
        std::uint32_t uncomp_size;
        std::uint32_t offset;
    };
    std::ofstream out_;
    std::vector<CentralEntry> centrals_;
    std::string cur_name_;
    std::uint32_t cur_offset_ = 0;
    std::uint32_t cur_crc_ = 0;
    std::uint32_t cur_uncompressed_ = 0;
    std::uint32_t cur_compressed_ = 0;
    z_stream zs_{};
    bool zs_active_ = false;
    std::vector<char> out_buf_;
};

void format_csv_row(const std::vector<std::string>& row, std::size_t ncols, std::string& line_buf)
{
    line_buf.clear();
    for (std::size_t j = 0; j < ncols; ++j)
    {
        if (j > 0) line_buf.push_back(',');
        if (j < row.size() && !row[j].empty())
        {
            line_buf += csv_escape(row[j]);
        }
    }
    line_buf.push_back('\n');
}

template <typename RowType, typename FillFn>
void stream_vector_csv_to_zip(StreamingZipWriter& zw,
                              const std::string& entry_name,
                              const std::vector<std::string>& headers,
                              const std::vector<RowType>& vec,
                              FillFn fill_fn)
{
    zw.begin_entry(entry_name);
    std::string line_buf;
    line_buf.reserve(512);
    format_csv_row(headers, headers.size(), line_buf);
    zw.write_string(line_buf);

    std::vector<std::string> cells;
    cells.reserve(headers.size());
    for (const auto& item : vec)
    {
        fill_fn(item, cells);
        format_csv_row(cells, headers.size(), line_buf);
        zw.write_string(line_buf);
    }
    zw.end_entry();
}

bool stream_integrated_csv_file(const SimulationResult& res,
                                const std::string& csv_path,
                                std::size_t& out_row_count)
{
    struct Spec
    {
        std::string kind;
        std::string key;
        bool override_clock;
        std::string clock_val;
    };
    const std::vector<Spec> specs = {
        {"SESSION", "daily_replay", true, ""},
        {"CHECKPOINT", "checkpoint_replay", false, ""},
        {"ASSET_APERTURA", "opening_consensus_gap", true, "09:35"},
        {"ASSET_CONSENSUS", "consensus_correlation_anchors", false, ""},
        {"ASSET_CORRELATED", "consensus_correlated_peers", false, ""},
        {"ASSET_INTRADAY", "asset_replay", false, ""},
        {"ASSET_ALLERTA_DIRETTI_E_CORRELATI", "alert_asset_map", false, ""},
        {"FOCUS_GAP", "focus_opening_gap", false, ""},
        {"FOCUS_INTRADAY", "focus_asset_intraday", false, ""},
        {"EVOLUZIONE_CORRELAZIONE", "correlation_evolution_report", false, ""},
        {"EVENTO_ETF", "consensus_etf_events", true, "09:30"},
        {"THRESHOLD", "thresholds", true, ""},
        {"THRESHOLD_CONSENSUS_ASSET", "frozen_asset_consensus_thresholds", true, ""},
        {"SCENARIO", "scenario_summary", true, ""},
        {"SENSIBILITA", "sensitivity_families", true, ""}
    };

    std::vector<StrTable> small_tables(specs.size());
    small_tables[0] = build_daily_replay_table(res);
    small_tables[1] = build_checkpoint_replay_table(res);
    small_tables[2] = build_opening_gap_table(res);
    small_tables[3] = build_anchors_table(res);
    small_tables[4] = build_peers_table(res);
    small_tables[5] = build_asset_replay_table(res);
    small_tables[6] = build_alert_asset_map_table(res);
    small_tables[7] = build_focus_gap_table(res);
    small_tables[8] = build_focus_intraday_table(res);
    small_tables[9].headers = corr_evo_headers();
    small_tables[10] = build_etf_events_table(res);
    small_tables[11] = build_thresholds_table(res);
    small_tables[12] = build_frozen_thresholds_table(res);
    small_tables[13] = build_scenario_table(res);
    small_tables[14] = build_sensitivity_table(res);

    std::vector<std::string> all_cols = {
        "Record_Type", "Source_Table", "Session_Date", "Clock_ET", "Replay_Dataset_ID",
        "Asset_Ticker", "Consensus_Asset", "Peer_Asset_Ticker", "Origine_Segnale",
        "Anchor_Date", "Direzione_Consensus_Origine", "Anchor_Consensus_PP",
        "Anchor_Threshold_PP", "Pearson", "Rank", "Valid_Peers", "Peers_Above_075",
        "Esito_Peer"
    };
    std::map<std::string, std::size_t> col_idx_map;
    for (std::size_t i = 0; i < all_cols.size(); ++i) col_idx_map[all_cols[i]] = i;

    std::vector<std::vector<std::size_t>> spec_col_map(specs.size());
    for (std::size_t s = 0; s < specs.size(); ++s)
    {
        for (const auto& h : small_tables[s].headers)
        {
            auto it = col_idx_map.find(h);
            if (it == col_idx_map.end())
            {
                const std::size_t idx = all_cols.size();
                all_cols.push_back(h);
                it = col_idx_map.emplace(h, idx).first;
            }
            spec_col_map[s].push_back(it->second);
        }
    }

    auto find_src_col = [&](std::size_t s, const std::string& name) -> int {
        const auto& hdrs = small_tables[s].headers;
        for (std::size_t i = 0; i < hdrs.size(); ++i)
        {
            if (hdrs[i] == name) return static_cast<int>(i);
        }
        return -1;
    };

    struct IntegratedRef
    {
        std::string session_date;
        std::string clock_et;
        int spec_idx = 0;
        std::size_t row_idx = 0;
    };

    std::size_t total_rows = 0;
    for (std::size_t s = 0; s < specs.size(); ++s)
    {
        total_rows += (s == 9) ? res.correlation_evolution_report.size() : small_tables[s].rows.size();
    }
    std::vector<IntegratedRef> refs;
    refs.reserve(total_rows);

    for (std::size_t s = 0; s < specs.size(); ++s)
    {
        const int c_sd = find_src_col(s, "Session_Date");
        const int c_ad = find_src_col(s, "Alert_Date");
        const int c_clk = find_src_col(s, "Clock_ET");
        if (s == 9)
        {
            for (std::size_t r = 0; r < res.correlation_evolution_report.size(); ++r)
            {
                const auto& e = res.correlation_evolution_report[r];
                refs.push_back({e.base.session_date, e.base.clock_et, 9, r});
            }
        }
        else
        {
            const auto& rows = small_tables[s].rows;
            for (std::size_t r = 0; r < rows.size(); ++r)
            {
                std::string sd;
                if (specs[s].key == "consensus_etf_events")
                {
                    if (c_ad >= 0 && static_cast<std::size_t>(c_ad) < rows[r].size()) sd = rows[r][static_cast<std::size_t>(c_ad)];
                }
                else
                {
                    if (c_sd >= 0 && static_cast<std::size_t>(c_sd) < rows[r].size()) sd = rows[r][static_cast<std::size_t>(c_sd)];
                }
                std::string clk;
                if (specs[s].override_clock) clk = specs[s].clock_val;
                else if (c_clk >= 0 && static_cast<std::size_t>(c_clk) < rows[r].size()) clk = rows[r][static_cast<std::size_t>(c_clk)];
                refs.push_back({std::move(sd), std::move(clk), static_cast<int>(s), r});
            }
        }
    }

    std::stable_sort(refs.begin(), refs.end(),
                     [](const IntegratedRef& a, const IntegratedRef& b) {
                         const bool ae = a.session_date.empty();
                         const bool be = b.session_date.empty();
                         if (ae != be) return !ae;
                         if (a.session_date != b.session_date) return a.session_date < b.session_date;
                         if (a.clock_et != b.clock_et) return a.clock_et < b.clock_et;
                         return a.spec_idx < b.spec_idx;
                     });

    std::ofstream out(csv_path, std::ios::binary | std::ios::trunc);
    if (!out.good()) return false;

    std::string line_buf;
    line_buf.reserve(1024);
    format_csv_row(all_cols, all_cols.size(), line_buf);
    out.write(line_buf.data(), static_cast<std::streamsize>(line_buf.size()));

    const std::size_t c_rec_type = col_idx_map["Record_Type"];
    const std::size_t c_src_tbl = col_idx_map["Source_Table"];
    const std::size_t c_sess = col_idx_map["Session_Date"];
    const std::size_t c_clock = col_idx_map["Clock_ET"];
    const std::size_t c_dsid = col_idx_map["Replay_Dataset_ID"];
    const std::size_t c_alert = col_idx_map["Alert_Date"];
    const std::size_t c_anchor_d = col_idx_map["Anchor_Date"];
    const std::size_t c_orig_sig = col_idx_map["Origine_Segnale"];
    const std::size_t c_dir_orig = col_idx_map["Direzione_Consensus_Origine"];
    const std::size_t c_anch_pp = col_idx_map["Anchor_Consensus_PP"];
    const std::size_t c_val_p = col_idx_map["Valid_Peers"];
    const std::size_t c_p_abv = col_idx_map["Peers_Above_075"];
    const std::size_t c_esito = col_idx_map["Esito_Peer"];

    std::vector<std::string> line_cells(all_cols.size());
    std::vector<std::string> evo_cells;
    evo_cells.reserve(24);

    for (const auto& ref : refs)
    {
        for (auto& cell : line_cells) cell.clear();
        const std::size_t s = static_cast<std::size_t>(ref.spec_idx);
        const std::vector<std::string>* src_row_ptr = nullptr;
        if (s == 9)
        {
            fill_corr_evo_row(res.correlation_evolution_report[ref.row_idx], evo_cells);
            src_row_ptr = &evo_cells;
        }
        else
        {
            src_row_ptr = &small_tables[s].rows[ref.row_idx];
        }

        const auto& src_row = *src_row_ptr;
        const auto& cmap = spec_col_map[s];
        for (std::size_t c = 0; c < cmap.size() && c < src_row.size(); ++c)
        {
            if (!src_row[c].empty())
            {
                line_cells[cmap[c]] = src_row[c];
            }
        }
        if (specs[s].key == "consensus_etf_events")
        {
            line_cells[c_sess] = line_cells[c_alert];
        }
        if (specs[s].override_clock)
        {
            line_cells[c_clock] = specs[s].clock_val;
        }
        if (specs[s].kind == "ASSET_CONSENSUS" || specs[s].kind == "ASSET_CORRELATED")
        {
            const std::string& ad = line_cells[c_anchor_d];
            const std::string& sd = line_cells[c_sess];
            line_cells[c_orig_sig] = (!ad.empty() && ad == sd) ? "OGGI" : "SEDUTA_PRECEDENTE";
            const double acp = parse_double_or_nan(line_cells[c_anch_pp]);
            line_cells[c_dir_orig] = direction_str(acp);
            if (specs[s].kind == "ASSET_CONSENSUS")
            {
                const int vp = parse_int_or_default(line_cells[c_val_p]);
                const int pa = parse_int_or_default(line_cells[c_p_abv]);
                line_cells[c_esito] = (vp == 0) ? "NOT_EVALUABLE"
                                                : ((pa == 0) ? "NONE_SOPRA_075" : "PRESENTI");
            }
        }
        line_cells[c_rec_type] = specs[s].kind;
        line_cells[c_src_tbl] = specs[s].key;
        line_cells[c_dsid] = res.dataset_id;

        format_csv_row(line_cells, all_cols.size(), line_buf);
        out.write(line_buf.data(), static_cast<std::streamsize>(line_buf.size()));
    }

    out.flush();
    out_row_count = refs.size();
    return out.good();
}

bool write_text_file(const std::string& path, const std::string& content)
{
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out.good()) return false;
    out.write(content.data(), static_cast<std::streamsize>(content.size()));
    out.flush();
    return out.good();
}

} // namespace

std::string build_legend(double peak_thr, double extreme_thr, double etf_extreme_thr)
{
    const std::string p_s = fmt_num(peak_thr, 6);
    const std::string e_s = fmt_num(extreme_thr, 6);
    const std::string i_s = fmt_num(etf_extreme_thr, 6);

    std::ostringstream oss;
    oss << "LEGEND \xe2\x80\x94 observed values / thresholds (ET times)\n"
        << "Price-adjusted Consensus (p.p.): for each asset/day, non-offsetting sum of |Residual_Reallocation_PP| from BOX 6 / 34 ETFs (flows with opposite signs across ETFs are added without cancelling each other; fixed denominator of 34 ETFs); no published event with a usable interval = 0; events that cannot be assessed = N/A. Activation applies only to market risk: daily absolute average > " << p_s << " (Mean Peak + 2 sigma) or > " << e_s << " (Tukey extreme outlier Q3 + 3 IQR) \xe2\x80\x94 Tukey thresholds for individual assets are diagnostic only and do not activate the alert. Single extreme ETF event (price-adjusted residual) > " << i_s << " p.p. BUY/SELL = sign of the prevailing net flow (not an order and does not offset flows with opposite signs). Individual ETF events \xe2\x89\xa5" "1.50/2.00 p.p. remain OLD reliability references.\n"
        << "Gap (%): opening price vs previous close; agreement = same sign as the Consensus (or the original Consensus of the tracked asset). No numerical activation threshold; assessed at opening only. N/A if data is missing.\n"
        << "Trend: SELL/BUY = number of assets with SMA9/SMA18 spread < \xe2\x88\x92" "0.50% / > +0.50%. SELL thresholds 17/5/3/3 and BUY thresholds 17/9/5/5 at 11:30/13:00/14:30/16:00. Persistent \xe2\x89\xa5" "2 in the same direction (two checkpoints within the same window). Only collective SELL contributes to the risk vote; BUY indicates recovery/positive pressure.\n"
        << "Individual Trend: persistence, absolute spread > hourly Tukey threshold (1.297818/0.806251/0.645099/0.643329%), or spread \xe2\x89\xa5 hourly P95 (0.981982/0.615103/0.524231/0.487760%) with abnormal volume, or absolute agreeing return across checkpoints \xe2\x89\xa5" "2%.\n"
        << "Volume Ratio: current volume / average of the previous 20 bars. >1 means above average, not necessarily abnormal. Abnormal if > previous P95 for the asset/time (minimum 20 historical observations); n/v = anomalies / assets with an available threshold. Volume reinforces the trend; it is not a fifth family.\n"
        << "RV: 90-minute Realized Volatility (%); n/v = assets above their individual/hourly P95 / assessable assets. Critical family if share >20%; 0.39% is only a minimum filter. RV max is the maximum observed value, not the collective threshold. Volatility is non-directional.\n"
        << "DD: loss from the progressive session high (% positive by magnitude). At 11:30, individual P95 of current drawdown; at 13:00/16:00, individual P95 of Maximum Loss for the AM/PM window. Critical family if >20% of assessable assets are above threshold (assumption). At 14:30, current DD and the count above 0.99% are diagnostic and do not contribute to the vote; 0.99% is not the individual P95. Recovery in p.p. = recovery from the lowest drawdown of the window.\n"
        << "Corr.: Pearson >0.75; n/v = pairs above 0.75 / valid pairs. Critical family if share >10.83%; provisional at progressive checkpoints. Bearish pair = Pearson >0.75 and two negative returns; this does not prove causality. In the morning, the latest completed session is used (informational only), then data from the opening through the checkpoint. List of Consensus assets and all peers >0.75, sorted by descending Pearson. N/A when the previous session is unavailable.\n"
        << "Families: number of critical collective conditions among Trend SELL, RV, DD, Correlation (0\xe2\x80\x93" "4; maximum 3 at 14:30). 0 = no detected critical condition, not necessarily normality if data is missing. 1 = one critical family; 2/3/4 = two/three/four families; integrated alert if \xe2\x89\xa5" "2 and at least Trend SELL or DD is critical. This is not a performance score. Minimum coverage of 80% for each applicable family. ND = family cannot be assessed. In the T/R/D/C column: S = critical, N = not critical, ? = cannot be assessed, * = diagnostic (does not contribute to the vote).\n"
        << "Operational Alert: starts with active Consensus or an independent intraday integrated alert; remains under observation until the end of the session. On the following day, it ends only if Consensus is NO and the previous afternoon had no critical families and was fully assessable. Relevant afternoon = at least one critical family at 14:30 or 16:00 (13:00 for an early close); insufficient data does not end the alert. The two-clean-checkpoint criterion remains diagnostic for the integrated level and does not close the operational episode. Carry = continuation supported by the afternoon or missing data, to be checked against the new Consensus.\n"
        << "No signal = Consensus NO, no active episode, no critical family, and sufficient data for the applicable families. Data that cannot be assessed is not equivalent to NO. No buy or sell order. Retrospective replay on the calibration sample.\n"
        << "Dual track: risk across all 50 assets is continuously monitored, alongside individual monitoring of Consensus assets and their peers. Peers identified at opening or during the session remain under observation until the close, even if the correlation subsequently disappears. Peer gaps are assessed only at opening; alert conditions are unchanged.\n"
        << "Pearson evolution: all 1,225 pairs at every checkpoint. Delta = current coefficient minus the coefficient at the previous checkpoint; at 11:30, comparison is with the previous session (different duration), then comparison progresses intraday. No delta if either coefficient is missing. Above threshold: strictly >0.75; increases below threshold are descriptive. All increases, including those below threshold, are included in the CSV and the full HTML report.\n"
        << "Causal Pre-Alert (Preparatory Situation): assessed without look-ahead (using the previous historical median of correlations from at least 5 sessions) through three channels: RETE_LEVA (Corr. \xe2\x89\xa5" "3.50% and Corr. Leverage \xe2\x89\xa5" "2.00x with Domino Leverage \xe2\x89\xa5" "1.65x or Total Mass \xe2\x89\xa5" "8.00% or Bearish Pairs \xe2\x89\xa5" "20), INTRADAY_RETE (1 active intraday family and at least one of Corr. \xe2\x89\xa5" "2.20% or Total Assets \xe2\x89\xa5" "14 or Mass Leverage \xe2\x89\xa5" "1.50x), and CONSENSUS_PREP (Consensus \xe2\x89\xa5" "0.0125 p.p., or \xe2\x89\xa5" "0.0060 p.p. with Corr. \xe2\x89\xa5" "3.50% or Exposed ETFs \xe2\x89\xa5" "24). It does not modify the triggers or the official alert rules.";
    return oss.str();
}

bool export_all_outputs(const SimulationResult& result, const std::string& output_dir)
{
    if (!ensure_directory(output_dir))
    {
        std::cerr << "Unable to create output directory: " << output_dir << '\n';
        return false;
    }

    const double peak_thr = get_threshold(result, "Collective_Consensus_Peak_PP");
    const double extreme_thr = get_threshold(result, "Collective_Consensus_Extreme_PP");
    const double etf_extreme_thr = get_threshold(result, "ETF_Individual_Extreme_PP");
    const std::string legend = build_legend(peak_thr, extreme_thr, etf_extreme_thr);

    const std::time_t now_t = std::time(nullptr);
    std::tm now_tm{};
#ifdef _WIN32
    localtime_s(&now_tm, &now_t);
#else
    localtime_r(&now_t, &now_tm);
#endif
    char ts_buf[32];
    std::strftime(ts_buf, sizeof(ts_buf), "%Y%m%d_%H%M%S", &now_tm);

    const std::string zip_path = join_path(output_dir, std::string("BOX_13_risultati_completi_") + ts_buf + ".zip");
    const std::string csv_path = join_path(output_dir, "BOX_13_report_integrato.csv");

    std::size_t integrated_rows = 0;
    if (!stream_integrated_csv_file(result, csv_path, integrated_rows))
    {
        std::cerr << "Failed to write integrated CSV: " << csv_path << '\n';
        return false;
    }

    StreamingZipWriter zw;
    if (!zw.open(zip_path))
    {
        std::cerr << "Failed to open ZIP archive: " << zip_path << '\n';
        return false;
    }

    if (!zw.write_file_entry("BOX_13_report_integrato.csv", csv_path))
    {
        std::cerr << "Failed to add integrated CSV to ZIP.\n";
        return false;
    }
    std::remove(csv_path.c_str());

    auto write_small = [&](const std::string& name, StrTable tbl) {
        zw.write_string_entry(name + ".csv", to_csv_string(tbl));
    };

    write_small("daily_replay", build_daily_replay_table(result));
    write_small("checkpoint_replay", build_checkpoint_replay_table(result));
    write_small("asset_replay", build_asset_replay_table(result));
    write_small("opening_consensus_gap", build_opening_gap_table(result));
    write_small("consensus_etf_events", build_etf_events_table(result));
    stream_vector_csv_to_zip(zw, "pair_correlation_replay.csv", pair_replay_headers(),
                             result.pair_correlation_replay, fill_pair_replay_row);
    write_small("price_adjusted_consensus_audit", build_pa_audit_table(result));
    write_small("consensus_correlation_anchors", build_anchors_table(result));
    write_small("consensus_correlated_peers", build_peers_table(result));
    write_small("scenario_summary", build_scenario_table(result));
    write_small("thresholds", build_thresholds_table(result));
    write_small("sensitivity_families", build_sensitivity_table(result));
    write_small("frozen_asset_consensus_thresholds", build_frozen_thresholds_table(result));
    stream_vector_csv_to_zip(zw, "correlation_evolution_all_pairs.csv", corr_evo_headers(),
                             result.correlation_evolution_all_pairs, fill_corr_evo_row);
    stream_vector_csv_to_zip(zw, "correlation_evolution_report.csv", corr_evo_headers(),
                             result.correlation_evolution_report, fill_corr_evo_row);
    write_small("focus_opening_gap", build_focus_gap_table(result));
    write_small("focus_asset_intraday", build_focus_intraday_table(result));
    write_small("alert_asset_map", build_alert_asset_map_table(result));

    {
        std::string html_report;
        std::string text_report;
        build_reports(result, legend, html_report, text_report);
        zw.write_string_entry("output_visuale.html", html_report);
        std::string().swap(html_report);
        zw.write_string_entry("output_testuale.txt", text_report);
        std::string().swap(text_report);
    }

    zw.write_string_entry("legenda.txt", legend);

    if (!zw.finish())
    {
        std::cerr << "Failed to finalize ZIP archive: " << zip_path << '\n';
        return false;
    }

    std::cout << "ZIP salvato: " << zip_path << '\n';
    std::cout << "Righe CSV integrato: " << integrated_rows << '\n';
    std::cout << "Sedute replay: " << result.daily_replay.size() << '\n';

    return true;
}

} // namespace b13
