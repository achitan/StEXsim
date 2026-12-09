#pragma once

#include <string>

class Ticker {
private:
    std::string m_name;
    long long m_volume;             // Shares outstanding (fixed by trading)
    double m_price;
    double m_intrinsicValue;

public:
    Ticker(std::string name, long long volume, double price, double intrinsicValue);

    const std::string& getName() const;
    long long getVolume() const;
    double getPrice() const;
    long long getCapitalization() const;

    double getIntrinsicValue() const;
    double getValuationRatio() const;

    void setPrice(double price);
    void driftIntrinsicValue(double factor);
};