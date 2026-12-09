#include "MarketMechanics.h"
#include <algorithm>
#include <cmath>

MarketMechanics::MarketMechanics(long long marketPace)
    : m_marketPace(marketPace), m_nextOrderId(1), m_rotationOffset(0) {}

void MarketMechanics::initBooks(size_t numTickers) {
    m_bidBooks.assign(numTickers, {});
    m_askBooks.assign(numTickers, {});
    m_rotationOffset = 0;
}

void MarketMechanics::setMarketPace(long long pace) {
    this->m_marketPace = pace;
}

long long MarketMechanics::getMarketPace() const {
    return this->m_marketPace;
}

void MarketMechanics::addOrder(size_t tickerIdx, double price, long long quantity, bool isBuy,
    size_t playerIdx, unsigned int expiryDay) {
    if (tickerIdx >= m_bidBooks.size() || quantity <= 0 || price <= 0.0) return;

    Order ord{ m_nextOrderId++, playerIdx, price, quantity, isBuy, expiryDay };
    if (isBuy) {
        auto& bids = m_bidBooks[tickerIdx];
        bids.push_back(ord);
        std::push_heap(bids.begin(), bids.end(), CompareBids{});
    }
    else {
        auto& asks = m_askBooks[tickerIdx];
        asks.push_back(ord);
        std::push_heap(asks.begin(), asks.end(), CompareAsks{});
    }
}

void MarketMechanics::purgeExpiredAndBankrupt(size_t tIdx, const std::vector<Player>& players, unsigned int currentDay) {
    auto& bids = m_bidBooks[tIdx];
    if (!bids.empty()) {
        size_t removed = std::erase_if(bids, [&](const Order& o) {
            return o.expiryDay < currentDay || players[o.playerIdx].isBankrupt();
            });
        if (removed > 0 && !bids.empty()) {
            std::make_heap(bids.begin(), bids.end(), CompareBids{});
        }
    }

    auto& asks = m_askBooks[tIdx];
    if (!asks.empty()) {
        size_t removed = std::erase_if(asks, [&](const Order& o) {
            return o.expiryDay < currentDay || players[o.playerIdx].isBankrupt();
            });
        if (removed > 0 && !asks.empty()) {
            std::make_heap(asks.begin(), asks.end(), CompareAsks{});
        }
    }
}

