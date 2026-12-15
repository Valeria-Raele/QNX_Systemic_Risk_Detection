#ifndef TABLE_PARSER_HPP
#define TABLE_PARSER_HPP

#include "data_loader.hpp"
#include "types.hpp"

namespace b13
{

bool load_all_raw_tables(const DataLoader& loader, RawTables& out_tables);

} // namespace b13

#endif