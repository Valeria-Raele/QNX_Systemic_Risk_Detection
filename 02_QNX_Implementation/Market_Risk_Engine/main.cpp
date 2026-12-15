#include "Market_Risk_Engine.hpp"

#include <exception>
#include <iostream>
#include <string>

int main(int argc, char* argv[])
{
    try
    {
        std::cout << "========================================\n";
        std::cout << "       MARKET RISK ENGINE\n";
        std::cout << "========================================\n";

        const std::string data_dir =
            (argc > 1) ? argv[1] : "data";
        const std::string output_dir =
            (argc > 2) ? argv[2] : "Output";

        std::cout << "Initializing engine...\n";

        MarketRiskEngine engine(data_dir, output_dir);
        if (!engine.initialize())
        {
            std::cerr << "ERROR: Engine initialization failed.\n";
            return 1;
        }

        std::cout << "Engine initialized.\n";

        if (!engine.run())
        {
            std::cerr << "ERROR: Engine execution failed.\n";
            engine.shutdown();
            return 1;
        }

        engine.shutdown();
        std::cout << "Engine completed successfully.\n";
        return 0;
    }
    catch (const std::exception& e)
    {
        std::cerr << "FATAL ERROR: " << e.what() << '\n';
        return 1;
    }
    catch (...)
    {
        std::cerr << "FATAL ERROR: Unknown exception.\n";
        return 2;
    }
}