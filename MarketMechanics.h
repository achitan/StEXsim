#pragma once

#include <string>
#include <vector>
#include <queue>
#include "Ticker.h"
#include "Player.h"

struct Order {
    int orderId;
    size_t playerIdx;
    double price;
    long long quantity;
    bool isBuy;
};

struct CompareBids {
    bool operator()(const Order& a, const Order& b) const {
        return a.price < b.price;
    }
};

struct CompareAsks {
    bool operator()(const Order& a, const Order& b) const {
        return a.price > b.price;
    }
};

class MarketMechanics {
private:
    long long m_marketPace;
    std::vector<std::priority_queue<Order, std::vector<Order>, CompareBids>> m_bidBooks;
    std::vector<std::priority_queue<Order, std::vector<Order>, CompareAsks>> m_askBooks;
    int m_nextOrderId;

public:
    MarketMechanics(long long marketPace);

    void initBooks(size_t numTickers);
    void setMarketPace(long long pace);
    long long getMarketPace() const;

    void addOrder(size_t tickerIdx, double price, long long quantity, bool isBuy, size_t playerIdx);
    void processBook(std::vector<Ticker>& tickers, std::vector<Player>& players);
};