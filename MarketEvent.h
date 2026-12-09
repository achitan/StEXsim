#ifndef MARKET_EVENT_H
#define MARKET_EVENT_H

#include <vector>
#include <string>
#include <unordered_map>
#include <map>
#include "Ticker.h"
#include "SimRandom.h"

class MarketEvent {
private:
    static SimRandom::Rng m_rng;
    static std::unordered_map<std::string, unsigned int> m_lastEventDay;
    static std::map<unsigned int, std::vector<std::pair<std::string, double>>> m_dailyEvents;

public:
    static void processEvents(std::vector<Ticker>& tickers, unsigned int currentDay);

    static const std::map<unsigned int, std::vector<std::pair<std::string, double>>>& getMarketEvents();

    static void resetCooldowns();
};

#endif // MARKET_EVENT_H