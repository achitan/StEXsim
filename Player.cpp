#include "Player.h"
#include <iostream>
#include <random>
#include <algorithm>
#include <cmath>
#include <functional>

// Constructors (Initializing m_rnnAnalyzer)
Player::Player(std::string n)
    : m_name(n), m_capital(0.0), m_behaviour(1), m_rnnAnalyzer(1, 8) {}

Player::Player(std::string n, double c)
    : m_name(n), m_capital(c), m_behaviour(1), m_rnnAnalyzer(1, 8) {}

Player::Player(std::string n, double c, int b)
    : m_name(n), m_capital(c), m_behaviour(b), m_rnnAnalyzer(1, 8) {}

// Getters & Setters
std::string Player::getName() const {
    return this->m_name;
}

double Player::getCapital() const {
    return this->m_capital;
}

void Player::setCapital(double c) {
    this->m_capital = c;
}

int Player::getBehaviour() const {
    return this->m_behaviour;
}

void Player::setBehaviour(int b) {
    this->m_behaviour = b;
}

// Portfolio & Order Management
const std::map<std::string, double>& Player::getPortfolio() const {
    return this->m_portofolio;
}

void Player::addPortofolio(std::string t, double v) {
    this->m_portofolio[t] += v;
}

void Player::addBuyOrder(std::string t, double c, unsigned int d) {
    this->m_buymap[t].first += c;
    this->m_buymap[t].second = d;
}

void Player::addSellOrder(const std::string& tickerName, double quantity, unsigned int targetDay) {
    double sharesOwned = 0.0;
    auto it = m_portofolio.find(tickerName);
    if (it != m_portofolio.end()) {
        sharesOwned = it->second;
    }

    // Short-selling validation: if selling more shares than owned, require margin collateral
    if (quantity > sharesOwned) {
        double shortShares = quantity - sharesOwned;
        double estimatedCollateralNeeded = shortShares * 10.0;

        if (m_capital < estimatedCollateralNeeded) {
            return; // Insufficient margin collateral to open/expand short position
        }
    }

    this->m_sellmap[tickerName].first += quantity;
    this->m_sellmap[tickerName].second = targetDay;
}

void Player::deleteBuyOrder(std::string t) {
    if (t == "*") {
        this->m_buymap.clear();
    }
    else {
        this->m_buymap.erase(t);
    }
}

void Player::deleteSellOrder(std::string t) {
    if (t == "*") {
        this->m_sellmap.clear();
    }
    else {
        this->m_sellmap.erase(t);
    }
}

std::map<std::string, std::pair<double, int>> Player::getBuyOrders() {
    return this->m_buymap;
}

std::map<std::string, std::pair<double, int>> Player::getSellOrders() {
    return this->m_sellmap;
}

void Player::showOrders() {
    std::cout << "=====BUY ORDERS FOR " << this->m_name << "=====" << std::endl;
    for (auto& ord : this->m_buymap) {
        std::cout << ord.first << " for $" << ord.second.first << std::endl;
    }
    std::cout << "=====SELL ORDERS FOR " << this->m_name << "=====" << std::endl;
    for (auto& ord : this->m_sellmap) {
        std::cout << ord.first << " for " << ord.second.first << " shares." << std::endl;
    }
}

double Player::calculateNetWorth(const std::vector<Ticker>& tickers) const {
    double total = this->m_capital;
    for (const auto& holding : this->m_portofolio) {
        auto it = std::find_if(tickers.begin(), tickers.end(), [&](const Ticker& t) {
            return t.getName() == holding.first;
            });
        if (it != tickers.end()) {
            // If holding.second is negative (short position), this subtracts the liability
            total += holding.second * it->getPrice();
        }
    }
    return total;
}

void Player::checkAndHandleMarginCall(const std::vector<Ticker>& tickers, unsigned int currentDay) {
    double currentNetWorth = this->calculateNetWorth(tickers);

    // If Net Worth drops below zero, trigger margin call and force buy-to-cover orders
    if (currentNetWorth < 0.0) {
        for (const auto& holding : this->m_portofolio) {
            std::string tickerName = holding.first;
            double sharesHeld = holding.second;

            if (sharesHeld < 0.0) {
                double sharesToCover = std::abs(sharesHeld);
                auto it = std::find_if(tickers.begin(), tickers.end(), [&](const Ticker& t) {
                    return t.getName() == tickerName;
                    });

                if (it != tickers.end()) {
                    double marketPrice = it->getPrice();
                    double totalCoverCost = sharesToCover * marketPrice;
                    this->addBuyOrder(tickerName, totalCoverCost, currentDay);
                }
            }
        }
    }
}

