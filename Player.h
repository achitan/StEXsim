#pragma once

#include <iostream>
#include <string>
#include <vector>
#include <map>
#include <unordered_map>
#include <memory>
#include "Ticker.h"
#include "TechnicalAnalyzer.h"
#include "SimRandom.h"

class Player {
private:
    std::string m_name;
    std::map<std::string, double> m_portofolio;
    std::map<std::string, std::pair<double, int>> m_sellmap;
    std::map<std::string, std::pair<double, int>> m_buymap;
    double m_capital;
    int m_behaviour;
    int m_shortCount = 0;
    bool m_isBankrupt = false;

    SimRandom::Rng m_rng;
    std::shared_ptr<const RNNAnalyzer> m_rnnModel; // RNN traders do not trade without a model
    std::vector<size_t> m_watchlist;
    std::vector<double> m_historyRing; // Contiguous ring buffer: [slot * m_ringCap + pos]
    size_t m_ringCap = 0;
    size_t m_ringHead = 0;
    size_t m_ringCount = 0;

    void initWatchlist(size_t totalTickers);
    void updateWatchlistHistory(const std::vector<Ticker>& tickers);

public:
    Player(std::string n);
    Player(std::string n, double c);
    Player(std::string n, double c, int b);

    void setBehaviour(int b);
    int getBehaviour() const;

    void setRng(SimRandom::Rng rng) { m_rng = rng; }
    SimRandom::Rng& rng() { return m_rng; }
    void setRnnModel(std::shared_ptr<const RNNAnalyzer> model) { m_rnnModel = std::move(model); }

    void setCapital(double c);
    double getCapital() const;
    std::string getName() const;

    void addBuyOrder(std::string t, double c, unsigned int d);
    void addSellOrder(const std::string& tickerName, double quantity, unsigned int targetDay);

    void deleteSellOrder(std::string t);
    void deleteBuyOrder(std::string t);
    void showOrders();

    double calculateNetWorth(const std::vector<Ticker>& tickers,
        const std::unordered_map<std::string, size_t>* tickerIndex = nullptr) const;
    double calculateShortExposure(const std::vector<Ticker>& tickers,
        const std::unordered_map<std::string, size_t>* tickerIndex = nullptr) const;

    const std::map<std::string, std::pair<double, int>>& getBuyOrders() const;
    const std::map<std::string, std::pair<double, int>>& getSellOrders() const;
    const std::map<std::string, double>& getPortfolio() const;
    double getShares(const std::string& tickerName) const;

    void addPortofolio(std::string t, double v);
    void makeDecision(const std::vector<Ticker>& tickers, unsigned int currentDay,
        const std::unordered_map<std::string, size_t>* tickerIndex = nullptr);
    void checkAndHandleMarginCall(const std::vector<Ticker>& tickers, unsigned int currentDay,
        const std::unordered_map<std::string, size_t>* tickerIndex = nullptr);
    void handleBankruptcy(const std::vector<Ticker>& tickers,
        std::map<std::string, double>& clearingLedger,
        const std::unordered_map<std::string, size_t>* tickerIndex = nullptr);
    bool isBankrupt() const { return m_isBankrupt; }
};