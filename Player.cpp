#include "Player.h"
#include <iostream>
#include <random>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <functional>
#include <numeric>

// Constructors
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

double Player::getShares(const std::string& tickerName) const {
    auto it = this->m_portofolio.find(tickerName);
    return (it != this->m_portofolio.end()) ? it->second : 0.0;
}

void Player::addPortofolio(std::string t, double v) {
    double& shares = this->m_portofolio[t];
    bool wasShort = (shares < 0.0);
    shares += v;
    bool isShort = (shares < 0.0);
    if (!wasShort && isShort) ++m_shortCount;
    else if (wasShort && !isShort) --m_shortCount;
}

void Player::addBuyOrder(std::string t, double c, unsigned int d) {
    this->m_buymap[t].first += c;
    this->m_buymap[t].second = static_cast<int>(d);
}

void Player::addSellOrder(const std::string& tickerName, double quantity, unsigned int targetDay) {
    double sharesOwned = this->getShares(tickerName);

    // Short-selling pre-filter: require margin collateral when selling more than owned
    if (quantity > sharesOwned) {
        double shortShares = quantity - std::max(0.0, sharesOwned);
        double estimatedCollateralNeeded = shortShares * 10.0;

        if (m_capital < estimatedCollateralNeeded) {
            return;
        }
    }

    this->m_sellmap[tickerName].first += quantity;
    this->m_sellmap[tickerName].second = static_cast<int>(targetDay);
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

const std::map<std::string, std::pair<double, int>>& Player::getBuyOrders() const {
    return this->m_buymap;
}

const std::map<std::string, std::pair<double, int>>& Player::getSellOrders() const {
    return this->m_sellmap;
}

void Player::showOrders() {
    std::cout << "=====BUY ORDERS FOR " << this->m_name << "=====" << std::endl;
    for (const auto& ord : this->m_buymap) {
        std::cout << ord.first << " for $" << ord.second.first << std::endl;
    }
    std::cout << "=====SELL ORDERS FOR " << this->m_name << "=====" << std::endl;
    for (const auto& ord : this->m_sellmap) {
        std::cout << ord.first << " for " << ord.second.first << " shares." << std::endl;
    }
}

// Valuation, Margin Calls & Bankruptcy
double Player::calculateNetWorth(const std::vector<Ticker>& tickers,
    const std::unordered_map<std::string, size_t>* tickerIndex) const {
    double total = this->m_capital;
    for (const auto& holding : this->m_portofolio) {
        if (holding.second == 0.0) continue;
        if (tickerIndex) {
            auto idxIt = tickerIndex->find(holding.first);
            if (idxIt != tickerIndex->end()) {
                total += holding.second * tickers[idxIt->second].getPrice();
            }
        }
        else {
            auto it = std::find_if(tickers.begin(), tickers.end(), [&](const Ticker& t) {
                return t.getName() == holding.first;
                });
            if (it != tickers.end()) {
                total += holding.second * it->getPrice();
            }
        }
    }
    return total;
}

void Player::checkAndHandleMarginCall(const std::vector<Ticker>& tickers, unsigned int currentDay,
    const std::unordered_map<std::string, size_t>* tickerIndex) {
    if (m_isBankrupt || m_shortCount <= 0) return;

    double currentNetWorth = this->calculateNetWorth(tickers, tickerIndex);
    double shortExposure = 0.0;

    auto getPrice = [&](const std::string& name) -> double {
        if (tickerIndex) {
            auto idxIt = tickerIndex->find(name);
            return (idxIt != tickerIndex->end()) ? tickers[idxIt->second].getPrice() : 0.0;
        }
        auto it = std::find_if(tickers.begin(), tickers.end(), [&](const Ticker& t) {
            return t.getName() == name;
            });
        return (it != tickers.end()) ? it->getPrice() : 0.0;
        };

    for (const auto& holding : this->m_portofolio) {
        if (holding.second < 0.0) {
            shortExposure += std::abs(holding.second) * getPrice(holding.first);
        }
    }

    // Trigger margin call BEFORE net worth hits zero (25% maintenance margin)
    if (currentNetWorth < shortExposure * 0.25) {
        for (const auto& holding : this->m_portofolio) {
            double price = getPrice(holding.first);
            if (price <= 0.0) continue;

            if (holding.second < 0.0) {
                // Force buy-to-cover (expires end of today)
                this->addBuyOrder(holding.first, std::abs(holding.second) * price * 1.03, currentDay);
            }
            else if (holding.second >= 1.0) {
                // Liquidate long holdings to help fund the short cover
                this->addSellOrder(holding.first, holding.second, currentDay);
            }
        }
    }
}

void Player::handleBankruptcy(const std::vector<Ticker>& tickers,
    const std::unordered_map<std::string, size_t>* tickerIndex) {
    // True O(1) fast path: cannot be insolvent if cash >= 0 and holding no shorts
    if (m_isBankrupt || (this->m_capital >= 0.0 && this->m_shortCount <= 0)) return;

    if (this->calculateNetWorth(tickers, tickerIndex) < 0.0) {
        this->m_isBankrupt = true;
        this->m_portofolio.clear(); // Seize longs and close out shorts
        this->m_buymap.clear();     // Drop any pending unsubmitted orders
        this->m_sellmap.clear();
        this->m_shortCount = 0;
        this->m_capital = 0.0;
    }
}

// Fixed 100-Ticker Watchlist & Ring Buffer
void Player::initWatchlist(size_t totalTickers) {
    if (totalTickers == 0 || !m_watchlist.empty()) return;

    size_t watchlistSize = std::min<size_t>(100, totalTickers);
    size_t playerHash = std::hash<std::string>{}(this->m_name);

    size_t stride = 1;
    if (this->m_behaviour == 2) stride = 53;
    else if (this->m_behaviour == 3) stride = 71;
    else if (this->m_behaviour == 4) stride = 97;

    while (std::gcd(stride, totalTickers) != 1) {
        ++stride;
    }

    m_watchlist.reserve(watchlistSize);
    for (size_t k = 0; k < watchlistSize; ++k) {
        m_watchlist.push_back((playerHash + k * stride) % totalTickers);
    }

    m_ringCap = (this->m_behaviour == 4) ? 32 : 16;
    m_historyRing.assign(watchlistSize * m_ringCap, 0.0);
    m_ringHead = 0;
    m_ringCount = 0;
}

void Player::updateWatchlistHistory(const std::vector<Ticker>& tickers) {
    if (this->m_behaviour < 2 || this->m_behaviour > 4 || tickers.empty()) return;

    if (m_watchlist.empty()) {
        this->initWatchlist(tickers.size());
    }

    const size_t wSize = m_watchlist.size();
    for (size_t w = 0; w < wSize; ++w) {
        double price = tickers[m_watchlist[w]].getPrice();
        m_historyRing[w * m_ringCap + m_ringHead] = (price > 0.0) ? price : 0.01;
    }

    if (++m_ringHead == m_ringCap) m_ringHead = 0;
    if (m_ringCount < m_ringCap) ++m_ringCount;
}

// Decision Making Engine
void Player::makeDecision(const std::vector<Ticker>& tickers, unsigned int currentDay) {
    if (m_isBankrupt || tickers.empty()) return;

    this->updateWatchlistHistory(tickers);

    // Do not place speculative trades on days when a margin call already queued forced orders
    if (!this->m_buymap.empty() || !this->m_sellmap.empty()) return;

    thread_local std::mt19937 re(std::random_device{}());

    // 1. Random liquidity injection / profit taking (25% chance) for non-fundamental typologies
    // Value (3) and Investment Banks (5) sell purposefully when holdings exceed intrinsicValue.
    if (this->m_behaviour != 3 && this->m_behaviour != 5 &&
        !this->m_portofolio.empty() && std::uniform_int_distribution<int>(0, 3)(re) == 0) {
        for (const auto& holding : this->m_portofolio) {
            if (holding.second > 2.0) {
                double sellQty = std::uniform_real_distribution<double>(1.0, holding.second * 0.35)(re);
                this->addSellOrder(holding.first, sellQty, currentDay + 3);
                return;
            }
        }
    }

    const size_t newestPos = (m_ringCap > 0) ? ((m_ringHead + m_ringCap - 1) % m_ringCap) : 0;
    const size_t oldestPos = (m_ringCount == m_ringCap) ? m_ringHead : 0;

    // 2. Behavioral Typology Strategies
    switch (this->m_behaviour) {
    case 1: { // NOISE / RETAIL TRADER
        if (this->m_capital <= 100.0) break;

        std::uniform_int_distribution<size_t> distTick(0, tickers.size() - 1);
        std::uniform_real_distribution<double> distCap(50.0, this->m_capital / 5.0);

        const auto& chosenTicker = tickers[distTick(re)];
        double spend = distCap(re);
        double targetPrice = chosenTicker.getPrice() * (1.0 + std::uniform_real_distribution<double>(-0.05, 0.05)(re));
        double qty = spend / targetPrice;

        if (qty >= 1.0 && this->m_capital >= spend) {
            if (std::uniform_int_distribution<int>(1, 20)(re) == 1) {
                this->addSellOrder(chosenTicker.getName(), std::max(1.0, qty * 0.25), currentDay + 3);
            }
            else {
                this->addBuyOrder(chosenTicker.getName(), spend, currentDay + 3);
            }
        }
        break;
    }
    case 2: { // MOMENTUM TRADER
        if (this->m_capital <= 500.0 || m_ringCount < 3) break;

        size_t bestIdx = SIZE_MAX;
        double bestGainRatio = 1.005;
        const size_t wSize = m_watchlist.size();

        for (size_t w = 0; w < wSize; ++w) {
            const double* slot = &m_historyRing[w * m_ringCap];
            double oldestPrice = slot[oldestPos];
            double currentPrice = slot[newestPos];
            if (oldestPrice > 0.0) {
                double gainRatio = currentPrice / oldestPrice;
                if (gainRatio > bestGainRatio) {
                    bestGainRatio = gainRatio;
                    bestIdx = m_watchlist[w];
                }
            }
        }

        if (bestIdx != SIZE_MAX) {
            this->addBuyOrder(tickers[bestIdx].getName(), this->m_capital / 4.0, currentDay + 2);
        }
        break;
    }
    case 3: { // VALUE INVESTOR (Fundamental intrinsicValue anchor)
        const size_t wSize = m_watchlist.size();

        // Step A: Trim or exit watched holdings trading above intrinsic value (supplies asks into bubbles)
        if (!this->m_portofolio.empty()) {
            size_t bestSellIdx = SIZE_MAX;
            double highestValuation = 1.12; // Require at least +12% premium over intrinsic value
            double ownedToSell = 0.0;

            for (size_t w = 0; w < wSize; ++w) {
                size_t tIdx = m_watchlist[w];
                double valRatio = tickers[tIdx].getValuationRatio();
                if (valRatio > highestValuation) {
                    double shares = this->getShares(tickers[tIdx].getName());
                    if (shares >= 2.0) {
                        highestValuation = valRatio;
                        bestSellIdx = tIdx;
                        ownedToSell = shares;
                    }
                }
            }

            if (bestSellIdx != SIZE_MAX) {
                double sellFraction = (highestValuation > 1.35) ? 0.80 : 0.40;
                double sellQty = std::max(1.0, ownedToSell * sellFraction);
                this->addSellOrder(tickers[bestSellIdx].getName(), sellQty, currentDay + 3);
                break;
            }
        }

        // Step B: Buy deepest fundamental discount (>= 8% margin of safety below intrinsic value)
        if (this->m_capital <= 200.0) break;

        size_t bestBuyIdx = SIZE_MAX;
        double deepestDiscount = 0.92;

        for (size_t w = 0; w < wSize; ++w) {
            size_t tIdx = m_watchlist[w];
            double valRatio = tickers[tIdx].getValuationRatio();
            if (valRatio < deepestDiscount) {
                deepestDiscount = valRatio;
                bestBuyIdx = tIdx;
            }
        }

        // Hold dry powder in cash if nothing on the watchlist is genuinely undervalued
        if (bestBuyIdx != SIZE_MAX) {
            this->addBuyOrder(tickers[bestBuyIdx].getName(), this->m_capital / 4.0, currentDay + 5);
        }
        break;
    }
    case 4: { // RNN TRADER
        if (this->m_capital <= 100.0 || m_ringCount < 5) break;

        size_t bestBuyIdx = SIZE_MAX;
        double bestUpside = 1.002;
        size_t bestShortIdx = SIZE_MAX;
        double bestDownside = 0.995;
        double shortTickerPrice = 0.0;

        const size_t wSize = m_watchlist.size();
        for (size_t w = 0; w < wSize; ++w) {
            const double* slot = &m_historyRing[w * m_ringCap];
            double currentPrice = slot[newestPos];
            if (currentPrice <= 0.0) continue;

            double predictedPrice = m_rnnAnalyzer.predictLastRing(slot, m_ringCap, oldestPos, m_ringCount);
            double predictedRatio = predictedPrice / currentPrice;

            if (predictedRatio > bestUpside) {
                bestUpside = predictedRatio;
                bestBuyIdx = m_watchlist[w];
            }
            if (predictedRatio < bestDownside) {
                bestDownside = predictedRatio;
                bestShortIdx = m_watchlist[w];
                shortTickerPrice = currentPrice;
            }
        }

        if (bestBuyIdx != SIZE_MAX && (bestUpside - 1.0) >= (1.0 - bestDownside) && this->m_capital > 200.0) {
            this->addBuyOrder(tickers[bestBuyIdx].getName(), this->m_capital / 4.0, currentDay + 3);
        }
        else if (bestShortIdx != SIZE_MAX && shortTickerPrice > 0.0 && this->m_capital > 1000.0) {
            double shortQty = (this->m_capital / 12.0) / shortTickerPrice;
            if (shortQty >= 1.0) {
                this->addSellOrder(tickers[bestShortIdx].getName(), shortQty, currentDay + 3);
            }
        }
        break;
    }
    case 5: { // INVESTMENT BANK (Two-sided institutional fundamental desk)
        std::uniform_int_distribution<size_t> distTick(0, tickers.size() - 1);
        const size_t sampleCount = std::min<size_t>(80, tickers.size());

        // Step A: Sell overvalued inventory to supply institutional liquidity into rallies
        size_t bestSellIdx = SIZE_MAX;
        double highestVal = 1.10;
        double sellShares = 0.0;

        size_t bestBuyIdx = SIZE_MAX;
        double lowestVal = 0.92;

        for (size_t s = 0; s < sampleCount; ++s) {
            size_t tIdx = distTick(re);
            const auto& t = tickers[tIdx];
            double valRatio = t.getValuationRatio();

            if (valRatio > highestVal) {
                double owned = this->getShares(t.getName());
                if (owned >= 5.0) {
                    highestVal = valRatio;
                    bestSellIdx = tIdx;
                    sellShares = owned;
                }
            }
            if (valRatio < lowestVal) {
                lowestVal = valRatio;
                bestBuyIdx = tIdx;
            }
        }

        if (bestSellIdx != SIZE_MAX) {
            this->addSellOrder(tickers[bestSellIdx].getName(), std::max(1.0, sellShares * 0.30), currentDay + 2);
            break;
        }

        if (bestBuyIdx != SIZE_MAX && this->m_capital >= 1000000.0) {
            const auto& chosenTicker = tickers[bestBuyIdx];
            double maxFloatSpend = static_cast<double>(chosenTicker.getCapitalization()) * 0.02;
            double heavySpend = std::min(this->m_capital * 0.02, std::max(10000.0, maxFloatSpend));
            double heavyQty = heavySpend / chosenTicker.getPrice();

            if (heavyQty >= 1.0 && this->m_capital >= heavySpend) {
                this->addBuyOrder(chosenTicker.getName(), heavySpend, currentDay + 1);
            }
        }
        break;
    }
    default:
        break;
    }
}