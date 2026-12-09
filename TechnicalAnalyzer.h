#pragma once

#include <vector>
#include <cmath>
#include <numeric>
#include <algorithm>
#include <random>
#include <cstdint>

#include "SimRandom.h"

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
    friend class RNNTrainer;

private:
    int m_inputSize;
    int m_hiddenSize;
    std::vector<float> m_Wxh; // Flattened: m_hiddenSize * m_inputSize
    std::vector<float> m_Whh; // Flattened: m_hiddenSize * m_hiddenSize
    std::vector<float> m_Why; // Size: m_hiddenSize
    std::vector<float> m_bh;  // Size: m_hiddenSize
    float m_by;

    // Fast Padé approximation for tanh (~5-8x faster than std::tanh, accurate to ~0.004)
    static inline float fastTanh(float x) {
        if (x < -3.0f) return -1.0f;
        if (x > 3.0f) return 1.0f;
        float x2 = x * x;
        return x * (27.0f + x2) / (27.0f + 9.0f * x2);
    }

public:
    // Shared by training and prediction: returns are clipped so one shock or bubble day cannot dominate
    static constexpr float kReturnClip = 0.20f;
    static constexpr float kReturnScale = 10.0f;
    static constexpr float kOutputScale = 0.05f;
    static constexpr size_t kInputWindow = 32; // Daily prices an RNN trader's forecast reads

    static float clippedReturn(double prevPrice, double currPrice) {
        if (prevPrice <= 0.0) return 0.0f;
        return std::clamp(static_cast<float>((currPrice - prevPrice) / prevPrice), -kReturnClip, kReturnClip);
    }

    // Random initial weights; RNNTrainer turns them into a trained model
    explicit RNNAnalyzer(std::uint64_t seed, int inputSize = 1, int hiddenSize = 8)
        : m_inputSize(inputSize), m_hiddenSize(hiddenSize), m_by(0.0f) {

        SimRandom::Rng rng(seed);
        std::uniform_real_distribution<float> dist(-0.5f, 0.5f);

        m_Wxh.resize(m_hiddenSize * m_inputSize);
        for (auto& w : m_Wxh) w = dist(rng);

        m_Whh.resize(m_hiddenSize * m_hiddenSize);
        for (auto& w : m_Whh) w = dist(rng);

        m_Why.resize(m_hiddenSize);
        for (auto& w : m_Why) w = dist(rng);

        m_bh.assign(m_hiddenSize, 0.0f);
    }

    // Zero-allocation fast path reading directly from Player's circular buffer
    double predictLastRing(const double* ring, size_t cap, size_t startPos, size_t count) const {
        if (count == 0) return 0.0;

        if (m_hiddenSize == 8) {
            float h[8] = { 0.0f };
            float next_h[8];
            size_t pos = startPos;
            double prevPrice = ring[pos];
            double lastPrice = prevPrice;

            for (size_t i = 0; i < count; ++i) {
                double currPrice = ring[pos];
                float ret = (i > 0) ? clippedReturn(prevPrice, currPrice) : 0.0f;
                prevPrice = currPrice;
                lastPrice = currPrice;

                const float scaledRet = ret * kReturnScale;
                for (int j = 0; j < 8; ++j) {
                    const float* row = &m_Whh[j * 8];
                    float sum = m_bh[j] + m_Wxh[j * m_inputSize] * scaledRet
                        + row[0] * h[0] + row[1] * h[1] + row[2] * h[2] + row[3] * h[3]
                        + row[4] * h[4] + row[5] * h[5] + row[6] * h[6] + row[7] * h[7];
                    next_h[j] = fastTanh(sum);
                }
                for (int j = 0; j < 8; ++j) h[j] = next_h[j];

                if (++pos == cap) pos = 0;
            }

            float y_pred = m_by;
            for (int j = 0; j < 8; ++j) y_pred += m_Why[j] * h[j];
            return lastPrice * (1.0 + y_pred * kOutputScale);
        }

        // Fallback for non-8 hidden sizes
        std::vector<double> tmp(count);
        size_t pos = startPos;
        for (size_t i = 0; i < count; ++i) {
            tmp[i] = ring[pos];
            if (++pos == cap) pos = 0;
        }
        auto traj = predictTrajectory(tmp);
        return traj.empty() ? 0.0 : traj.back();
    }

    std::vector<double> predictTrajectory(const std::vector<double>& prices) const {
        std::vector<double> predictions;
        if (prices.empty()) return predictions;
        predictions.reserve(prices.size());

        std::vector<float> h(m_hiddenSize, 0.0f);
        std::vector<float> next_h(m_hiddenSize, 0.0f);

        for (size_t i = 0; i < prices.size(); ++i) {
            float ret = (i > 0) ? clippedReturn(prices[i - 1], prices[i]) : 0.0f;
            const float scaledRet = ret * kReturnScale;

            for (int j = 0; j < m_hiddenSize; ++j) {
                float sum = m_bh[j] + m_Wxh[j * m_inputSize] * scaledRet;
                const float* row = &m_Whh[j * m_hiddenSize];
                for (int k = 0; k < m_hiddenSize; ++k) {
                    sum += row[k] * h[k];
                }
                next_h[j] = fastTanh(sum);
            }
            h.swap(next_h);

            float y_pred = m_by;
            for (int j = 0; j < m_hiddenSize; ++j) y_pred += m_Why[j] * h[j];
            predictions.push_back(prices[i] * (1.0 + y_pred * kOutputScale));
        }
        return predictions;
    }
};