void MarketMechanics::processBook(std::vector<Ticker>& tickers, std::vector<Player>& players, unsigned int currentDay,
    const std::unordered_map<std::string, size_t>* tickerIndex) {
    const size_t numTickers = std::min(tickers.size(), m_bidBooks.size());
    if (numTickers == 0) return;

    // 1. Strip expired and bankrupt-player orders across all books once per day
    for (size_t tIdx = 0; tIdx < numTickers; ++tIdx) {
        purgeExpiredAndBankrupt(tIdx, players, currentDay);
    }

    long long processedTransactions = 0;
    constexpr int maxMatchesPerTickerPerPass = 4;
    constexpr double feeRate = 0.0005; // 0.05% (5 bps) transaction fee per side
    size_t lastVisited = m_rotationOffset % numTickers;

    // 2. Rotating round-robin passes distribute liquidity across all tickers evenly
    while (processedTransactions < m_marketPace) {
        bool anyMatchInPass = false;

        for (size_t step = 0; step < numTickers && processedTransactions < m_marketPace; ++step) {
            size_t tIdx = (m_rotationOffset + step) % numTickers;
            lastVisited = tIdx;

            auto& bids = m_bidBooks[tIdx];
            auto& asks = m_askBooks[tIdx];
            if (bids.empty() || asks.empty()) continue;

            auto& ticker = tickers[tIdx];
            const std::string& tName = ticker.getName();
            int tickerMatches = 0;

            while (processedTransactions < m_marketPace &&
                tickerMatches < maxMatchesPerTickerPerPass &&
                !bids.empty() && !asks.empty()) {

                const Order& topBid = bids.front();
                const Order& topAsk = asks.front();

                if (players[topBid.playerIdx].isBankrupt()) {
                    std::pop_heap(bids.begin(), bids.end(), CompareBids{});
                    bids.pop_back();
                    continue;
                }
                if (players[topAsk.playerIdx].isBankrupt()) {
                    std::pop_heap(asks.begin(), asks.end(), CompareAsks{});
                    asks.pop_back();
                    continue;
                }

                if (topBid.price < topAsk.price) {
                    break;
                }

                // Prevent wash/self-trading
                if (topBid.playerIdx == topAsk.playerIdx) {
                    std::pop_heap(bids.begin(), bids.end(), CompareBids{});
                    bids.pop_back();
                    continue;
                }

                Order bestBid = topBid;
                Order bestAsk = topAsk;

                // Symmetric midpoint clearing eliminates ask-side downward drift while respecting both limit prices
                double executionPrice = 0.5 * (bestBid.price + bestAsk.price);
                if (executionPrice <= 0.0) {
                    std::pop_heap(asks.begin(), asks.end(), CompareAsks{});
                    asks.pop_back();
                    continue;
                }

                Player& buyer = players[bestBid.playerIdx];
                Player& seller = players[bestAsk.playerIdx];

                // Pre-trade buyer affordability guard (including transaction fee):
                // Long purchases cannot draw cash below 0; only the short-covering portion is exempt.
                double buyerShares = buyer.getShares(tName);
                long long coverQty = (buyerShares < 0.0)
                    ? static_cast<long long>(std::ceil(-buyerShares))
                    : 0;
                long long maxBuyQty = bestBid.quantity;
                if (maxBuyQty > coverQty) {
                    double unitCostWithFee = executionPrice * (1.0 + feeRate);
                    double cashAfterCover = buyer.getCapital() - static_cast<double>(coverQty) * unitCostWithFee;
                    long long affordableLong = (cashAfterCover > 0.0)
                        ? static_cast<long long>(std::floor(cashAfterCover / unitCostWithFee))
                        : 0;
                    long long allowedBuy = coverQty + affordableLong;
                    if (allowedBuy <= 0) {
                        std::pop_heap(bids.begin(), bids.end(), CompareBids{});
                        bids.pop_back();
                        continue;
                    }
                    if (allowedBuy < maxBuyQty) {
                        maxBuyQty = allowedBuy;
                    }
                }

                // Pre-trade seller inventory / margin guard:
                // Long-only typologies (2: Momentum, 5: Investment Bank) cannot sell more than owned.
                // Short-capable typologies (1: Noise, 3: Value, 4: RNN) need net worth of at least 50% of their
                // total short exposure after the trade, so short proceeds add no extra shorting power.
                double sellerShares = seller.getShares(tName);
                long long ownedWhole = (sellerShares > 0.0)
                    ? static_cast<long long>(std::floor(sellerShares))
                    : 0;
                long long maxSellQty = bestAsk.quantity;

                int sellerBehav = seller.getBehaviour();
                bool canShort = (sellerBehav == 1 || sellerBehav == 3 || sellerBehav == 4);

                if (!canShort) {
                    if (ownedWhole <= 0) {
                        std::pop_heap(asks.begin(), asks.end(), CompareAsks{});
                        asks.pop_back();
                        continue;
                    }
                    if (ownedWhole < maxSellQty) {
                        maxSellQty = ownedWhole;
                    }
                }
                else if (maxSellQty > ownedWhole) {
                    constexpr double initialMargin = 0.5;
                    double shortHeadroom = seller.calculateNetWorth(tickers, tickerIndex) / initialMargin
                        - seller.calculateShortExposure(tickers, tickerIndex);
                    long long maxShortAffordable = (shortHeadroom > 0.0)
                        ? static_cast<long long>(std::floor(shortHeadroom / executionPrice))
                        : 0;
                    long long maxAllowedSell = ownedWhole + maxShortAffordable;
                    if (maxAllowedSell <= 0) {
                        std::pop_heap(asks.begin(), asks.end(), CompareAsks{});
                        asks.pop_back();
                        continue;
                    }
                    if (maxAllowedSell < maxSellQty) {
                        maxSellQty = maxAllowedSell;
                    }
                }

                std::pop_heap(bids.begin(), bids.end(), CompareBids{});
                bids.pop_back();
                std::pop_heap(asks.begin(), asks.end(), CompareAsks{});
                asks.pop_back();

                long long tradeQty = std::min(maxBuyQty, maxSellQty);
                double grossValue = static_cast<double>(tradeQty) * executionPrice;
                double buyerCost = grossValue * (1.0 + feeRate);
                double sellerProceeds = grossValue * (1.0 - feeRate);
                double qtyDouble = static_cast<double>(tradeQty);

                ticker.emitVolume(tradeQty, executionPrice);
                ticker.setPrice(executionPrice);

                buyer.setCapital(buyer.getCapital() - buyerCost);
                buyer.addPortofolio(tName, qtyDouble);

                seller.setCapital(seller.getCapital() + sellerProceeds);
                seller.addPortofolio(tName, -qtyDouble);

                processedTransactions++;
                tickerMatches++;
                anyMatchInPass = true;

                // Re-queue only the affordable/permitted unfilled remainder
                long long remainingBid = maxBuyQty - tradeQty;
                if (remainingBid > 0) {
                    bestBid.quantity = remainingBid;
                    bids.push_back(bestBid);
                    std::push_heap(bids.begin(), bids.end(), CompareBids{});
                }

                long long remainingAsk = maxSellQty - tradeQty;
                if (remainingAsk > 0) {
                    bestAsk.quantity = remainingAsk;
                    asks.push_back(bestAsk);
                    std::push_heap(asks.begin(), asks.end(), CompareAsks{});
                }
            }
        }

        if (!anyMatchInPass) break;
    }

    m_rotationOffset = (lastVisited + 1) % numTickers;
}