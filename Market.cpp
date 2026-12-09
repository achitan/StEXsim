#include "Market.h"
#include "MarketEvent.h"
#include "ParallelFor.h"

Market::Market(long long n, long m, bool includeRnnTraders)
    : m_mechanics(std::max<long long>(5000, static_cast<long long>(m) * 2)),
    m_includeRnnTraders(includeRnnTraders) {
    this->m_playerV.clear();
    this->m_tickerV.clear();
    MarketEvent::resetCooldowns();
    this->createTickers(n);
    this->createPlayers(m);
    this->initFastLookups();
    this->recordMarket();
    this->updateIndeces();
}

Market::Market(std::vector<Ticker> ts, std::vector<Player> ps)
    : m_mechanics(std::max<long long>(5000, static_cast<long long>(ps.size()) * 2)) {
    this->m_playerV.clear();
    this->m_tickerV.clear();
    MarketEvent::resetCooldowns();
    this->m_playerV = ps;
    this->m_tickerV = ts;
    this->initFastLookups();
    this->recordMarket();
    this->updateIndeces();
}

Market::Market(std::vector<Ticker> ts) : m_mechanics(10000) {
    this->m_tickerV.clear();
    this->m_playerV.clear();
    MarketEvent::resetCooldowns();
    this->m_tickerV = ts;
    this->initFastLookups();
}

