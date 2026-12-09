#pragma once

#include <string>

class Ticker {
private:
    std::string m_name;
    long long m_volume;             // Shares outstanding (fixed by trading)
    long long m_tradedVolume = 0;   // Cumulative shares traded
    double m_price;
    double m_intrinsicValue;

public:
    Ticker();
    Ticker(std::string name, long long volume, double price, double intrinsicValue = -1.0);

    const std::string& getName() const;
    long long getVolume() const;
    long long getTradedVolume() const;
    double getPrice() const;
    long long getCapitalization() const;

    double getIntrinsicValue() const;
    double getValuationRatio() const;

    void setPrice(double price);
    void setIntrinsicValue(double value);
    void driftIntrinsicValue(double factor);
    void emitVolume(long long quantity, double executionPrice);
};