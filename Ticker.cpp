#include "Ticker.h"
#include <algorithm>
#include <cmath>
#include <utility>

Ticker::Ticker(std::string name, long long volume, double price, double intrinsicValue)
    : m_name(std::move(name)),
    m_volume(std::max<long long>(0, volume)),
    m_price(std::max(0.01, price)),
    m_intrinsicValue(std::max(0.01, intrinsicValue)) {}

const std::string& Ticker::getName() const {
    return this->m_name;
}

long long Ticker::getVolume() const {
    return this->m_volume;
}

double Ticker::getPrice() const {
    return this->m_price;
}

long long Ticker::getCapitalization() const {
    return static_cast<long long>(std::llround(static_cast<double>(this->m_volume) * this->m_price));
}

double Ticker::getIntrinsicValue() const {
    return this->m_intrinsicValue;
}

double Ticker::getValuationRatio() const {
    return (this->m_intrinsicValue > 0.0) ? (this->m_price / this->m_intrinsicValue) : 1.0;
}

void Ticker::setPrice(double price) {
    this->m_price = std::max(0.01, price);
}

void Ticker::driftIntrinsicValue(double factor) {
    this->m_intrinsicValue = std::max(0.01, this->m_intrinsicValue * factor);
}