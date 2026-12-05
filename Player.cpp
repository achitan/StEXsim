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
    // Value (3) and Investment Banks (5) sell purposefully based on intrinsicValue bands.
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
    case 3: { // VALUE INVESTOR (Tuned buy < 0.98x | hold 0.98x-1.30x | trim > 1.30x)
        const size_t wSize = m_watchlist.size();

        // Step A: Trim or exit watched holdings only once significantly overvalued (> 1.30x)
        if (!this->m_portofolio.empty()) {
            size_t bestSellIdx = SIZE_MAX;
            double highestValuation = 1.30;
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
                double sellFraction = (highestValuation > 1.60) ? 0.75 : 0.35;
                double sellQty = std::max(1.0, ownedToSell * sellFraction);
                this->addSellOrder(tickers[bestSellIdx].getName(), sellQty, currentDay + 3);
                break;
            }
        }

        // Step B: Buy deepest fundamental discount below 0.98x intrinsicValue
        if (this->m_capital <= 200.0) break;

        size_t bestBuyIdx = SIZE_MAX;
        double deepestDiscount = 0.98;

        for (size_t w = 0; w < wSize; ++w) {
            size_t tIdx = m_watchlist[w];
            double valRatio = tickers[tIdx].getValuationRatio();
            if (valRatio < deepestDiscount) {
                deepestDiscount = valRatio;
                bestBuyIdx = tIdx;
            }
        }

        // Scale conviction with margin of safety: 1/3 cash on deep discounts (< 0.90x), 1/4 on moderate discounts
        if (bestBuyIdx != SIZE_MAX) {
            double spend = (deepestDiscount < 0.90) ? (this->m_capital / 3.0) : (this->m_capital / 4.0);
            this->addBuyOrder(tickers[bestBuyIdx].getName(), spend, currentDay + 5);
        }
        break;
    }
    case 4: { // RNN TRADER (Fee-aware +-1.5% signal thresholds)
        if (this->m_capital <= 100.0 || m_ringCount < 5) break;

        size_t bestBuyIdx = SIZE_MAX;
        double bestUpside = 1.015;
        size_t bestShortIdx = SIZE_MAX;
        double bestDownside = 0.985;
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
    case 5: { // INVESTMENT BANK (Tuned deep buy < 0.85x | trim > 1.20x | bubble short > 1.35x | cover <= 1.02x)
        struct Candidate {
            size_t idx;
            double ratio;
        };

        std::vector<Candidate> bubbleTargets;
        std::vector<Candidate> valueTargets;
        bubbleTargets.reserve(64);
        valueTargets.reserve(32);

        size_t bestTrimIdx = SIZE_MAX;
        double highestTrimVal = 1.20;
        double trimShares = 0.0;
        int coversQueued = 0;

        for (size_t tIdx = 0; tIdx < tickers.size(); ++tIdx) {
            const auto& t = tickers[tIdx];
            double price = t.getPrice();
            if (price <= 0.0) continue;

            double valRatio = t.getValuationRatio();
            double owned = this->getShares(t.getName());

            // Step A: Cover profitable arbitrage shorts once price returns to fair value (<= 1.02x)
            if (owned < -0.5 && valRatio <= 1.02 && coversQueued < 16) {
                this->addBuyOrder(t.getName(), std::abs(owned) * price * 1.02, currentDay + 1);
                ++coversQueued;
                continue;
            }

            // Step B: Flag overheated rallies above 1.35x intrinsicValue for institutional short-arb
            if (valRatio > 1.35) {
                bubbleTargets.push_back({ tIdx, valRatio });
            }
            // Moderate overvaluation long inventory trim (> 1.20x)
            else if (valRatio > highestTrimVal && owned >= 5.0) {
                highestTrimVal = valRatio;
                bestTrimIdx = tIdx;
                trimShares = owned;
            }
            // Step C: Reserve institutional buying floor for deep crashes (< 0.85x)
            else if (valRatio < 0.85) {
                valueTargets.push_back({ tIdx, valRatio });
            }
        }

        // Execute bubble-arbitrage supply/shorts on the 16 most overheated tickers
        if (!bubbleTargets.empty()) {
            size_t arbCount = std::min<size_t>(16, bubbleTargets.size());
            std::partial_sort(bubbleTargets.begin(), bubbleTargets.begin() + arbCount, bubbleTargets.end(),
                [](const Candidate& a, const Candidate& b) { return a.ratio > b.ratio; });

            for (size_t k = 0; k < arbCount; ++k) {
                const auto& t = tickers[bubbleTargets[k].idx];
                double price = t.getPrice();
                double owned = this->getShares(t.getName());

                // Cap short exposure per ticker to 0.5% of IB cash or 1% of market cap
                double maxShortDollars = std::min(this->m_capital * 0.005,
                    std::max(25000.0, static_cast<double>(t.getCapitalization()) * 0.01));
                double currentShortDollars = (owned < 0.0) ? (std::abs(owned) * price) : 0.0;
                double remainingShortDollars = std::max(0.0, maxShortDollars - currentShortDollars);

                double sellQty = (owned > 0.0) ? owned : 0.0;
                sellQty += remainingShortDollars / price;

                if (sellQty >= 1.0) {
                    this->addSellOrder(t.getName(), sellQty, currentDay + 1);
                }
            }
        }

        // Trim the single most overvalued non-bubble long holding
        if (bestTrimIdx != SIZE_MAX) {
            this->addSellOrder(tickers[bestTrimIdx].getName(), std::max(1.0, trimShares * 0.30), currentDay + 2);
        }

        // Provide crash-floor buying on up to 4 deeply distressed tickers (< 0.85x)
        if (!valueTargets.empty() && this->m_capital >= 1000000.0) {
            size_t buyCount = std::min<size_t>(4, valueTargets.size());
            std::partial_sort(valueTargets.begin(), valueTargets.begin() + buyCount, valueTargets.end(),
                [](const Candidate& a, const Candidate& b) { return a.ratio < b.ratio; });

            for (size_t k = 0; k < buyCount; ++k) {
                const auto& t = tickers[valueTargets[k].idx];
                double maxFloatSpend = static_cast<double>(t.getCapitalization()) * 0.01;
                double heavySpend = std::min(this->m_capital * 0.005, std::max(10000.0, maxFloatSpend));
                double heavyQty = heavySpend / t.getPrice();

                if (heavyQty >= 1.0 && this->m_capital >= heavySpend) {
                    this->addBuyOrder(t.getName(), heavySpend, currentDay + 1);
                }
            }
        }
        break;
    }
    default:
        break;
    }
}