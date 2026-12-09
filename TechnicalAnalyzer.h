#pragma once

#include <vector>
#include <cmath>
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

    static BollingerBands calculateBollingerBands(const std::vector<double>& prices, int period = 20, double multiplier = 2.0f);
};

class RNNAnalyzer {
    friend class RNNTrainer;

private:
    std::vector<float> m_Wxh; // Size: kHiddenSize
    std::vector<float> m_Whh; // Flattened: kHiddenSize * kHiddenSize
    std::vector<float> m_Why; // Size: kHiddenSize
    std::vector<float> m_bh;  // Size: kHiddenSize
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
    static constexpr int kHiddenSize = 8;

    static float clippedReturn(double prevPrice, double currPrice) {
        if (prevPrice <= 0.0) return 0.0f;
        return std::clamp(static_cast<float>((currPrice - prevPrice) / prevPrice), -kReturnClip, kReturnClip);
    }

    // Random initial weights; RNNTrainer turns them into a trained model
    explicit RNNAnalyzer(std::uint64_t seed) : m_by(0.0f) {

        SimRandom::Rng rng(seed);
        std::uniform_real_distribution<float> dist(-0.5f, 0.5f);

        m_Wxh.resize(kHiddenSize);
        for (auto& w : m_Wxh) w = dist(rng);

        m_Whh.resize(kHiddenSize * kHiddenSize);
        for (auto& w : m_Whh) w = dist(rng);

        m_Why.resize(kHiddenSize);
        for (auto& w : m_Why) w = dist(rng);

        m_bh.assign(kHiddenSize, 0.0f);
    }

    // Predicts the next price from up to count prices in a circular buffer, oldest at startPos
    double predictLastRing(const double* ring, size_t cap, size_t startPos, size_t count) const {
        if (count == 0) return 0.0;

        float h[kHiddenSize] = { 0.0f };
        float next_h[kHiddenSize];
        size_t pos = startPos;
        double prevPrice = ring[pos];
        double lastPrice = prevPrice;

        for (size_t i = 0; i < count; ++i) {
            double currPrice = ring[pos];
            float ret = (i > 0) ? clippedReturn(prevPrice, currPrice) : 0.0f;
            prevPrice = currPrice;
            lastPrice = currPrice;

            const float scaledRet = ret * kReturnScale;
            for (int j = 0; j < kHiddenSize; ++j) {
                const float* row = &m_Whh[j * kHiddenSize];
                float sum = m_bh[j] + m_Wxh[j] * scaledRet
                    + row[0] * h[0] + row[1] * h[1] + row[2] * h[2] + row[3] * h[3]
                    + row[4] * h[4] + row[5] * h[5] + row[6] * h[6] + row[7] * h[7];
                next_h[j] = fastTanh(sum);
            }
            for (int j = 0; j < kHiddenSize; ++j) h[j] = next_h[j];

            if (++pos == cap) pos = 0;
        }

        float y_pred = m_by;
        for (int j = 0; j < kHiddenSize; ++j) y_pred += m_Why[j] * h[j];
        return lastPrice * (1.0 + y_pred * kOutputScale);
    }
};