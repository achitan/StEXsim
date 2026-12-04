#pragma once

#include <iostream>
#include <string>
#include <vector>
#include <map>
#include "Ticker.h"
#include "TechnicalAnalyzer.h" // Include RNNAnalyzer

class Player {
private:
	std::string m_name;
	std::map<std::string, double> m_portofolio;
	std::map<std::string, std::pair<double, int>> m_sellmap;
	std::map<std::string, std::pair<double, int>> m_buymap;
	double m_capital;
	int m_behaviour;

	// Persistent RNN Analyzer, fixed watchlist, and local price history per player
	RNNAnalyzer m_rnnAnalyzer;
	std::vector<size_t> m_watchlist;
	std::map<std::string, std::vector<double>> m_localPriceHistory;

	void initWatchlist(size_t totalTickers);
	void updateWatchlistHistory(const std::vector<Ticker>& tickers);

public:
	Player(std::string n);
	Player(std::string n, double c);
	Player(std::string n, double c, int b);

	void setBehaviour(int b);
	int getBehaviour() const;

	void setCapital(double c);
	double getCapital() const;
	std::string getName() const;

	void addBuyOrder(std::string t, double c, unsigned int d);
	void addSellOrder(const std::string& tickerName, double quantity, unsigned int targetDay);

	void deleteSellOrder(std::string t);
	void deleteBuyOrder(std::string t);
	void showOrders();

	double calculateNetWorth(const std::vector<Ticker>& tickers) const;

	std::map<std::string, std::pair<double, int>> getBuyOrders();
	std::map<std::string, std::pair<double, int>> getSellOrders();
	const std::map<std::string, double>& getPortfolio() const;

	void addPortofolio(std::string t, double v);
	void makeDecision(const std::vector<Ticker>& tickers, unsigned int currentDay);
	void checkAndHandleMarginCall(const std::vector<Ticker>& tickers, unsigned int currentDay);
	void handleBankruptcy(const std::vector<Ticker>& tickers);
};