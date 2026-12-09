#include "TechnicalAnalyzer.h"

std::vector<double> TechnicalAnalyzer::calculateSMA(const std::vector<double>& prices, int period) {
    std::vector<double> sma;
    if (prices.size() < period) return sma;

    for (size_t i = 0; i < prices.size(); ++i) {
        if (i < period - 1) {
            sma.push_back(0.0f); // Not enough data points yet
        }
        else {
            double sum = 0.0f;
            for (int j = 0; j < period; ++j) {
                sum += prices[i - j];
            }
            sma.push_back(sum / period);
        }
    }
    return sma;
}

BollingerBands TechnicalAnalyzer::calculateBollingerBands(const std::vector<double>& prices, int period, double multiplier) {
    BollingerBands bands;
    std::vector<double> sma = calculateSMA(prices, period);

    for (size_t i = 0; i < prices.size(); ++i) {
        if (i < period - 1 || prices.empty()) {
            // Use the first valid price instead of 0.0 to prevent breaking chart scaling
            double fallback = prices.empty() ? 0.0 : prices[0];
            bands.upperBand.push_back(fallback);
            bands.middleBand.push_back(fallback);
            bands.lowerBand.push_back(fallback);
        }
        else {
            double mean = sma[i];
            bands.middleBand.push_back(mean);
            double varianceSum = 0.0;
            for (int j = 0; j < period; ++j) {
                varianceSum += std::pow(prices[i - j] - mean, 2);
            }
            double stDev = std::sqrt(varianceSum / period);
            bands.upperBand.push_back(mean + (multiplier * stDev));
            bands.lowerBand.push_back(mean - (multiplier * stDev));
        }
    }
    return bands;
}