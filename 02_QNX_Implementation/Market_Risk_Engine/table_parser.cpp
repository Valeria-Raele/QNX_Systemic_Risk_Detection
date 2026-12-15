#include "table_parser.hpp"
#include "math_calendar_utils.hpp"

#include <algorithm>
#include <iostream>
#include <set>
#include <stdexcept>
#include <string>
#include <tuple>
#include <unordered_set>
#include <vector>

namespace b13
{

namespace
{

int require_col(const CsvTable& table, const std::string& col_name)
{
    const int idx = table.column_index(col_name);
    if (idx < 0)
    {
        throw std::runtime_error(table.name + ": missing required column '" + col_name + "'");
    }
    return idx;
}

const std::string& cell_at(const std::vector<std::string>& row, int idx)
{
    static const std::string empty;
    if (idx < 0 || static_cast<std::size_t>(idx) >= row.size())
    {
        return empty;
    }
    return row[static_cast<std::size_t>(idx)];
}

bool load_checked(const DataLoader& loader, const std::string& name, CsvTable& out)
{
    if (!loader.load_csv_table(name, out))
    {
        throw std::runtime_error("Failed to load table: " + name);
    }
    return true;
}

} // namespace

bool load_all_raw_tables(const DataLoader& loader, RawTables& out)
{
    try
    {
        out = RawTables{};

        // 1. static_simulated_portfolio
        {
            CsvTable t;
            load_checked(loader, "static_simulated_portfolio", t);
            const int c_rank = require_col(t, "Initial_Rank");
            const int c_tick = require_col(t, "Asset_Ticker");
            const int c_w = require_col(t, "Simulated_Initial_Weight_Pct");

            out.portfolio.reserve(t.rows.size());
            for (const auto& r : t.rows)
            {
                PortfolioRow item;
                item.initial_rank = parse_int_or_default(cell_at(r, c_rank));
                item.asset_ticker = trim(cell_at(r, c_tick));
                item.simulated_initial_weight_pct = parse_double_or_nan(cell_at(r, c_w));
                out.portfolio.push_back(std::move(item));
            }
            std::sort(out.portfolio.begin(), out.portfolio.end(),
                      [](const PortfolioRow& a, const PortfolioRow& b) {
                          return a.initial_rank < b.initial_rank;
                      });
        }

        // 2. intraday_market_window
        {
            CsvTable t;
            load_checked(loader, "intraday_market_window", t);
            if (t.rows.empty())
            {
                throw std::runtime_error("intraday_market_window is empty");
            }
            const int c_id = require_col(t, "Dataset_ID");
            const int c_rs = require_col(t, "Requested_Start");
            const int c_re = require_col(t, "Requested_End");
            const int c_or = require_col(t, "OHLCV_Rows");
            const int c_gr = require_col(t, "Opening_Gap_Rows");

            const auto& r = t.rows.front();
            out.manifest.dataset_id = trim(cell_at(r, c_id));
            out.manifest.requested_start = normalize_date(cell_at(r, c_rs));
            out.manifest.requested_end = normalize_date(cell_at(r, c_re));
            out.manifest.ohlcv_rows = parse_int_or_default(cell_at(r, c_or));
            out.manifest.opening_gap_rows = parse_int_or_default(cell_at(r, c_gr));
        }

        // 3. intraday_market_5m
        {
            CsvTable t;
            load_checked(loader, "intraday_market_5m", t);
            const int c_tick = require_col(t, "Asset_Ticker");
            const int c_sdate = require_col(t, "Session_Date");
            const int c_ts = require_col(t, "Timestamp_UTC");
            const int c_open = require_col(t, "Open");
            const int c_close = require_col(t, "Close");
            const int c_lr = require_col(t, "Log_Return_5m");

            out.market_5m.reserve(t.rows.size());
            for (const auto& r : t.rows)
            {
                MarketBar5m item;
                item.asset_ticker = trim(cell_at(r, c_tick));
                item.session_date = normalize_date(cell_at(r, c_sdate));
                item.timestamp_utc_str = trim(cell_at(r, c_ts));
                item.timestamp_utc = parse_utc_timestamp_sec(item.timestamp_utc_str);
                item.open = parse_double_or_nan(cell_at(r, c_open));
                item.close = parse_double_or_nan(cell_at(r, c_close));
                item.log_return_5m = parse_double_or_nan(cell_at(r, c_lr));
                out.market_5m.push_back(std::move(item));
            }
        }

        // 4. intraday_opening_gap
        {
            CsvTable t;
            load_checked(loader, "intraday_opening_gap", t);
            const int c_tick = require_col(t, "Asset_Ticker");
            const int c_sdate = require_col(t, "Session_Date");
            const int c_avail = require_col(t, "Available_From_UTC");
            const int c_gap = require_col(t, "Opening_Gap_Pct");

            out.opening_gap.reserve(t.rows.size());
            for (const auto& r : t.rows)
            {
                OpeningGapInput item;
                item.asset_ticker = trim(cell_at(r, c_tick));
                item.session_date = normalize_date(cell_at(r, c_sdate));
                item.available_from_utc_str = trim(cell_at(r, c_avail));
                item.available_from_utc = parse_utc_timestamp_sec(item.available_from_utc_str);
                item.opening_gap_pct = parse_double_or_nan(cell_at(r, c_gap));
                out.opening_gap.push_back(std::move(item));
            }
        }

        // 5. static_active_etf_consensus
        {
            CsvTable t;
            load_checked(loader, "static_active_etf_consensus", t);
            const int c_ad = require_col(t, "Alert_Date");
            const int c_hd = require_col(t, "Holdings_Date");
            const int c_tick = require_col(t, "Asset_Ticker");
            const int c_chg = require_col(t, "Consensus_Published_Change_PP");
            const int c_ewc = require_col(t, "Consensus_ETFs_With_Changes");
            const int c_eui = require_col(t, "Consensus_ETFs_With_Usable_Interval");
            const int c_num = require_col(t, "Number_of_ETFs");

            out.active_etf_consensus.reserve(t.rows.size());
            for (const auto& r : t.rows)
            {
                ConsensusInputRow item;
                item.alert_date = normalize_date(cell_at(r, c_ad));
                item.holdings_date = normalize_date(cell_at(r, c_hd));
                item.asset_ticker = trim(cell_at(r, c_tick));
                item.consensus_published_change_pp = parse_double_or_nan(cell_at(r, c_chg));
                item.consensus_etfs_with_changes = parse_int_or_default(cell_at(r, c_ewc));
                item.consensus_etfs_with_usable_interval = parse_int_or_default(cell_at(r, c_eui));
                item.number_of_etfs = parse_int_or_default(cell_at(r, c_num));
                out.active_etf_consensus.push_back(std::move(item));
            }
        }

        // 6. static_daily_collective_consensus_statistics
        {
            CsvTable t;
            load_checked(loader, "static_daily_collective_consensus_statistics", t);
            const int c_ad = require_col(t, "Alert_Date");
            const int c_hd = require_col(t, "Holdings_Date");

            out.daily_collective_stats.reserve(t.rows.size());
            std::set<std::string> seen_alert_dates;
            for (const auto& r : t.rows)
            {
                DailyConsensusStatInput item;
                item.alert_date = normalize_date(cell_at(r, c_ad));
                item.holdings_date = normalize_date(cell_at(r, c_hd));
                if (!seen_alert_dates.insert(item.alert_date).second)
                {
                    throw std::runtime_error("Duplicate Alert_Date in static_daily_collective_consensus_statistics");
                }
                out.daily_collective_stats.push_back(std::move(item));
            }
        }

        // 7. static_asset_consensus_summary
        {
            CsvTable t;
            load_checked(loader, "static_asset_consensus_summary", t);
            const int c_tick = require_col(t, "Asset_Ticker");
            const int c_thr = require_col(t, "Extreme_Threshold_PP");

            out.asset_consensus_summary.reserve(t.rows.size());
            for (const auto& r : t.rows)
            {
                AssetConsensusSummaryRow item;
                item.asset_ticker = trim(cell_at(r, c_tick));
                item.extreme_threshold_pp = parse_double_or_nan(cell_at(r, c_thr));
                out.asset_consensus_summary.push_back(std::move(item));
            }
        }

        // 8. static_price_adjusted_weight_events
        {
            CsvTable t;
            load_checked(loader, "static_price_adjusted_weight_events", t);
            const int c_ad = require_col(t, "Alert_Date");
            const int c_hd = require_col(t, "Holdings_Date");
            const int c_tick = require_col(t, "Asset_Ticker");
            const int c_etf = require_col(t, "ETF_Ticker");
            const int c_eval = require_col(t, "Price_Adjustment_Evaluable");
            const int c_res = require_col(t, "Residual_Reallocation_PP");
            const int c_top50 = t.column_index("In_Top50");

            out.pa_weight_events.reserve(t.rows.size());
            for (const auto& r : t.rows)
            {
                PaWeightEventRow item;
                item.alert_date = normalize_date(cell_at(r, c_ad));
                item.holdings_date = normalize_date(cell_at(r, c_hd));
                item.asset_ticker = trim(cell_at(r, c_tick));
                item.etf_ticker = trim(cell_at(r, c_etf));
                item.has_in_top50_col = (c_top50 >= 0);
                item.in_top50 = (c_top50 >= 0) ? to_bool_strict(cell_at(r, c_top50)) : true;
                item.price_adjustment_evaluable = to_bool_strict(cell_at(r, c_eval));
                item.residual_reallocation_pp = parse_double_or_nan(cell_at(r, c_res));
                out.pa_weight_events.push_back(std::move(item));
            }
        }

        // 9. static_price_adjusted_asset_consensus
        {
            CsvTable t;
            load_checked(loader, "static_price_adjusted_asset_consensus", t);
            const int c_ad = require_col(t, "Alert_Date");
            const int c_tick = require_col(t, "Asset_Ticker");
            const int c_etfs = require_col(t, "ETFs");
            const int c_sum = require_col(t, "Sum_Residual_PP");

            out.pa_asset_consensus.reserve(t.rows.size());
            for (const auto& r : t.rows)
            {
                PaAssetConsensusRow item;
                item.alert_date = normalize_date(cell_at(r, c_ad));
                item.asset_ticker = trim(cell_at(r, c_tick));
                item.etfs = parse_int_or_default(cell_at(r, c_etfs));
                item.sum_residual_pp = parse_double_or_nan(cell_at(r, c_sum));
                out.pa_asset_consensus.push_back(std::move(item));
            }
        }

        // 10. static_etf_weight_events
        {
            CsvTable t;
            load_checked(loader, "static_etf_weight_events", t);
            const int c_ad = require_col(t, "Alert_Date");
            const int c_hd = require_col(t, "Holdings_Date");
            const int c_tick = require_col(t, "Asset_Ticker");
            const int c_etf = require_col(t, "ETF_Ticker");
            const int c_chg = require_col(t, "Change_PP");

            out.etf_weight_events_headers = t.headers;
            out.etf_weight_events.reserve(t.rows.size());
            for (const auto& r : t.rows)
            {
                EtfWeightEventInputRow item;
                item.alert_date = normalize_date(cell_at(r, c_ad));
                item.holdings_date = normalize_date(cell_at(r, c_hd));
                item.asset_ticker = trim(cell_at(r, c_tick));
                item.etf_ticker = trim(cell_at(r, c_etf));
                item.change_pp = parse_double_or_nan(cell_at(r, c_chg));
                item.raw_cells = r;
                out.etf_weight_events.push_back(std::move(item));
            }
        }

        // 11. intraday_trend_following
        {
            CsvTable t;
            load_checked(loader, "intraday_trend_following", t);
            const int c_tick = require_col(t, "Asset_Ticker");
            const int c_sdate = require_col(t, "Session_Date");
            const int c_tutc = require_col(t, "Timestamp_UTC");
            const int c_tet = require_col(t, "Timestamp_ET");
            const int c_win = require_col(t, "Operational_Window");
            const int c_close = require_col(t, "Close");
            const int c_sma = require_col(t, "SMA_Difference_Pct");
            const int c_pre = require_col(t, "Preliminary_Trend");
            const int c_sig = require_col(t, "Trend_Signal");
            const int c_vr = require_col(t, "Volume_Ratio");

            out.trend_following.reserve(t.rows.size());
            for (const auto& r : t.rows)
            {
                TrendRow item;
                item.asset_ticker = trim(cell_at(r, c_tick));
                item.session_date = normalize_date(cell_at(r, c_sdate));
                item.timestamp_utc = parse_utc_timestamp_sec(cell_at(r, c_tutc));
                item.timestamp_et = trim(cell_at(r, c_tet));
                item.operational_window = trim(cell_at(r, c_win));
                item.close = parse_double_or_nan(cell_at(r, c_close));
                item.sma_difference_pct = parse_double_or_nan(cell_at(r, c_sma));
                item.preliminary_trend = trim(cell_at(r, c_pre));
                item.trend_signal = trim(cell_at(r, c_sig));
                item.volume_ratio = parse_double_or_nan(cell_at(r, c_vr));
                item.clock = extract_clock_hm_from_et(item.timestamp_et);
                out.trend_following.push_back(std::move(item));
            }
        }

        // 12. intraday_realized_volatility
        {
            CsvTable t;
            load_checked(loader, "intraday_realized_volatility", t);
            const int c_tick = require_col(t, "Asset_Ticker");
            const int c_sdate = require_col(t, "Session_Date");
            const int c_tutc = require_col(t, "Timestamp_UTC");
            const int c_rv = require_col(t, "Realized_Volatility_90m_Pct");
            const int c_p95 = require_col(t, "RV_Threshold_P95");
            const int c_crit = require_col(t, "RV_Critical");

            out.realized_volatility.reserve(t.rows.size());
            for (const auto& r : t.rows)
            {
                RvRow item;
                item.asset_ticker = trim(cell_at(r, c_tick));
                item.session_date = normalize_date(cell_at(r, c_sdate));
                item.timestamp_utc = parse_utc_timestamp_sec(cell_at(r, c_tutc));
                item.realized_volatility_90m_pct = parse_double_or_nan(cell_at(r, c_rv));
                item.rv_threshold_p95 = parse_double_or_nan(cell_at(r, c_p95));
                item.rv_critical = parse_optional_bool(cell_at(r, c_crit));
                out.realized_volatility.push_back(std::move(item));
            }
        }

        // 13. intraday_drawdown
        {
            CsvTable t;
            load_checked(loader, "intraday_drawdown", t);
            const int c_tick = require_col(t, "Asset_Ticker");
            const int c_sdate = require_col(t, "Session_Date");
            const int c_tutc = require_col(t, "Timestamp_UTC");
            const int c_dd = require_col(t, "Drawdown_Pct");
            const int c_p95_1130 = require_col(t, "Drawdown_Threshold_P95_1130");
            const int c_crit_1130 = require_col(t, "Drawdown_Critical_1130");
            const int c_wml = require_col(t, "Window_Max_Loss_Pct");
            const int c_p95 = require_col(t, "Drawdown_Threshold_P95");
            const int c_crit = require_col(t, "Drawdown_Critical");
            const int c_rec = require_col(t, "Window_Recovery_PP");

            out.drawdown.reserve(t.rows.size());
            for (const auto& r : t.rows)
            {
                DdRow item;
                item.asset_ticker = trim(cell_at(r, c_tick));
                item.session_date = normalize_date(cell_at(r, c_sdate));
                item.timestamp_utc = parse_utc_timestamp_sec(cell_at(r, c_tutc));
                item.drawdown_pct = parse_double_or_nan(cell_at(r, c_dd));
                item.drawdown_threshold_p95_1130 = parse_double_or_nan(cell_at(r, c_p95_1130));
                item.drawdown_critical_1130 = parse_optional_bool(cell_at(r, c_crit_1130));
                item.window_max_loss_pct = parse_double_or_nan(cell_at(r, c_wml));
                item.drawdown_threshold_p95 = parse_double_or_nan(cell_at(r, c_p95));
                item.drawdown_critical = parse_optional_bool(cell_at(r, c_crit));
                item.window_recovery_pp = parse_double_or_nan(cell_at(r, c_rec));
                out.drawdown.push_back(std::move(item));
            }
        }

        // 14. intraday_asset_pair_correlation
        {
            CsvTable t;
            load_checked(loader, "intraday_asset_pair_correlation", t);
            const int c_sdate = require_col(t, "Session_Date");
            const int c_a = require_col(t, "Asset_Ticker");
            const int c_b = require_col(t, "Peer_Asset_Ticker");
            const int c_cp = require_col(t, "Correlation_Pairs");
            const int c_ep = require_col(t, "Expected_Correlation_Pairs");
            const int c_ac = require_col(t, "Asset_Correlation");
            const int c_ar = require_col(t, "Asset_Window_Return_Pct");
            const int c_pr = require_col(t, "Peer_Window_Return_Pct");
            const int c_c75 = require_col(t, "Correlation_Above_075");
            const int c_pc = require_col(t, "Pair_Critical");

            out.pair_correlation.reserve(t.rows.size());
            for (const auto& r : t.rows)
            {
                PairCorrRow item;
                item.session_date = normalize_date(cell_at(r, c_sdate));
                item.asset_ticker = trim(cell_at(r, c_a));
                item.peer_asset_ticker = trim(cell_at(r, c_b));
                item.correlation_pairs = parse_int_or_default(cell_at(r, c_cp));
                item.expected_correlation_pairs = parse_int_or_default(cell_at(r, c_ep));
                item.asset_correlation = parse_double_or_nan(cell_at(r, c_ac));
                item.asset_window_return_pct = parse_double_or_nan(cell_at(r, c_ar));
                item.peer_window_return_pct = parse_double_or_nan(cell_at(r, c_pr));
                item.correlation_above_075 = parse_optional_bool(cell_at(r, c_c75));
                item.pair_critical = parse_optional_bool(cell_at(r, c_pc));
                out.pair_correlation.push_back(std::move(item));
            }
        }

        // 15 & 16. Optional holdings & changes
        if (loader.has_table("static_active_etf_holdings") &&
            loader.has_table("static_active_etf_changes"))
        {
            out.has_holdings_tables = true;
            {
                CsvTable t;
                load_checked(loader, "static_active_etf_holdings", t);
                const int c_hd = require_col(t, "Holdings_Date");
                const int c_etf = require_col(t, "ETF_Ticker");
                const int c_tick = require_col(t, "Asset_Ticker");
                const int c_w = require_col(t, "Weight_Pct");
                out.holdings.reserve(t.rows.size());
                for (const auto& r : t.rows)
                {
                    HoldingsRow item;
                    item.holdings_date = normalize_date(cell_at(r, c_hd));
                    item.etf_ticker = trim(cell_at(r, c_etf));
                    item.asset_ticker = trim(cell_at(r, c_tick));
                    item.weight_pct = parse_double_or_nan(cell_at(r, c_w));
                    if (!is_finite(item.weight_pct)) item.weight_pct = 0.0;
                    out.holdings.push_back(std::move(item));
                }
            }
            {
                CsvTable t;
                load_checked(loader, "static_active_etf_changes", t);
                const int c_hd = require_col(t, "Holdings_Date");
                const int c_etf = require_col(t, "ETF_Ticker");
                const int c_tick = require_col(t, "Asset_Ticker");
                const int c_pw = require_col(t, "Previous_Weight_Pct");
                out.changes.reserve(t.rows.size());
                for (const auto& r : t.rows)
                {
                    ChangesRow item;
                    item.holdings_date = normalize_date(cell_at(r, c_hd));
                    item.etf_ticker = trim(cell_at(r, c_etf));
                    item.asset_ticker = trim(cell_at(r, c_tick));
                    item.previous_weight_pct = parse_double_or_nan(cell_at(r, c_pw));
                    if (!is_finite(item.previous_weight_pct)) item.previous_weight_pct = 0.0;
                    out.changes.push_back(std::move(item));
                }
            }
        }

        // Core structural assertions matching Python BOX 13
        std::set<std::string> port_tickers;
        double sum_weights = 0.0;
        for (const auto& p : out.portfolio)
        {
            port_tickers.insert(p.asset_ticker);
            sum_weights += p.simulated_initial_weight_pct;
        }
        if (port_tickers.size() != static_cast<std::size_t>(EXPECTED_ASSETS) ||
            out.portfolio.size() != static_cast<std::size_t>(EXPECTED_ASSETS) ||
            !is_close(sum_weights, 100.0, 1e-5, 1e-6))
        {
            throw std::runtime_error("Portfolio validation failed (50 tickers / 100% weight)");
        }
        if (out.manifest.requested_start != START_DATE || out.manifest.requested_end != END_DATE)
        {
            throw std::runtime_error("Manifest date window mismatch");
        }
        if (static_cast<int>(out.market_5m.size()) != out.manifest.ohlcv_rows ||
            static_cast<int>(out.opening_gap.size()) != out.manifest.opening_gap_rows)
        {
            throw std::runtime_error("Manifest OHLCV/Opening_Gap row count mismatch");
        }

        return true;
    }
    catch (const std::exception& e)
    {
        std::cerr << "Table parsing error: " << e.what() << '\n';
        return false;
    }
}

} // namespace b13