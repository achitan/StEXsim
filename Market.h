#pragma once

#include <string>
#include <vector>
#include <map>
#include <unordered_map>
#include <memory>

#include "Ticker.h"
#include "Player.h"
#include "MarketMechanics.h"
#include "TechnicalAnalyzer.h"

class Market {
private:
	MarketMechanics m_mechanics;
	std::vector<Ticker> m_tickerV;
	std::vector<Player> m_playerV;
	std::map<std::string, std::vector<double>> m_priceHistory;
	std::map<std::string, double> m_clearingLedger; // Net positions seized from bankrupt players
	void createTickers(long long n);
	void createPlayers(long m);
	void placeOrders();
	void recordMarket();
	void distributeDividends();
	std::unordered_map<std::string, size_t> m_tickerIndex;
	bool m_includeRnnTraders = true;
	std::vector<std::shared_ptr<const RNNAnalyzer>> m_rnnModels;
	std::vector<double> m_rnnPriceRing; // Recent prices: [ticker * RNNAnalyzer::kInputWindow + pos]
	size_t m_rnnRingHead = 0;
	size_t m_rnnRingCount = 0;
	std::vector<double> m_rnnForecasts; // Predicted next-day price ratios: [model * tickers + ticker]
	void updateRnnForecasts();
	void initFastLookups();

public:
	static unsigned int date;
	// includeRnnTraders = false splits retail players across Noise, Momentum and Value only
	Market(long long n, long m, bool includeRnnTraders = true);
	void setRnnModels(const std::vector<std::shared_ptr<const RNNAnalyzer>>& models);
	void updateMarket();
	const std::vector<Player>& getPlayers() const;
	const std::vector<Ticker>& getTickers() const;
	const std::map<std::string, double>& getClearingLedger() const;
	std::vector<double> getTickerPriceHisto(std::string t);
};