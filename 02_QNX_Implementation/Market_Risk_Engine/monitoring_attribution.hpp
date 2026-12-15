#ifndef MONITORING_ATTRIBUTION_HPP
#define MONITORING_ATTRIBUTION_HPP

#include "types.hpp"

namespace b13
{

void add_parallel_monitoring(SimulationResult& result);
void build_alert_asset_map(SimulationResult& result);

} // namespace b13

#endif