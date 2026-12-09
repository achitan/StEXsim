#pragma once

#include <string>
#include <vector>
#include <unordered_map>
#include <algorithm>
#include "Ticker.h"
#include "Player.h"

struct Order {
    int orderId;
    size_t playerIdx;
    double price;
    long long quantity;
    bool isBuy;
    unsigned int expiryDay;
};

// Highest price first; earlier orderId breaks ties (price-time priority)
struct CompareBids {
    bool operator()(const Order& a, const Order& b) const {
        if (a.price != b.price) return a.price < b.price;
        return a.orderId > b.orderId;
    }
};

// Lowest price first; earlier orderId breaks ties (price-time priority)
struct CompareAsks {
    bool operator()(const Order& a, const Order& b) const {
        if (a.price != b.price) return a.price > b.price;
        return a.orderId > b.orderId;
    }
};

class MarketMechanics {
private:
    long long m_marketPace;
    std::vector<std::vector<Order>> m_bidBooks;
    std::vector<std::vector<Order>> m_askBooks;
    int m_nextOrderId;
    size_t m_rotationOffset;

    void purgeExpiredAndBankrupt(size_t tIdx, const std::vector<Player>& players, unsigned int currentDay);

public:
    MarketMechanics(long long marketPace);

    void initBooks(size_t numTickers);
    void setMarketPace(long long pace);
    long long getMarketPace() const;

    void addOrder(size_t tickerIdx, double price, long long quantity, bool isBuy,
        size_t playerIdx, unsigned int expiryDay);
    void processBook(std::vector<Ticker>& tickers, std::vector<Player>& players, unsigned int currentDay,
        const std::unordered_map<std::string, size_t>* tickerIndex = nullptr);
};