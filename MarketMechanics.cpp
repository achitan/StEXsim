#include "MarketMechanics.h"
#include <algorithm>

MarketMechanics::MarketMechanics(long long marketPace)
    : m_marketPace(marketPace), m_nextOrderId(1) {}

void MarketMechanics::initBooks(size_t numTickers) {
    m_bidBooks.assign(numTickers, {});
    m_askBooks.assign(numTickers, {});
}

void MarketMechanics::setMarketPace(long long pace) {
    this->m_marketPace = pace;
}

long long MarketMechanics::getMarketPace() const {
    return this->m_marketPace;
}

void MarketMechanics::addOrder(size_t tickerIdx, double price, long long quantity, bool isBuy, size_t playerIdx) {
    if (tickerIdx >= m_bidBooks.size() || quantity <= 0) return;
    Order ord{ m_nextOrderId++, playerIdx, price, quantity, isBuy };
    if (isBuy) m_bidBooks[tickerIdx].push(ord);
    else m_askBooks[tickerIdx].push(ord);
}

void MarketMechanics::processBook(std::vector<Ticker>& tickers, std::vector<Player>& players) {
    long long processedTransactions = 0;
    const size_t numTickers = std::min(tickers.size(), m_bidBooks.size());

    for (size_t tIdx = 0; tIdx < numTickers; ++tIdx) {
        auto& bids = m_bidBooks[tIdx];
        auto& asks = m_askBooks[tIdx];
        if (bids.empty() || asks.empty()) continue;

        auto& ticker = tickers[tIdx];
        const std::string& tName = ticker.getName();

        while (processedTransactions < m_marketPace && !bids.empty() && !asks.empty()) {
            Order bestBid = bids.top();
            Order bestAsk = asks.top();

            if (bestBid.price >= bestAsk.price) {
                bids.pop();
                asks.pop();

                long long tradeQty = std::min(bestBid.quantity, bestAsk.quantity);
                double executionPrice = bestAsk.price;

                ticker.emitVolume(tradeQty, executionPrice);
                ticker.setPrice(executionPrice);

                double totalCost = static_cast<double>(tradeQty) * executionPrice;

                Player& buyer = players[bestBid.playerIdx];
                buyer.setCapital(buyer.getCapital() - totalCost);
                buyer.addPortofolio(tName, static_cast<double>(tradeQty));

                Player& seller = players[bestAsk.playerIdx];
                seller.setCapital(seller.getCapital() + totalCost);
                seller.addPortofolio(tName, -static_cast<double>(tradeQty));

                processedTransactions++;

                if (bestBid.quantity > tradeQty) {
                    bestBid.quantity -= tradeQty;
                    bids.push(bestBid);
                }
                if (bestAsk.quantity > tradeQty) {
                    bestAsk.quantity -= tradeQty;
                    asks.push(bestAsk);
                }
            }
            else {
                break;
            }
        }

        if (processedTransactions >= m_marketPace) break;
    }
}