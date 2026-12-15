#ifndef REPORT_EXPORTER_HPP
#define REPORT_EXPORTER_HPP

#include "types.hpp"

#include <string>

namespace b13
{

std::string build_legend(double peak_thr, double extreme_thr, double etf_extreme_thr);

bool export_all_outputs(const SimulationResult& result, const std::string& output_dir);

} // namespace b13

#endif