#include "data_loader.hpp"

#include <algorithm>
#include <fstream>
#include <iostream>
#include <sstream>
#include <utility>

int CsvTable::column_index(const std::string& column_name) const
{
    for (std::size_t i = 0; i < headers.size(); ++i)
    {
        if (headers[i] == column_name)
        {
            return static_cast<int>(i);
        }
    }
    return -1;
}

const std::vector<std::string>& DataLoader::required_tables()
{
    static const std::vector<std::string> tables = {
        "static_simulated_portfolio",
        "intraday_market_window",
        "intraday_market_5m",
        "intraday_opening_gap",
        "static_collective_thresholds",
        "static_active_etf_consensus",
        "static_daily_collective_consensus_statistics",
        "static_asset_consensus_summary",
        "static_price_adjusted_weight_events",
        "static_price_adjusted_asset_consensus",
        "static_etf_weight_events",
        "intraday_trend_following",
        "intraday_realized_volatility",
        "intraday_drawdown",
        "intraday_asset_pair_correlation"
    };
    return tables;
}

const std::vector<std::string>& DataLoader::optional_tables()
{
    static const std::vector<std::string> tables = {
        "static_active_etf_holdings",
        "static_active_etf_changes"
    };
    return tables;
}

DataLoader::DataLoader(const std::string& data_dir)
{
    info.database_path = data_dir;
}

std::string DataLoader::table_path(const std::string& table_name) const
{
    std::string base = info.database_path;
    while (!base.empty() && (base.back() == '/' || base.back() == '\\'))
    {
        base.pop_back();
    }
    if (base.empty())
    {
        return table_name + ".csv";
    }
    return base + "/" + table_name + ".csv";
}

bool DataLoader::connect()
{
    close();

    if (info.database_path.empty())
    {
        std::cerr << "Data directory path is empty.\n";
        return false;
    }

    auto exists = [this](const std::string& name) -> bool {
        std::ifstream f(table_path(name), std::ios::binary);
        return f.good();
    };

    bool any_found = false;
    for (const auto& name : required_tables())
    {
        if (exists(name))
        {
            any_found = true;
            break;
        }
    }

    if (!any_found)
    {
        std::cerr << "Data directory not found or missing BOX 13 CSV files: "
                  << info.database_path << '\n';
        return false;
    }

    connected = true;
    return true;
}

bool DataLoader::load_table_names()
{
    if (!connected)
        return false;

    info.tables.clear();

    auto check_and_add = [this](const std::vector<std::string>& candidates) {
        for (const auto& name : candidates)
        {
            std::ifstream f(table_path(name), std::ios::binary);
            if (f.good())
            {
                info.tables.push_back(name);
            }
        }
    };

    check_and_add(required_tables());
    check_and_add(optional_tables());

    return !info.tables.empty();
}

bool DataLoader::is_connected() const
{
    return connected;
}

void DataLoader::close()
{
    info.tables.clear();
    connected = false;
}

bool DataLoader::has_table(const std::string& table_name) const
{
    return std::find(info.tables.begin(), info.tables.end(), table_name) != info.tables.end();
}

bool DataLoader::validate_required_tables(std::vector<std::string>& missing_tables) const
{
    missing_tables.clear();
    for (const auto& name : required_tables())
    {
        std::ifstream f(table_path(name), std::ios::binary);
        if (!f.good())
        {
            missing_tables.push_back(name);
        }
    }
    return missing_tables.empty();
}

bool DataLoader::load_csv_table(const std::string& table_name, CsvTable& out_table) const
{
    if (!connected)
        return false;

    const std::string path = table_path(table_name);
    std::ifstream file(path, std::ios::binary);
    if (!file.good())
    {
        std::cerr << "Unable to open CSV file: " << path << '\n';
        return false;
    }

    std::ostringstream buffer;
    buffer << file.rdbuf();
    const std::string content = buffer.str();

    out_table = CsvTable{};
    out_table.name = table_name;

    std::size_t start = 0;
    if (content.size() >= 3 &&
        static_cast<unsigned char>(content[0]) == 0xEF &&
        static_cast<unsigned char>(content[1]) == 0xBB &&
        static_cast<unsigned char>(content[2]) == 0xBF)
    {
        start = 3;
    }

    bool in_quotes = false;
    bool has_headers = false;
    std::string field;
    std::vector<std::string> row;

    auto commit_row = [&]() {
        if (!has_headers)
        {
            if (!(row.size() == 1 && row[0].empty()))
            {
                out_table.headers = std::move(row);
                has_headers = true;
            }
        }
        else
        {
            const bool empty_trailing =
                (row.size() == 1 && row[0].empty() && out_table.headers.size() > 1);
            if (!empty_trailing)
            {
                out_table.rows.push_back(std::move(row));
            }
        }
        row.clear();
    };

    for (std::size_t i = start; i < content.size(); ++i)
    {
        const char c = content[i];

        if (in_quotes)
        {
            if (c == '"')
            {
                if (i + 1 < content.size() && content[i + 1] == '"')
                {
                    field.push_back('"');
                    ++i;
                }
                else
                {
                    in_quotes = false;
                }
            }
            else
            {
                field.push_back(c);
            }
        }
        else
        {
            if (c == '"' && field.empty())
            {
                in_quotes = true;
            }
            else if (c == ',')
            {
                row.push_back(std::move(field));
                field.clear();
            }
            else if (c == '\r')
            {
                if (i + 1 < content.size() && content[i + 1] == '\n')
                {
                    continue;
                }
                row.push_back(std::move(field));
                field.clear();
                commit_row();
            }
            else if (c == '\n')
            {
                row.push_back(std::move(field));
                field.clear();
                commit_row();
            }
            else
            {
                field.push_back(c);
            }
        }
    }

    if (!field.empty() || !row.empty())
    {
        row.push_back(std::move(field));
        field.clear();
        commit_row();
    }

    if (!has_headers)
    {
        std::cerr << "CSV file is empty or missing header row: " << path << '\n';
        return false;
    }

    return true;
}

const DatabaseInfo& DataLoader::get_info() const
{
    return info;
}