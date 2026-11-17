#pragma once

#include <vector>
#include <cmath>
#include <numeric>
#include <algorithm>
#include <random>

struct BollingerBands {
    std::vector<double> upperBand;
    std::vector<double> middleBand;
    std::vector<double> lowerBand;
};

class TechnicalAnalyzer {
public:
    static std::vector<double> calculateSMA(const std::vector<double>& prices, int period);

    static std::vector<double> calculateEMA(const std::vector<double>& prices, int period);

    static std::vector<double> calculateRSI(const std::vector<double>& prices, int period = 14);

    static std::pair<std::vector<double>, std::vector<double>> calculateMACD(
        const std::vector<double>& prices,
        int fastPeriod = 12,
        int slowPeriod = 26,
        int signalPeriod = 9
    );

    static BollingerBands calculateBollingerBands(const std::vector<double>& prices, int period = 20, double multiplier = 2.0f);
};

class RNNAnalyzer {
private:
    int m_inputSize;
    int m_hiddenSize;
    std::vector<std::vector<float>> m_Wxh; // Input to hidden weights
    std::vector<std::vector<float>> m_Whh; // Hidden to hidden weights
    std::vector<float> m_Why;             // Hidden to output weights
    std::vector<float> m_bh;              // Hidden bias
    float m_by;                           // Output bias

    float activationTanh(float x) const {
        return std::tanh(x);
    }

public:
    RNNAnalyzer(int inputSize = 1, int hiddenSize = 8)
        : m_inputSize(inputSize), m_hiddenSize(hiddenSize), m_by(0.0f) {

        std::random_device rd;
        std::mt19937 rng(rd()); // Unique weights per player's RNN instance
        std::uniform_real_distribution<float> dist(-0.5f, 0.5f);

        m_Wxh.resize(m_hiddenSize, std::vector<float>(m_inputSize));
        for (auto& row : m_Wxh)
            for (auto& w : row) w = dist(rng);

        m_Whh.resize(m_hiddenSize, std::vector<float>(m_hiddenSize));
        for (auto& row : m_Whh)
            for (auto& w : row) w = dist(rng);

        m_Why.resize(m_hiddenSize);
        for (auto& w : m_Why) w = dist(rng);

        m_bh.resize(m_hiddenSize, 0.0f);
    }

    std::vector<double> predictTrajectory(const std::vector<double>& prices) {
        std::vector<double> predictions;
        if (prices.empty()) return predictions;

        std::vector<float> h(m_hiddenSize, 0.0f);

        for (size_t i = 0; i < prices.size(); ++i) {
            // Compute relative return so tanh doesn't saturate to a constant sign
            float ret = 0.0f;
            if (i > 0 && prices[i - 1] > 0.0) {
                ret = static_cast<float>((prices[i] - prices[i - 1]) / prices[i - 1]);
            }

            std::vector<float> next_h(m_hiddenSize, 0.0f);
            for (int j = 0; j < m_hiddenSize; ++j) {
                float sum = m_bh[j] + (m_Wxh[j][0] * (ret * 10.0f));
                for (int k = 0; k < m_hiddenSize; ++k) {
                    sum += m_Whh[j][k] * h[k];
                }
                next_h[j] = activationTanh(sum);
            }
            h = next_h;

            float y_pred = m_by;
            for (int j = 0; j < m_hiddenSize; ++j) {
                y_pred += m_Why[j] * h[j];
            }

            // Combine learned hidden state signal with recent price momentum
            double trendSignal = (y_pred * 0.05) + (ret * 0.5);
            predictions.push_back(prices[i] * (1.0 + trendSignal));
        }
        return predictions;
    }
};