#include "Market_Risk_Engine.hpp"
#include "monitoring_attribution.hpp"
#include "report_exporter.hpp"
#include "simulation_engine.hpp"
#include "table_parser.hpp"
#include "types.hpp"

#include <exception>
#include <iostream>
#include <string>
#include <vector>

MarketRiskEngine::MarketRiskEngine(const std::string& data_dir,
                                   const std::string& output_dir)
    : data_dir_(data_dir),
      output_dir_(output_dir),
      loader_(data_dir)
{
}

bool MarketRiskEngine::initialize()
{
    try
    {
        if (!loader_.connect())
        {
            std::cerr << "ERROR: Failed to access data directory: "
                      << data_dir_ << '\n';
            return false;
        }

        if (!loader_.load_table_names())
        {
            std::cerr << "ERROR: No CSV tables found in: "
                      << data_dir_ << '\n';
            loader_.close();
            return false;
        }

        std::vector<std::string> missing_tables;
        if (!loader_.validate_required_tables(missing_tables))
        {
            std::cerr << "ERROR: Missing required BOX 13 tables:\n";
            for (const auto& name : missing_tables)
            {
                std::cerr << " - " << name << ".csv\n";
            }
            loader_.close();
            return false;
        }

        const auto& tables = loader_.get_info().tables;
        std::cout << "\nMARKET RISK ENGINE\n"
                  << "Data directory connected successfully: " << data_dir_ << '\n'
                  << "Output directory: " << output_dir_ << '\n'
                  << "Tables detected: " << tables.size() << '\n';

        return true;
    }
    catch (const std::exception& e)
    {
        std::cerr << "Initialization error: " << e.what() << '\n';
        loader_.close();
        return false;
    }
}

bool MarketRiskEngine::run()
{
    try
    {
        std::cout << "Loading BOX 13 tables...\n";
        b13::RawTables raw;
        if (!b13::load_all_raw_tables(loader_, raw))
        {
            return false;
        }

        std::cout << "Running BOX 13 replay simulation...\n";
        b13::SimulationResult result = b13::simulate(raw);

        std::cout << "Running dual-track monitoring & alert attribution...\n";
        b13::add_parallel_monitoring(result);
        b13::build_alert_asset_map(result);

        std::cout << "Exporting BOX 13 outputs...\n";
        if (!b13::export_all_outputs(result, output_dir_))
        {
            return false;
        }

        return true;
    }
    catch (const std::exception& e)
    {
        std::cerr << "Execution error: " << e.what() << '\n';
        return false;
    }
}

void MarketRiskEngine::shutdown()
{
    loader_.close();
}