void Market::createTickers(long long n) {
    const size_t targetCount = (n > 0) ? static_cast<size_t>(n) : 0;
    std::vector<std::string> ticks;
    ticks.reserve(targetCount);
    auto re = SimRandom::stream(SimRandom::kTickerStream);
    std::uniform_int_distribution<short> r_char(65, 90);

    // Names start at 3 letters; each round replaces the duplicates with names one letter longer
    for (size_t letters = 3; ticks.size() < targetCount; ++letters) {
        const size_t missing = targetCount - ticks.size();
        for (size_t k = 0; k < missing; ++k) {
            std::string name(letters, ' ');
            for (auto& c : name) {
                c = static_cast<char>(r_char(re));
            }
            ticks.push_back(std::move(name));
        }
        std::sort(ticks.begin(), ticks.end());
        ticks.erase(std::unique(ticks.begin(), ticks.end()), ticks.end());
    }
    std::vector<long long> volumes(ticks.size());
    std::vector<double> prices(ticks.size());
    std::uniform_int_distribution<long long> r_longlong(100'000, 1'000'000);
    std::uniform_real_distribution<double> r_double(1., 50.);
    std::uniform_real_distribution<double> r_fairMult(0.88, 1.12);

    for (auto& v : volumes) {
        v = r_longlong(re);
    }
    for (auto& p : prices) {
        p = r_double(re);
    }
    auto iterVs = volumes.begin();
    auto iterPs = prices.begin();
    for (auto& t : ticks) {
        double ipoPrice = *iterPs;
        double intrinsicVal = ipoPrice * r_fairMult(re);
        this->m_tickerV.push_back(Ticker(t, *iterVs, ipoPrice, intrinsicVal));

        ++iterVs; ++iterPs;
    }
}

void Market::createPlayers(long m) {
    if (m <= 0) return;

    const size_t numPlayers = static_cast<size_t>(m);
    const size_t numTickers = this->m_tickerV.size();

    this->m_playerV.reserve(this->m_playerV.size() + numPlayers);

    auto re = SimRandom::stream(SimRandom::kPlayerSetupStream);

    std::uniform_int_distribution<long long> r_retailWealth(1'000, 1'000'000);       // Retail Day-0 total wealth
    std::uniform_int_distribution<long long> r_ibWealth(50'000'000, 200'000'000);    // Investment Bank Day-0 total wealth
    std::uniform_int_distribution<int> r_behavior(1, m_includeRnnTraders ? 4 : 3);   // Retail typologies; 4 is RNN
    std::uniform_real_distribution<double> distEquityRatio(0.40, 0.60);              // Balanced ~50/50 cash vs equity
    std::uniform_int_distribution<size_t> distTick(0, numTickers > 0 ? numTickers - 1 : 0);

    // Day-0 holdings cannot exceed shares outstanding; budget that finds no shares stays in cash
    std::vector<double> remainingFloat;
    remainingFloat.reserve(numTickers);
    for (const auto& t : this->m_tickerV) {
        remainingFloat.push_back(static_cast<double>(t.getVolume()));
    }

    for (size_t playerIndex = 0; playerIndex < numPlayers; ++playerIndex) {
        std::string playerName = "Player" + std::to_string(playerIndex + 1);

        // Designate the first 3 players as Investment Banks (Behavior 5)
        if (playerIndex < 3) {
            double totalWealth = static_cast<double>(r_ibWealth(re));
            double equityBudget = (numTickers > 0) ? (totalWealth * 0.50) : 0.0;
            double cashRemaining = totalWealth - equityBudget;

            Player ibPlayer(playerName, cashRemaining);
            ibPlayer.setBehaviour(5);

            // Spread institutional Day-0 equity across the entire ticker universe for market-wide ask depth
            if (numTickers > 0) {
                double perTickerBudget = equityBudget / static_cast<double>(numTickers);
                for (size_t tIdx = 0; tIdx < numTickers; ++tIdx) {
                    const auto& t = this->m_tickerV[tIdx];
                    double price = t.getPrice();
                    double shares = (price > 0.0) ? std::floor(perTickerBudget / price) : 0.0;
                    shares = std::min(shares, remainingFloat[tIdx]);
                    if (shares >= 1.0) {
                        ibPlayer.addPortofolio(t.getName(), shares);
                        remainingFloat[tIdx] -= shares;
                        cashRemaining += (perTickerBudget - shares * price);
                    }
                    else {
                        cashRemaining += perTickerBudget;
                    }
                }
                ibPlayer.setCapital(cashRemaining);
            }

            this->m_playerV.push_back(std::move(ibPlayer));
        }
        else {
            // Standard retail / algorithmic players (Behaviors 1 through 4)
            double totalWealth = static_cast<double>(r_retailWealth(re));
            double equityBudget = (numTickers > 0) ? (totalWealth * distEquityRatio(re)) : 0.0;
            double cashRemaining = totalWealth - equityBudget;

            Player newPlayer(playerName, cashRemaining);
            newPlayer.setBehaviour(r_behavior(re));

            // Diversify Day-0 equity across up to 8 distinct tickers (~50/50 cash-to-equity balance)
            if (numTickers > 0) {
                const size_t numPositions = std::min<size_t>(8, numTickers);
                size_t picked[8];
                size_t pickedCount = 0;

                while (pickedCount < numPositions) {
                    size_t candidate = distTick(re);
                    bool duplicate = false;
                    for (size_t k = 0; k < pickedCount; ++k) {
                        if (picked[k] == candidate) {
                            duplicate = true;
                            break;
                        }
                    }
                    if (!duplicate) {
                        picked[pickedCount++] = candidate;
                    }
                }

                double perSlotBudget = equityBudget / static_cast<double>(numPositions);
                for (size_t k = 0; k < numPositions; ++k) {
                    const auto& t = this->m_tickerV[picked[k]];
                    double price = t.getPrice();
                    double shares = (price > 0.0) ? std::floor(perSlotBudget / price) : 0.0;
                    shares = std::min(shares, remainingFloat[picked[k]]);
                    if (shares >= 1.0) {
                        newPlayer.addPortofolio(t.getName(), shares);
                        remainingFloat[picked[k]] -= shares;
                        cashRemaining += (perSlotBudget - shares * price);
                    }
                    else {
                        cashRemaining += perSlotBudget;
                    }
                }
                newPlayer.setCapital(cashRemaining);
            }

            this->m_playerV.push_back(std::move(newPlayer));
        }
    }
}

void Market::distributeDividends() {
    constexpr double quarterlyYield = 0.005; // 0.5% per quarter (~2.0% annualized on intrinsicValue)

    for (auto& player : this->m_playerV) {
        if (player.isBankrupt()) continue;

        double totalDividendCash = 0.0;
        for (const auto& holding : player.getPortfolio()) {
            if (holding.second == 0.0) continue;

            auto idxIt = this->m_tickerIndex.find(holding.first);
            if (idxIt != this->m_tickerIndex.end()) {
                double divPerShare = this->m_tickerV[idxIt->second].getIntrinsicValue() * quarterlyYield;
                // Longs (> 0) receive cash dividends; shorts (< 0) pay dividend in lieu
                totalDividendCash += holding.second * divPerShare;
            }
        }

        if (totalDividendCash != 0.0) {
            player.setCapital(player.getCapital() + totalDividendCash);
        }
    }
}

void Market::updateMarket() {
    // 1. Distribute quarterly fundamental dividends (Days 90, 180, 270, 360)
    if (date > 0 && date % 90 == 0) {
        this->distributeDividends();
    }

    // 2. Trigger preventative margin calls before placing orders
    constexpr size_t playersPerBlock = 256;
    parallelBlocks(m_playerV.size(), playersPerBlock, [this](size_t, size_t begin, size_t end) {
        for (size_t i = begin; i < end; ++i) {
            m_playerV[i].checkAndHandleMarginCall(m_tickerV, date, &m_tickerIndex);
        }
    });

    // 3. Exogenous fundamental drift/events, order placement, and matching
    MarketEvent::processEvents(this->m_tickerV, date);
    this->placeOrders();
    this->m_mechanics.processBook(this->m_tickerV, this->m_playerV, date, &this->m_tickerIndex);

    // 4. Declare bankruptcy for anyone still insolvent AFTER settlement
    std::vector<char> insolvent(m_playerV.size(), 0);
    parallelBlocks(m_playerV.size(), playersPerBlock, [&](size_t, size_t begin, size_t end) {
        for (size_t i = begin; i < end; ++i) {
            insolvent[i] = m_playerV[i].isInsolvent(m_tickerV, &m_tickerIndex) ? 1 : 0;
        }
    });
    for (size_t i = 0; i < m_playerV.size(); ++i) {
        if (insolvent[i]) m_playerV[i].declareBankruptcy(m_clearingLedger);
    }

    ++date;
    this->recordMarket();
    this->updateIndeces();
}

void Market::fulfillOrders() {
    for (auto& p : this->m_playerV) {
        auto buyOrders = p.getBuyOrders(); // Local mutable copy
        for (auto& o : buyOrders) {
            for (auto& t : this->m_tickerV) {
                if (t.getName().compare(o.first) == 0) {
                    long long STB = static_cast<long long>(std::floor(o.second.first / t.getPrice()));
                    bool buyingMaxStock = (STB >= (t.getVolume() / 5));
                    if (buyingMaxStock) {
                        STB = t.getVolume() / 3;
                        p.setCapital(p.getCapital() + (o.second.first - static_cast<double>(STB) * t.getPrice()));
                        o.second.first = static_cast<double>(STB) * t.getPrice();
                    }
                    p.addPortofolio(o.first, static_cast<double>(STB));
                    double diff = o.second.first - static_cast<double>(STB) * t.getPrice();
                    p.setCapital(p.getCapital() + diff);
                    p.deleteBuyOrder(o.first);
                    t.setPrice((static_cast<double>(t.getCapitalization()) + static_cast<double>(STB) * t.getPrice()) / static_cast<double>(t.getVolume()));
                }
            }
        }
    }
}

void Market::updateRnnForecasts() {
    const size_t numTickers = m_tickerV.size();
    constexpr size_t window = RNNAnalyzer::kInputWindow;

    for (size_t t = 0; t < numTickers; ++t) {
        const double price = m_tickerV[t].getPrice();
        m_rnnPriceRing[t * window + m_rnnRingHead] = (price > 0.0) ? price : 0.01;
    }
    if (++m_rnnRingHead == window) m_rnnRingHead = 0;
    if (m_rnnRingCount < window) ++m_rnnRingCount;

    if (m_rnnModels.empty() || m_rnnRingCount < 5) return;

    // Traders with the same model see the same prices, so each model forecasts each ticker once per day
    const size_t newestPos = (m_rnnRingHead + window - 1) % window;
    const size_t oldestPos = (m_rnnRingCount == window) ? m_rnnRingHead : 0;
    m_rnnForecasts.resize(m_rnnModels.size() * numTickers);

    constexpr size_t tickersPerBlock = 64;
    parallelBlocks(numTickers, tickersPerBlock, [&](size_t, size_t begin, size_t end) {
        for (size_t t = begin; t < end; ++t) {
            const double* prices = &m_rnnPriceRing[t * window];
            for (size_t m = 0; m < m_rnnModels.size(); ++m) {
                const double predicted = m_rnnModels[m]->predictLastRing(prices, window, oldestPos, m_rnnRingCount);
                m_rnnForecasts[m * numTickers + t] = predicted / prices[newestPos];
            }
        }
    });
}

void Market::placeOrders() {
    this->updateRnnForecasts();
    const double* rnnForecasts = m_rnnForecasts.empty() ? nullptr : m_rnnForecasts.data();

    struct PendingOrder {
        size_t tickerIdx;
        double price;
        long long qty;
        bool isBuy;
        size_t playerIdx;
        unsigned int expiryDay;
    };

    // Orders are collected per block and merged in block order, so the book sequence follows player order
    constexpr size_t playersPerBlock = 64;
    const size_t totalPlayers = m_playerV.size();
    std::vector<std::vector<PendingOrder>> blockOrders((totalPlayers + playersPerBlock - 1) / playersPerBlock);

    parallelBlocks(totalPlayers, playersPerBlock, [&](size_t block, size_t startIdx, size_t endIdx) {
        auto& localOrders = blockOrders[block];
        std::uniform_real_distribution<double> priceVariance(-0.03, 0.03);
        localOrders.reserve(endIdx - startIdx);

        for (size_t j = startIdx; j < endIdx; ++j) {
            auto& p = m_playerV[j];
            auto& re = p.rng();
            p.makeDecision(this->m_tickerV, date, &this->m_tickerIndex, rnnForecasts);
            const bool isFundamentalTrader = (p.getBehaviour() == 3 || p.getBehaviour() == 5);

            const auto& buyOrders = p.getBuyOrders();
            for (const auto& ord : buyOrders) {
                auto idxIt = m_tickerIndex.find(ord.first);
                if (idxIt != m_tickerIndex.end()) {
                    const auto& t = m_tickerV[idxIt->second];
                    double basePrice = t.getPrice();
                    if (basePrice > 0.0) {
                        unsigned int expiryDay = static_cast<unsigned int>(std::max(0, ord.second.second));
                        bool isMarginCall = (expiryDay <= date);
                        bool isCoveringShort = (p.getShares(ord.first) < 0.0);

                        double targetPrice = isMarginCall
                            ? basePrice * 1.03
                            : basePrice * (1.0 + priceVariance(re));

                        // Fundamental long buys cap at 1.00x intrinsicValue
                        if (!isMarginCall && !isCoveringShort && isFundamentalTrader) {
                            targetPrice = std::min(targetPrice, t.getIntrinsicValue());
                        }
                        targetPrice = std::max(0.01, targetPrice);

                        // A forced cover closes the actual short; its dollar amount was priced
                        // before today's market events and would buy the wrong share count
                        double quantity = isMarginCall
                            ? std::ceil(-p.getShares(ord.first))
                            : ord.second.first / targetPrice;
                        if (quantity >= 1.0) {
                            localOrders.push_back({ idxIt->second, targetPrice,
                                                    static_cast<long long>(quantity), true, j, expiryDay });
                        }
                    }
                }
            }

            const auto& sellOrders = p.getSellOrders();
            for (const auto& ord : sellOrders) {
                auto idxIt = m_tickerIndex.find(ord.first);
                if (idxIt != m_tickerIndex.end()) {
                    const auto& t = m_tickerV[idxIt->second];
                    double basePrice = t.getPrice();
                    if (basePrice > 0.0) {
                        unsigned int expiryDay = static_cast<unsigned int>(std::max(0, ord.second.second));
                        bool isMarginCall = (expiryDay <= date);

                        double targetPrice = isMarginCall
                            ? basePrice * 0.97
                            : basePrice * (1.0 + priceVariance(re));

                        // Fundamental traders keep asks anchored above intrinsic value
                        if (!isMarginCall && isFundamentalTrader) {
                            targetPrice = std::max(targetPrice, t.getIntrinsicValue() * 1.02);
                        }
                        targetPrice = std::max(0.01, targetPrice);

                        if (ord.second.first >= 1.0) {
                            localOrders.push_back({ idxIt->second, targetPrice,
                                                    static_cast<long long>(ord.second.first), false, j, expiryDay });
                        }
                    }
                }
            }

            p.deleteBuyOrder("*");
            p.deleteSellOrder("*");
        }
    });

    // Single-threaded lock-free merge into order books
    for (const auto& batch : blockOrders) {
        for (const auto& o : batch) {
            this->m_mechanics.addOrder(o.tickerIdx, o.price, o.qty, o.isBuy, o.playerIdx, o.expiryDay);
        }
    }
}

void Market::recordMarket() {
    ++m_priceCount;
    const double invN = 1.0 / static_cast<double>(m_priceCount);

    for (size_t i = 0; i < this->m_tickerV.size(); ++i) {
        double price = this->m_tickerV[i].getPrice();
        this->m_priceHistory[this->m_tickerV[i].getName()].push_back(price);

        // Incremental Welford update for O(1) daily volatility
        double delta = price - m_priceMean[i];
        m_priceMean[i] += delta * invN;
        double delta2 = price - m_priceMean[i];
        m_priceM2[i] += delta * delta2;
    }
}

unsigned int Market::getDate() {
    return this->date;
}

double getStdDev(const std::vector<double>& in) {
    if (in.empty()) return 0.0;
    double n = static_cast<double>(in.size());
    double sumV = 0.;
    for (double val : in) {
        sumV += val;
    }
    double miu = sumV / n;
    sumV = 0.;
    for (double val : in) {
        sumV += std::pow(val - miu, 2.);
    }
    return std::sqrt(sumV / n);
}

void Market::updateIndeces() {
    if (this->m_tickerV.empty()) return;

    int perc = static_cast<int>(std::ceil(static_cast<double>(this->m_tickerV.size()) / 100.));
    if (perc <= 0) perc = 1;
    if (static_cast<size_t>(perc) > this->m_tickerV.size()) {
        perc = static_cast<int>(this->m_tickerV.size());
    }

    // 1. Mean price of top 1% tickers by capitalization (without reordering m_tickerV)
    std::vector<std::pair<long long, double>> capAndPrice;
    capAndPrice.reserve(this->m_tickerV.size());
    for (const auto& t : this->m_tickerV) {
        capAndPrice.emplace_back(t.getCapitalization(), t.getPrice());
    }
    std::nth_element(capAndPrice.begin(), capAndPrice.begin() + perc, capAndPrice.end(),
        [](const auto& a, const auto& b) { return a.first > b.first; });

    double sumPrices = 0.;
    for (int i = 0; i < perc; ++i) {
        sumPrices += capAndPrice[i].second;
    }
    this->m_percCap.push_back(sumPrices / static_cast<double>(perc));

    // 2. Mean price of top 1% tickers by price (without reordering m_tickerV)
    std::vector<double> currentPrices;
    currentPrices.reserve(this->m_tickerV.size());
    for (const auto& t : this->m_tickerV) {
        currentPrices.push_back(t.getPrice());
    }
    std::nth_element(currentPrices.begin(), currentPrices.begin() + perc, currentPrices.end(),
        [](double a, double b) { return a > b; });

    sumPrices = 0.;
    for (int i = 0; i < perc; ++i) {
        sumPrices += currentPrices[i];
    }
    this->m_percPrice.push_back(sumPrices / static_cast<double>(perc));

    // 3. Volatility (O(N) using Welford accumulators instead of O(N * D))
    double sumStdDev = 0.0;
    if (m_priceCount > 0 && !m_tickerV.empty()) {
        const double invN = 1.0 / static_cast<double>(m_priceCount);
        for (size_t i = 0; i < m_tickerV.size(); ++i) {
            sumStdDev += std::sqrt(m_priceM2[i] * invN);
        }
        this->m_volatility.push_back(sumStdDev / static_cast<double>(m_tickerV.size()));
    }

    // 4. Coherence
    std::vector<double> caps;
    caps.reserve(this->m_tickerV.size());
    for (const auto& t : this->m_tickerV) {
        caps.push_back(static_cast<double>(t.getCapitalization()));
    }
    this->m_coherence.push_back(getStdDev(caps));
}

const std::vector<Player>& Market::getPlayers() const {
    return this->m_playerV;
}

const std::vector<Ticker>& Market::getTickers() const {
    return this->m_tickerV;
}

const std::map<std::string, double>& Market::getClearingLedger() const {
    return this->m_clearingLedger;
}

std::vector<double> Market::getVolatility() {
    return this->m_volatility;
}

std::vector<double> Market::getCoherence() {
    return this->m_coherence;
}

std::vector<double> Market::getpercPrice() {
    return this->m_percPrice;
}

std::vector<double> Market::getpercCap() {
    return this->m_percCap;
}

void Market::readMarket(Player p) {

}

std::vector<double> Market::getTickerPriceHisto(std::string t) {
    return this->m_priceHistory[t];
}

void Market::initFastLookups() {
    m_tickerIndex.clear();
    m_tickerIndex.reserve(m_tickerV.size());
    for (size_t i = 0; i < m_tickerV.size(); ++i) {
        m_tickerIndex[m_tickerV[i].getName()] = i;
    }
    m_mechanics.initBooks(m_tickerV.size());
    m_priceMean.assign(m_tickerV.size(), 0.0);
    m_priceM2.assign(m_tickerV.size(), 0.0);
    m_priceCount = 0;
    m_rnnPriceRing.assign(m_tickerV.size() * RNNAnalyzer::kInputWindow, 0.0);
    m_rnnRingHead = 0;
    m_rnnRingCount = 0;
    m_rnnForecasts.clear();
    date = 0; // Each market starts its own calendar
    for (size_t i = 0; i < m_playerV.size(); ++i) {
        m_playerV[i].setRng(SimRandom::stream(SimRandom::kPlayerStreamBase + i));
    }
}

void Market::setRnnModels(const std::vector<std::shared_ptr<const RNNAnalyzer>>& models) {
    if (models.empty()) return;
    m_rnnModels = models;
    for (size_t i = 0; i < m_playerV.size(); ++i) {
        if (m_playerV[i].getBehaviour() == 4) {
            m_playerV[i].setRnnModelIndex(static_cast<int>(i % models.size()));
        }
    }
}