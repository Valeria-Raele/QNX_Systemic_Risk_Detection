#ifndef CONSTANTS_HPP
#define CONSTANTS_HPP

#include <array>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <string>

namespace b13
{

inline constexpr const char* START_DATE = "2026-10-07";
inline constexpr const char* END_DATE = "2026-12-04";

inline constexpr int EXPECTED_ASSETS = 50;
inline constexpr int EXPECTED_PAIRS = 1225; // 50 * 49 / 2
inline constexpr int EXPECTED_ETFS = 34;
inline constexpr int EXPECTED_SESSIONS = 42;

inline constexpr std::array<const char*, 4> CLOCKS = {"11:30", "13:00", "14:30", "16:00"};

inline constexpr double RV_BREADTH = 20.0;
inline constexpr double CORR_BREADTH = 10.83;
inline constexpr double PAIR_LIMIT = 0.75;
inline constexpr double RV_FLOOR = 0.39;
inline constexpr double DD_FLOOR = 0.99;
inline constexpr double DD_BREADTH = 20.0;
inline constexpr double MIN_COVERAGE = 0.80;

inline constexpr int FAMILIES_TO_ALARM = 2;
inline constexpr int CLEAN_TO_CLEAR = 2;
inline constexpr bool PARTIAL_CORR_VOTE = true;

inline constexpr double ETF_RELIABLE_PP = 1.5;
inline constexpr double ETF_MAX_RELIABLE_PP = 2.0;
inline constexpr double TREND_RETURN_THRESHOLD_PCT = 2.0;
inline constexpr int VOLUME_MIN_HISTORY = 20;

inline constexpr double PREALERT_CORR_MOD_PCT = 2.20;
inline constexpr double PREALERT_CORR_HIGH_PCT = 3.50;
inline constexpr double PREALERT_CORR_LEVA_MIN = 2.00;
inline constexpr double PREALERT_DOMINO_MIN = 1.65;
inline constexpr double PREALERT_MASSA_MIN_PCT = 8.00;
inline constexpr double PREALERT_MASSA_LEVA_MIN = 1.50;
inline constexpr int PREALERT_PAIRS_CRIT_MIN = 20;
inline constexpr int PREALERT_ASSETS_TOT_MIN = 14;
inline constexpr int PREALERT_ETF_TOT_MIN = 24;
inline constexpr double PREALERT_CONS_ATT_PP = 0.0060;
inline constexpr double PREALERT_CONS_STRONG_PP = 0.0125;
inline constexpr int PREALERT_MIN_CORR_HISTORY = 5;

inline double nan_val()
{
    return std::numeric_limits<double>::quiet_NaN();
}

inline int sell_limit(const std::string& clock)
{
    if (clock == "11:30") return 17;
    if (clock == "13:00") return 5;
    if (clock == "14:30") return 3;
    if (clock == "16:00") return 3;
    throw std::runtime_error("Unknown clock for SELL_LIMIT: " + clock);
}

inline int buy_limit(const std::string& clock)
{
    if (clock == "11:30") return 17;
    if (clock == "13:00") return 9;
    if (clock == "14:30") return 5;
    if (clock == "16:00") return 5;
    throw std::runtime_error("Unknown clock for BUY_LIMIT: " + clock);
}

inline double spread_p95(const std::string& clock)
{
    if (clock == "11:30") return 0.981982;
    if (clock == "13:00") return 0.615103;
    if (clock == "14:30") return 0.524231;
    if (clock == "16:00") return 0.487760;
    throw std::runtime_error("Unknown clock for SPREAD_P95: " + clock);
}

inline double spread_extreme(const std::string& clock)
{
    if (clock == "11:30") return 1.297818;
    if (clock == "13:00") return 0.806251;
    if (clock == "14:30") return 0.645099;
    if (clock == "16:00") return 0.643329;
    throw std::runtime_error("Unknown clock for SPREAD_EXTREME: " + clock);
}

} // namespace b13

#endif