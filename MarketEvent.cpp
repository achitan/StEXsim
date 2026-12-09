#include "MarketEvent.h"
#include <random>
#include <algorithm>
#include <iostream>

SimRandom::Rng MarketEvent::m_rng;
std::unordered_map<std::string, unsigned int> MarketEvent::m_lastEventDay;
std::map<unsigned int, std::vector<std::pair<std::string, double>>> MarketEvent::m_dailyEvents;

void MarketEvent::processEvents(std::vector<Ticker>& tickers, unsigned int currentDay) {
    auto& re = m_rng;

    // Organic daily fundamental drift (~+7.6% annualized mean, ~11.5% annualized vol)
    std::normal_distribution<double> driftDist(0.0002, 0.006);

    // Rare exogenous shocks: 1% daily chance after 30-day cooldown, -15% to +15% impact
    std::uniform_real_distribution<double> probDist(0.0, 1.0);
    std::uniform_real_distribution<double> impactDist(-0.15, 0.15);

    for (auto& ticker : tickers) {
        // 1. Apply organic daily drift to fundamental intrinsic value
        double drift = std::clamp(driftDist(re), -0.05, 0.05);
        ticker.driftIntrinsicValue(1.0 + drift);

        // 2. Roll the 1% shock probability before doing the cooldown map lookup
        if (probDist(re) >= 0.01) {
            continue;
        }

        const std::string& tName = ticker.getName();
        auto it = m_lastEventDay.find(tName);
        if (it != m_lastEventDay.end() && currentDay < it->second + 30) {
            continue;
        }

        double impactFactor = impactDist(re); // e.g., 0.02, -0.14, etc.

        // Permanent shift to fundamental intrinsic value
        ticker.driftIntrinsicValue(1.0 + impactFactor);

        // Partial immediate spot-price reaction (leaves a 35% mispricing gap for the order book)
        double newPrice = ticker.getPrice() * (1.0 + impactFactor * 0.65);
        if (newPrice < 0.01) {
            newPrice = 0.01;
        }

        ticker.setPrice(newPrice);
        m_lastEventDay[tName] = currentDay;
        m_dailyEvents[currentDay].push_back({ tName, impactFactor });

        //std::cout << "[MARKET EVENT] Day " << currentDay
        //    << " | Shock on Ticker [" << tName
        //    << "] -> Fundamental changed by " << (impactFactor * 100.0)
        //    << "% (New Price: " << newPrice
        //    << ", Intrinsic: " << ticker.getIntrinsicValue() << ")" << std::endl;
    }
}

const std::map<unsigned int, std::vector<std::pair<std::string, double>>>& MarketEvent::getMarketEvents() {
    return m_dailyEvents;
}

void MarketEvent::resetCooldowns() {
    m_rng = SimRandom::stream(SimRandom::kEventStream);
    m_lastEventDay.clear();
    m_dailyEvents.clear();
}