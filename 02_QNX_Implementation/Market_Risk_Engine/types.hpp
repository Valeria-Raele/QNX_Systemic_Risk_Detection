#ifndef TYPES_HPP
#define TYPES_HPP

#include "constants.hpp"
#include "data_loader.hpp"

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace b13
{

struct SessionInfo
{
    std::string session_date;          // YYYY-MM-DD
    std::string previous_session_date; // YYYY-MM-DD
    std::int64_t open_utc = 0;
    std::int64_t close_utc = 0;
    std::string close_et;              // "16:00" or "13:00"
};

struct PortfolioRow
{
    int initial_rank = 0;
    std::string asset_ticker;
    double simulated_initial_weight_pct = 0.0;
};

struct MarketWindowManifest
{
    std::string dataset_id;
    std::string requested_start;
    std::string requested_end;
    int ohlcv_rows = 0;
    int opening_gap_rows = 0;
};

struct MarketBar5m
{
    std::string asset_ticker;
    std::string session_date;
    std::int64_t timestamp_utc = 0;
    std::string timestamp_utc_str;
    double open = nan_val();
    double close = nan_val();
    double log_return_5m = nan_val();
};

struct OpeningGapInput
{
    std::string asset_ticker;
    std::string session_date;
    std::int64_t available_from_utc = 0;
    std::string available_from_utc_str;
    double opening_gap_pct = nan_val();
};

struct ConsensusInputRow
{
    std::string alert_date;
    std::string holdings_date;
    std::string asset_ticker;
    double consensus_published_change_pp = nan_val();
    int consensus_etfs_with_changes = 0;
    int consensus_etfs_with_usable_interval = 0;
    int number_of_etfs = 0;
};

struct DailyConsensusStatInput
{
    std::string alert_date;
    std::string holdings_date;
};

struct AssetConsensusSummaryRow
{
    std::string asset_ticker;
    double extreme_threshold_pp = nan_val();
};

struct PaWeightEventRow
{
    std::string alert_date;
    std::string holdings_date;
    std::string asset_ticker;
    std::string etf_ticker;
    bool has_in_top50_col = false;
    bool in_top50 = true;
    bool price_adjustment_evaluable = false;
    double residual_reallocation_pp = nan_val();
};

struct PaAssetConsensusRow
{
    std::string alert_date;
    std::string asset_ticker;
    int etfs = 0;
    double sum_residual_pp = nan_val();
};

struct EtfWeightEventInputRow
{
    std::string alert_date;
    std::string holdings_date;
    std::string asset_ticker;
    std::string etf_ticker;
    double change_pp = nan_val();
    std::vector<std::string> raw_cells;
};

struct TrendRow
{
    std::string asset_ticker;
    std::string session_date;
    std::int64_t timestamp_utc = 0;
    std::string timestamp_et;
    std::string operational_window;
    double close = nan_val();
    double sma_difference_pct = nan_val();
    std::string preliminary_trend;
    std::string trend_signal;
    double volume_ratio = nan_val();

    // Derived fields
    std::string clock;
    double vr_p95_previous = nan_val();
    double prev_close = nan_val();
    double return_between_checkpoints_pct = nan_val();
    std::optional<bool> volume_anomaly;
};

struct RvRow
{
    std::string asset_ticker;
    std::string session_date;
    std::int64_t timestamp_utc = 0;
    double realized_volatility_90m_pct = nan_val();
    double rv_threshold_p95 = nan_val();
    std::optional<bool> rv_critical;
};

struct DdRow
{
    std::string asset_ticker;
    std::string session_date;
    std::int64_t timestamp_utc = 0;
    double drawdown_pct = nan_val();
    double drawdown_threshold_p95_1130 = nan_val();
    std::optional<bool> drawdown_critical_1130;
    double window_max_loss_pct = nan_val();
    double drawdown_threshold_p95 = nan_val();
    std::optional<bool> drawdown_critical;
    double window_recovery_pp = nan_val();
};

struct PairCorrRow
{
    std::string session_date;
    std::string asset_ticker;
    std::string peer_asset_ticker;
    int correlation_pairs = 0;
    int expected_correlation_pairs = 0;
    double asset_correlation = nan_val();
    double asset_window_return_pct = nan_val();
    double peer_window_return_pct = nan_val();
    std::optional<bool> correlation_above_075;
    std::optional<bool> pair_critical;
};

struct HoldingsRow
{
    std::string holdings_date;
    std::string etf_ticker;
    std::string asset_ticker;
    double weight_pct = 0.0;
};

struct ChangesRow
{
    std::string holdings_date;
    std::string etf_ticker;
    std::string asset_ticker;
    double previous_weight_pct = 0.0;
};

struct RawTables
{
    std::vector<PortfolioRow> portfolio;
    MarketWindowManifest manifest;
    std::vector<MarketBar5m> market_5m;
    std::vector<OpeningGapInput> opening_gap;
    std::vector<ConsensusInputRow> active_etf_consensus;
    std::vector<DailyConsensusStatInput> daily_collective_stats;
    std::vector<AssetConsensusSummaryRow> asset_consensus_summary;
    std::vector<PaWeightEventRow> pa_weight_events;
    std::vector<PaAssetConsensusRow> pa_asset_consensus;
    std::vector<std::string> etf_weight_events_headers;
    std::vector<EtfWeightEventInputRow> etf_weight_events;
    std::vector<TrendRow> trend_following;
    std::vector<RvRow> realized_volatility;
    std::vector<DdRow> drawdown;
    std::vector<PairCorrRow> pair_correlation;
    bool has_holdings_tables = false;
    std::vector<HoldingsRow> holdings;
    std::vector<ChangesRow> changes;
};

struct DistributionThresholds
{
    int n_observations = 0;
    double mean_absolute_pp = nan_val();
    double std_absolute_pp = nan_val();
    double peak_threshold_pp = nan_val();
    double three_sigma_pp = nan_val();
    double tukey_outer_pp = nan_val();
    double extreme_threshold_pp = nan_val();
    std::string extreme_method;
};

struct PriceAdjustedConsensusRow
{
    std::string alert_date;
    std::string holdings_date;
    std::string asset_ticker;
    double consensus_published_change_pp = nan_val();
    int consensus_etfs_with_changes = 0;
    int consensus_etfs_with_usable_interval = 0;
    int number_of_etfs = 0;

    int pa_total_events = 0;
    int pa_evaluable_events = 0;
    int pa_non_evaluable_events = 0;
    double pa_residual_sum_pp = nan_val();
    double pa_abs_residual_sum_pp = nan_val();
    double pa_positive_residual_sum_pp = nan_val();
    double pa_negative_abs_residual_sum_pp = nan_val();

    int pa_aggregate_valid_events = 0;
    double pa_aggregate_residual_sum_pp = 0.0;
    bool pa_event_count_match = false;
    bool pa_aggregate_match = false;

    double consensus_normal_original_pp = nan_val();
    double consensus_price_adjusted_net_pp = nan_val();
    std::string pa_input_status;
    double pa_valid_event_coverage_pct = nan_val();
    double pa_positive_share_pp = nan_val();
    double pa_negative_share_pp = nan_val();

    double old_tukey_threshold_pp = nan_val();
    double pa_tukey_threshold_pp = nan_val();
    std::optional<bool> old_rules_individual_extreme;
};

struct DailyConsensusOutRow
{
    std::string holdings_date;
    std::string alert_date;
    double mean_daily_change_pp = nan_val();
    double mean_absolute_daily_change_pp = nan_val();
    double mean_increment_pp = nan_val();
    double mean_reduction_pp = nan_val();
    int assets_with_usable_signal = 0;
    int assets_increased = 0;
    int assets_reduced = 0;
    int etfs_with_usable_interval = 0;
    int assets_total = 0;
    double assets_coverage_pct = nan_val();
};

struct DailyHoldingsMatrix
{
    std::vector<std::string> tickers;
    std::vector<std::string> etf_list;
    std::vector<std::vector<double>> weights; // [asset_idx][etf_idx]
};

struct AnchorMeta
{
    std::string anchor_date;
    double anchor_consensus_pp = nan_val();
    double anchor_threshold_pp = nan_val();
    std::optional<bool> anchor_extreme;
};

struct DailyReplayRow
{
    std::string session_date;
    std::string close_et;
    std::string integrated_diagnostic_at_open;
    std::string consensus_active;
    double consensus_collective_pp = nan_val();
    std::string consensus_collective_peak;
    std::string consensus_collective_extreme;
    int consensus_assets_valid = 0;
    int consensus_individual_extremes = 0;
    int consensus_extreme_buy = 0;
    int consensus_extreme_sell = 0;
    int etf_events_above_1_5 = 0;
    int etf_events_above_2 = 0;
    double portfolio_weighted_opening_gap_pct = nan_val();
    int opening_gap_valid = 0;
    int gap_concordant = 0;
    int gap_evaluable = 0;
    double prior_corr_breadth_pct = nan_val();
    double daily_rv_critical_pct = nan_val();
    std::optional<bool> daily_rv_above_20;
    bool any_intraday_family = false;
    bool integrated_alarm_any = false;
    int max_risk_families = 0;
    std::string first_integrated_alarm_et;
    int intraday_incomplete_checkpoints = 0;
    std::string operational_day;
    bool signal_day = false;
    bool episode_before_open = false;
    bool episode_at_open = false;
    bool episode_at_close = false;
    std::string opening_episode_reason;
    std::string previous_pm_relevant;
    std::string pm_relevant;
    int pm_max_families = 0;
    double close_correlation_breadth_pct = nan_val();
    double close_critical_pairs = nan_val();
    double portfolio_open_to_close_pct = nan_val();
    std::string integrated_diagnostic_at_close;
    bool carry_next_session = false;
    std::string scenario;
    std::string pre_allerta_attiva;
    std::string pre_allerta_grado;
    std::string pre_allerta_canali;
    std::string pre_allerta_livello;
    int pre_allerta_asset_1a_istanza = 0;
    int pre_allerta_asset_totali_corr = 0;
    int pre_allerta_etf_1a_istanza = 0;
    int pre_allerta_etf_totali_corr = 0;
    double pre_allerta_massa_1a_avg_etf_pct = nan_val();
    double pre_allerta_massa_tot_avg_etf_pct = nan_val();
    double pre_allerta_leva_asset_x = nan_val();
    double pre_allerta_leva_etf_x = nan_val();
    double pre_allerta_leva_massa_x = nan_val();
    double pre_allerta_leva_corr_vs_mediana_x = nan_val();
    double pre_allerta_leva_domino_x = nan_val();
};

struct CheckpointReplayRow
{
    std::string session_date;
    std::string clock_et;
    double portfolio_open_to_checkpoint_pct = nan_val();
    double portfolio_price_weight_coverage_pct = nan_val();
    std::string integrated_diagnostic_before;
    std::string integrated_diagnostic_after;
    std::string consensus_active;
    double consensus_collective_pp = nan_val();
    std::string correlation_source;
    std::string correlation_source_date;
    std::string prior_correlation_risk;
    std::optional<int> pairs_valid;
    std::optional<int> pairs_above_075;
    std::optional<int> pairs_critical;
    double correlation_breadth_pct = nan_val();
    double pair_coverage_pct = nan_val();
    bool episode_active = false;
    std::string episode_reason;
    std::string previous_pm_relevant;
    std::optional<int> gap_valid;
    std::optional<int> gap_concordant;
    std::optional<int> gap_evaluable;
    std::optional<int> trend_valid;
    std::optional<int> sell;
    std::optional<int> buy;
    std::optional<int> sell_persistent;
    std::optional<int> buy_persistent;
    std::string trend_risk;
    std::string trend_recovery;
    std::optional<int> rv_valid;
    std::optional<int> rv_critical;
    double rv_critical_pct = nan_val();
    std::string rv_risk;
    std::optional<int> dd_valid;
    std::optional<int> dd_critical;
    double dd_critical_pct = nan_val();
    std::string dd_risk;
    std::string correlation_risk;
    std::optional<bool> correlation_provisional;
    std::optional<int> risk_families;
    std::optional<int> families_not_evaluable;
    std::optional<int> applicable_families;
    std::optional<bool> directional_risk;
    std::optional<bool> integrated_alarm;
    std::optional<int> clean_streak;
    std::optional<int> sell_limit;
    std::optional<int> buy_limit;
    std::optional<int> volume_valid;
    std::optional<int> volume_above_p95;
    std::optional<int> dd_current_valid;
    std::optional<int> dd_current_above_floor;
    double dd_current_max_pct = nan_val();
    double rv_max_pct = nan_val();
    double volume_max = nan_val();
};

struct AssetReplayRow
{
    std::string session_date;
    std::string clock_et;
    std::string asset_ticker;
    double consensus_pp = nan_val();
    double initial_weight_pct = nan_val();
    double sma_spread_pct = nan_val();
    std::string preliminary_trend;
    std::string trend_signal;
    double volume_ratio = nan_val();
    double volume_p95_previous = nan_val();
    std::optional<bool> volume_anomaly;
    double return_between_checkpoints_pct = nan_val();
    std::optional<bool> individual_sell;
    std::optional<bool> individual_buy;
    std::optional<bool> trend_shock;
    std::optional<bool> trend_volume_condition;
    double rv_pct = nan_val();
    double rv_p95 = nan_val();
    std::optional<bool> rv_critical;
    std::optional<bool> rv_above_floor;
    double drawdown_pct = nan_val();
    double dd_loss_pct = nan_val();
    double dd_p95 = nan_val();
    std::optional<bool> dd_critical;
    std::optional<bool> dd_above_floor;
    double recovery_pp = nan_val();
    int correlated_peers_above_075 = 0;
    int critical_correlated_peers = 0;
    std::optional<bool> consensus_trend_concordance;
};

struct OpeningConsensusGapRow
{
    std::string session_date;
    std::string asset_ticker;
    double consensus_pp = nan_val();
    double consensus_extreme_threshold_pp = nan_val();
    std::optional<bool> consensus_extreme;
    int consensus_etfs_with_changes = 0;
    int consensus_etfs_with_usable_interval = 0;
    double opening_gap_pct = nan_val();
    std::string gap_available_utc;
    std::string consensus_direction;
    std::string gap_direction;
    std::optional<bool> gap_concordant;
    std::optional<bool> gap_concordant_on_extreme;
    double initial_weight_pct = nan_val();
    bool tracked_consensus_asset = false;
    std::string anchor_date;
    double anchor_consensus_pp = nan_val();
    std::optional<bool> gap_concordant_with_anchor;
};

struct ConsensusEtfEventOutRow
{
    std::vector<std::string> raw_cells;
    std::string alert_date;
    std::string holdings_date;
    std::string asset_ticker;
    std::string etf_ticker;
    double change_pp = nan_val();
    double residual_reallocation_pp = nan_val();
    bool extreme_individual = false;
    bool high_directional_reliability = false;
    bool max_directional_reliability = false;
};

struct PairCorrelationReplayRow
{
    std::string session_date;
    std::string timestamp_utc;
    std::string asset_ticker;
    std::string peer_asset_ticker;
    int correlation_pairs = 0;
    int expected_correlation_pairs = 0;
    double asset_correlation = nan_val();
    double asset_window_return_pct = nan_val();
    double peer_window_return_pct = nan_val();
    std::optional<bool> correlation_above_075;
    std::optional<bool> pair_critical;
    std::string source_session_date;
    std::string clock_et;
    std::string correlation_source;
};

struct ConsensusAnchorRow
{
    std::string session_date;
    std::string clock_et;
    std::string correlation_source;
    std::string source_session_date;
    std::string consensus_asset;
    std::string anchor_date;
    double anchor_consensus_pp = nan_val();
    double anchor_threshold_pp = nan_val();
    std::optional<bool> anchor_extreme;
    int valid_peers = 0;
    int peers_above_075 = 0;
    std::string top_peer;
    double top_pearson = nan_val();
};

struct ConsensusPeerRow
{
    std::string session_date;
    std::string clock_et;
    std::string correlation_source;
    std::string source_session_date;
    std::string consensus_asset;
    std::string anchor_date;
    double anchor_consensus_pp = nan_val();
    double anchor_threshold_pp = nan_val();
    std::optional<bool> anchor_extreme;
    int rank = 0;
    std::string peer_asset_ticker;
    double pearson = nan_val();
    double consensus_asset_return_pct = nan_val();
    double peer_return_pct = nan_val();
    bool pair_critical = false;
};

struct ScenarioSummaryRow
{
    std::string consensus_active;
    bool integrated_alarm_any = false;
    int sessions = 0;
};

struct ThresholdParamRow
{
    std::string parameter;
    double value = nan_val();
};

struct SensitivityFamilyRow
{
    int required_families = 0;
    int checkpoints_with_directional_convergence = 0;
    int sessions_with_directional_convergence = 0;
};

struct AssetThresholdRow
{
    std::string asset_ticker;
    double extreme_threshold_pp = nan_val();
};

struct CorrEvolutionRow
{
    PairCorrelationReplayRow base;
    std::string previous_clock_et;
    double previous_pearson = nan_val();
    double delta_pearson = nan_val();
    std::optional<bool> pearson_increase;
    std::optional<bool> crosses_above_075;
    std::optional<bool> falls_below_or_equal_075;
    std::string correlation_change;
    double pearson_threshold = PAIR_LIMIT;
};

struct FocusOpeningGapRow
{
    std::string session_date;
    std::string asset_ticker;
    std::string tracking_role;
    std::string first_tracked_clock_et;
    bool direct_consensus_asset = false;
    bool peer_above_075_current = false;
    std::string current_consensus_links;
    std::string observed_consensus_links;
    OpeningConsensusGapRow opening;
    std::string clock_et; // "09:35"
};

struct FocusAssetIntradayRow
{
    std::string session_date;
    std::string clock_et;
    std::string asset_ticker;
    std::string tracking_role;
    std::string first_tracked_clock_et;
    bool direct_consensus_asset = false;
    bool peer_above_075_current = false;
    std::string current_consensus_links;
    std::string observed_consensus_links;
    AssetReplayRow asset;
    double trend_sell_spread_threshold_pct = -0.5;
    double trend_buy_spread_threshold_pct = 0.5;
    double trend_spread_p95_pct = nan_val();
    double trend_spread_tukey_pct = nan_val();
    double trend_return_threshold_pct = TREND_RETURN_THRESHOLD_PCT;
    bool dd_diagnostic_only = false;
};

struct AlertAssetMapRow
{
    std::string session_date;
    std::string asset_ticker;
    std::string role;
    std::string origine_segnale;
    std::string checkpoint_et;
    std::string asset_diretto_collegato;
    double pearson_massimo = nan_val();
    double soglia_pearson = PAIR_LIMIT;
};

struct SimulationResult
{
    std::string dataset_id;
    std::vector<DailyReplayRow> daily_replay;
    std::vector<CheckpointReplayRow> checkpoint_replay;
    std::vector<AssetReplayRow> asset_replay;
    std::vector<OpeningConsensusGapRow> opening_consensus_gap;
    std::vector<std::string> etf_event_raw_headers;
    std::vector<ConsensusEtfEventOutRow> consensus_etf_events;
    std::vector<PairCorrelationReplayRow> pair_correlation_replay;
    std::vector<PriceAdjustedConsensusRow> price_adjusted_consensus_audit;
    std::vector<ConsensusAnchorRow> consensus_correlation_anchors;
    std::vector<ConsensusPeerRow> consensus_correlated_peers;
    std::vector<ScenarioSummaryRow> scenario_summary;
    std::vector<ThresholdParamRow> thresholds;
    std::vector<SensitivityFamilyRow> sensitivity_families;
    std::vector<AssetThresholdRow> frozen_asset_consensus_thresholds;

    // Parallel monitoring & attribution
    std::vector<CorrEvolutionRow> correlation_evolution_all_pairs;
    std::vector<CorrEvolutionRow> correlation_evolution_report;
    std::vector<FocusOpeningGapRow> focus_opening_gap;
    std::vector<FocusAssetIntradayRow> focus_asset_intraday;
    std::vector<AlertAssetMapRow> alert_asset_map;
};

} // namespace b13

#endif