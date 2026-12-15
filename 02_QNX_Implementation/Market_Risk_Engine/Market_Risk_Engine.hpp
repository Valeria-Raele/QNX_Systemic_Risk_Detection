#ifndef MARKET_RISK_ENGINE_HPP
#define MARKET_RISK_ENGINE_HPP

#include "data_loader.hpp"

#include <string>

class MarketRiskEngine
{
public:
    MarketRiskEngine(const std::string& data_dir, const std::string& output_dir);
    ~MarketRiskEngine() = default;

    MarketRiskEngine(const MarketRiskEngine&) = delete;
    MarketRiskEngine& operator=(const MarketRiskEngine&) = delete;

    bool initialize();
    bool run();
    void shutdown();

private:
    std::string data_dir_;
    std::string output_dir_;
    DataLoader loader_;
};

#endif