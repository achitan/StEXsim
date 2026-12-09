#pragma once

#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

#include "TechnicalAnalyzer.h"

// One ticker's price path for one simulated year, stored as clipped daily returns
struct TrainingSeries {
    std::uint64_t seed;
    std::string ticker;
    std::vector<float> returns;
};

struct RNNTrainingOptions {
    size_t modelCount = 8;
    size_t batches = 3000;
    size_t batchSize = 32;
    size_t windowSize = 32;         // Matches the RNN trader's price history ring
    size_t firstLossStep = 4;       // RNN traders need 5 prices before they act
    float learningRate = 0.001f;
    float maxGradientNorm = 1.0f;
};

class RNNTrainer {
public:
    // Reads a CSV with the columns seed,ticker,day,price; throws MarketException if it is missing or malformed
    static std::vector<TrainingSeries> loadTrainingData(const std::filesystem::path& path);

    // Trains each model from its own weights and random sample of windows, one thread per model
    static std::vector<std::shared_ptr<const RNNAnalyzer>> trainEnsemble(
        const std::vector<TrainingSeries>& data, const RNNTrainingOptions& options = {});

    // Simulates one independent year per seed (baseSeed, baseSeed + 1, ...) with no RNN traders
    // and writes a random sample of tickers from each year to the CSV
    static void generateTrainingData(const std::filesystem::path& path, std::uint64_t baseSeed);

private:
    static void trainModel(RNNAnalyzer& model, const std::vector<TrainingSeries>& data,
        const RNNTrainingOptions& options, SimRandom::Rng rng);
};
