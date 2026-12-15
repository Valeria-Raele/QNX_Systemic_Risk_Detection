#ifndef CONSENSUS_ENGINE_HPP
#define CONSENSUS_ENGINE_HPP

#include "types.hpp"

#include <map>
#include <string>
#include <vector>

namespace b13
{

struct ConsensusEngineOutput
{
    std::vector<PriceAdjustedConsensusRow> audit;
    std::vector<DailyConsensusOutRow> daily_out;
    DistributionThresholds pa_collective_thresholds;
    std::map<std::string, double> pa_asset_thresholds;
    DistributionThresholds pa_etf_event_thresholds;
};

DistributionThresholds compute_distribution_thresholds(const std::vector<double>& values);

ConsensusEngineOutput build_old_rules_price_adjusted_consensus(
    const RawTables& raw,
    const std::vector<std::string>& tickers);

std::map<std::string, DailyHoldingsMatrix> build_daily_holdings_matrices(
    const RawTables& raw,
    const std::vector<SessionInfo>& sessions,
    const std::vector<std::string>& tickers);

} // namespace b13

#endif