void Player::handleBankruptcy(const std::vector<Ticker>& tickers) {
    double currentNetWorth = this->calculateNetWorth(tickers);

    // Absolute Bankruptcy: Both liquid cash and total net worth are negative
    if (this->m_capital < 0.0 && currentNetWorth < 0.0) {
        for (auto& holding : this->m_portofolio) {
            if (holding.second < 0.0) {
                holding.second = 0.0; // Zeroize remaining open short liabilities
            }
        }
        this->m_capital = 0.0;
    }
}

// Decision Making Engine
// Replace Player::makeDecision in Player.cpp with this balanced version:
void Player::makeDecision(const std::vector<Ticker>& tickers, unsigned int currentDay) {
    if (tickers.empty() || this->m_capital <= 100.0) return;

    std::random_device rd;
    std::default_random_engine re(rd());

    // 1. LIQUIDITY INJECTION / PROFIT TAKING: 25% chance to sell a portion of existing positive holdings
    if (!this->m_portofolio.empty() && std::uniform_int_distribution<int>(0, 3)(re) == 0) {
        for (const auto& holding : this->m_portofolio) {
            if (holding.second > 2.0) {
                // Sell between 10% and 35% of current long position
                double sellQty = std::uniform_real_distribution<double>(1.0, holding.second * 0.35)(re);
                this->addSellOrder(holding.first, sellQty, currentDay + 3);
                return;
            }
        }
    }

    // 2. Behavioral Typology Strategies
    switch (this->m_behaviour) {
    case 1: { // NOISE / RETAIL TRADER (Mostly buys, rare 5% impulse short)
        std::uniform_int_distribution<size_t> distTick(0, tickers.size() - 1);
        std::uniform_real_distribution<double> distCap(50.0, this->m_capital / 5.0);

        const auto& chosenTicker = tickers[distTick(re)];
        double spend = distCap(re);

        double targetPrice = chosenTicker.getPrice() * (1.0 + (std::uniform_real_distribution<double>(-0.05, 0.05)(re)));
        double qty = spend / targetPrice;

        if (qty >= 1.0 && this->m_capital >= spend) {
            // Only 5% chance (1 in 20) to short-sell, with a conservative position size
            if (std::uniform_int_distribution<int>(1, 20)(re) == 1) {
                double safeShortQty = std::max(1.0, qty * 0.25);
                this->addSellOrder(chosenTicker.getName(), safeShortQty, currentDay + 3);
            }
            else {
                this->addBuyOrder(chosenTicker.getName(), spend, currentDay + 3);
            }
        }
        break;
    }
    case 2: { // MOMENTUM TRADER (Chases recent price winners across a 15-ticker watchlist)
        if (this->m_capital <= 500.0) break;

        size_t watchlistSize = std::min<size_t>(15, tickers.size());
        size_t playerHash = std::hash<std::string>{}(this->m_name);

        std::string bestMomTicker = "";
        double bestGainRatio = 1.005; // Look for stocks that rose at least +0.5%

        for (size_t k = 0; k < watchlistSize; ++k) {
            const auto& ticker = tickers[(playerHash + k * 53) % tickers.size()];
            std::string tName = ticker.getName();
            double currentPrice = ticker.getPrice();

            auto& history = m_localPriceHistory[tName];
            history.push_back(currentPrice);
            if (history.size() > 16) history.erase(history.begin());

            if (history.size() >= 3 && history.front() > 0.0) {
                double gainRatio = currentPrice / history.front();
                if (gainRatio > bestGainRatio) {
                    bestGainRatio = gainRatio;
                    bestMomTicker = tName;
                }
            }
        }

        if (!bestMomTicker.empty()) {
            double spend = this->m_capital / 4.0;
            this->addBuyOrder(bestMomTicker, spend, currentDay + 2);
        }
        break;
    }
    case 3: { // VALUE INVESTOR (Buys undervalued dips below their Simple Moving Average)
        if (this->m_capital <= 200.0) break;

        size_t watchlistSize = std::min<size_t>(15, tickers.size());
        size_t playerHash = std::hash<std::string>{}(this->m_name);

        std::string bestValueTicker = "";
        double deepestDiscount = 0.995; // Look for stocks trading below their recent SMA

        for (size_t k = 0; k < watchlistSize; ++k) {
            const auto& ticker = tickers[(playerHash + k * 71) % tickers.size()];
            std::string tName = ticker.getName();
            double currentPrice = ticker.getPrice();

            auto& history = m_localPriceHistory[tName];
            history.push_back(currentPrice);
            if (history.size() > 16) history.erase(history.begin());

            if (history.size() >= 5) {
                std::vector<double> sma = TechnicalAnalyzer::calculateSMA(history, 5);
                double currentSMA = sma.back();
                if (currentSMA > 0.0) {
                    double ratioToSMA = currentPrice / currentSMA;
                    if (ratioToSMA < deepestDiscount) {
                        deepestDiscount = ratioToSMA;
                        bestValueTicker = tName;
                    }
                }
            }
        }

        // Fallback to cheapest stock in sample during the first 4 warmup days
        if (bestValueTicker.empty()) {
            std::uniform_int_distribution<size_t> distTick(0, tickers.size() - 1);
            bestValueTicker = tickers[distTick(re)].getName();
        }

        double spend = this->m_capital / 3.0;
        this->addBuyOrder(bestValueTicker, spend, currentDay + 5);
        break;
    }
    case 4: { // RNN TRADER (Uses persistent RNNAnalyzer on a 15-ticker watchlist to Buy or Short-Sell)
        size_t watchlistSize = std::min<size_t>(15, tickers.size());
        std::string bestBuyTicker = "";
        double bestUpside = 1.002;

        std::string bestShortTicker = "";
        double bestDownside = 0.995; // Require a stronger -0.5% signal before shorting
        double shortTickerPrice = 0.0;

        size_t playerHash = std::hash<std::string>{}(this->m_name);

        for (size_t k = 0; k < watchlistSize; ++k) {
            const auto& ticker = tickers[(playerHash + k * 97) % tickers.size()];
            std::string tName = ticker.getName();
            double currentPrice = static_cast<double>(ticker.getPrice());
            if (currentPrice <= 0.0) continue;

            auto& history = m_localPriceHistory[tName];
            history.push_back(currentPrice);
            if (history.size() > 32) {
                history.erase(history.begin());
            }

            if (history.size() < 5) continue;

            std::vector<double> forecast = m_rnnAnalyzer.predictTrajectory(history);
            if (forecast.empty()) continue;

            double predictedRatio = forecast.back() / currentPrice;
            if (predictedRatio > bestUpside) {
                bestUpside = predictedRatio;
                bestBuyTicker = tName;
            }
            if (predictedRatio < bestDownside) {
                bestDownside = predictedRatio;
                bestShortTicker = tName;
                shortTickerPrice = currentPrice;
            }
        }

        if (!bestBuyTicker.empty() && (bestUpside - 1.0) >= (1.0 - bestDownside) && this->m_capital > 200.0) {
            double spend = this->m_capital / 4.0;
            this->addBuyOrder(bestBuyTicker, spend, currentDay + 3);
        }
        else if (!bestShortTicker.empty() && shortTickerPrice > 0.0 && this->m_capital > 1000.0) {
            double shortQty = (this->m_capital / 12.0) / shortTickerPrice;
            if (shortQty >= 1.0) {
                this->addSellOrder(bestShortTicker, shortQty, currentDay + 3);
            }
        }
        break;
    }
    case 5: { // INVESTMENT BANK: Massive capital, heavy weight, executes block orders
        if (this->m_capital < 1000000.0) break;

        std::uniform_int_distribution<size_t> distTick(0, tickers.size() - 1);
        const auto& chosenTicker = tickers[distTick(re)];

        std::uniform_real_distribution<double> distBlockAlloc(0.10, 0.25);
        double heavySpend = this->m_capital * distBlockAlloc(re);

        double targetPrice = static_cast<double>(chosenTicker.getPrice());
        double heavyQty = heavySpend / targetPrice;

        if (heavyQty >= 1.0 && this->m_capital >= heavySpend) {
            this->addBuyOrder(chosenTicker.getName(), heavySpend, currentDay + 1);
        }
        break;
    }
    default: {
        break;
    }
    }
}