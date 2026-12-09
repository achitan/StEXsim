#include "RNNTraining.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <exception>
#include <fstream>
#include <iostream>
#include <numeric>
#include <sstream>
#include <string_view>
#include <thread>

#include "Market.h"
#include "MarketException.h"

namespace {
    constexpr int kHidden = RNNAnalyzer::kHiddenSize;
    constexpr int kParamCount = kHidden + kHidden * kHidden + kHidden + kHidden + 1;

    // Shape of the market used to generate training data
    constexpr int kTrainingYears = 10;
    constexpr int kTrainingDaysPerYear = 365;
    constexpr long long kTrainingTickers = 2400;
    constexpr long kTrainingPlayers = 10000;
    constexpr size_t kTrainingTickersPerYear = 250;

    constexpr std::string_view kCsvHeader = "seed,ticker,day,price";

    [[noreturn]] void throwBadCsv(const std::filesystem::path& path, size_t lineNo, const std::string& why) {
        throw MarketException("[Training Data] " + path.string() + " line " + std::to_string(lineNo) + ": " + why);
    }

    // Derivative of RNNAnalyzer::fastTanh, which is flat outside [-3, 3]
    float fastTanhDerivative(float x) {
        if (x < -3.0f || x > 3.0f) return 0.0f;
        const float x2 = x * x;
        const float denominator = 27.0f + 9.0f * x2;
        return ((27.0f + 3.0f * x2) * denominator - x * (27.0f + x2) * 18.0f * x) / (denominator * denominator);
    }
}

std::vector<TrainingSeries> RNNTrainer::loadTrainingData(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    if (!file) {
        throw MarketException("[Training Data] Cannot open " + path.string() +
            ". Generate it with --generate-training-data or pass --training-data <path>.");
    }
    std::ostringstream buffer;
    buffer << file.rdbuf();
    const std::string content = buffer.str();

    std::vector<TrainingSeries> result;
    double previousPrice = 0.0;
    long long previousDay = -1;

    size_t lineNo = 0;
    size_t pos = 0;
    while (pos < content.size()) {
        size_t end = content.find('\n', pos);
        if (end == std::string::npos) end = content.size();
        std::string_view line(content.data() + pos, end - pos);
        pos = end + 1;
        ++lineNo;

        if (!line.empty() && line.back() == '\r') line.remove_suffix(1);
        if (line.empty()) continue;
        if (lineNo == 1) {
            if (line != kCsvHeader) throwBadCsv(path, lineNo, "expected header " + std::string(kCsvHeader));
            continue;
        }

        const size_t c1 = line.find(',');
        const size_t c2 = (c1 == line.npos) ? line.npos : line.find(',', c1 + 1);
        const size_t c3 = (c2 == line.npos) ? line.npos : line.find(',', c2 + 1);
        if (c3 == line.npos) throwBadCsv(path, lineNo, "expected 4 columns");

        std::uint64_t seed = 0;
        long long day = 0;
        double price = 0.0;
        const std::string_view ticker = line.substr(c1 + 1, c2 - c1 - 1);
        const char* lineEnd = line.data() + line.size();
        if (std::from_chars(line.data(), line.data() + c1, seed).ec != std::errc{} ||
            std::from_chars(line.data() + c2 + 1, line.data() + c3, day).ec != std::errc{} ||
            std::from_chars(line.data() + c3 + 1, lineEnd, price).ec != std::errc{}) {
            throwBadCsv(path, lineNo, "unreadable number");
        }
        if (price <= 0.0) throwBadCsv(path, lineNo, "price must be positive");

        const bool sameSeries = !result.empty() && result.back().seed == seed && result.back().ticker == ticker;
        if (sameSeries) {
            if (day != previousDay + 1) throwBadCsv(path, lineNo, "days must be consecutive within a ticker");
            result.back().returns.push_back(RNNAnalyzer::clippedReturn(previousPrice, price));
        }
        else {
            result.push_back({ seed, std::string(ticker), {} });
        }
        previousPrice = price;
        previousDay = day;
    }

    if (result.empty()) throwBadCsv(path, lineNo, "file holds no price data");
    return result;
}

void RNNTrainer::trainModel(RNNAnalyzer& model, const std::vector<TrainingSeries>& data,
    const RNNTrainingOptions& options, SimRandom::Rng rng) {
    // Flat view of the weights: Wxh, Whh, Why, bh, by
    std::array<float*, kParamCount> params{};
    int offset = 0;
    const int wxhAt = offset;
    for (auto& w : model.m_Wxh) params[offset++] = &w;
    const int whhAt = offset;
    for (auto& w : model.m_Whh) params[offset++] = &w;
    const int whyAt = offset;
    for (auto& w : model.m_Why) params[offset++] = &w;
    const int bhAt = offset;
    for (auto& w : model.m_bh) params[offset++] = &w;
    const int byAt = offset;
    params[offset++] = &model.m_by;

    std::vector<const TrainingSeries*> usable;
    for (const auto& series : data) {
        if (series.returns.size() >= options.windowSize) usable.push_back(&series);
    }
    if (usable.empty()) {
        throw MarketException("[Training Data] No ticker has enough days for a training window.");
    }
    std::uniform_int_distribution<size_t> pickSeries(0, usable.size() - 1);

    const size_t window = options.windowSize;
    std::vector<std::array<float, kHidden>> h(window + 1);      // h[t + 1] is the state after step t; h[0] is zero
    std::vector<std::array<float, kHidden>> slope(window);      // Tanh derivative per unit per step
    std::vector<float> inputs(window);
    std::vector<float> errors(window);

    std::array<float, kParamCount> adamMean{};
    std::array<float, kParamCount> adamVariance{};
    constexpr float beta1 = 0.9f;
    constexpr float beta2 = 0.999f;
    constexpr float epsilon = 1e-8f;
    float beta1Power = 1.0f;
    float beta2Power = 1.0f;

    const float outputClip = RNNAnalyzer::kReturnClip / RNNAnalyzer::kOutputScale;

    for (size_t batch = 0; batch < options.batches; ++batch) {
        std::array<float, kParamCount> grad{};

        for (size_t sample = 0; sample < options.batchSize; ++sample) {
            const auto& returns = usable[pickSeries(rng)]->returns;
            const size_t start = std::uniform_int_distribution<size_t>(0, returns.size() - window)(rng);

            // Forward: the first price of a window has no return, exactly as in predictLastRing
            h[0].fill(0.0f);
            for (size_t t = 0; t < window; ++t) {
                inputs[t] = (t == 0) ? 0.0f : returns[start + t - 1] * RNNAnalyzer::kReturnScale;
                for (int j = 0; j < kHidden; ++j) {
                    float net = model.m_bh[j] + model.m_Wxh[j] * inputs[t];
                    for (int k = 0; k < kHidden; ++k) {
                        net += model.m_Whh[j * kHidden + k] * h[t][k];
                    }
                    h[t + 1][j] = RNNAnalyzer::fastTanh(net);
                    slope[t][j] = fastTanhDerivative(net);
                }

                float y = model.m_by;
                for (int j = 0; j < kHidden; ++j) y += model.m_Why[j] * h[t + 1][j];
                const float target = returns[start + t] / RNNAnalyzer::kOutputScale;
                errors[t] = y - std::clamp(target, -outputClip, outputClip);
            }

            // Backward through time
            std::array<float, kHidden> adjoint{};
            for (size_t t = window; t-- > 0;) {
                std::array<float, kHidden> next{};
                if (t + 1 < window) {
                    for (int j = 0; j < kHidden; ++j) {
                        for (int k = 0; k < kHidden; ++k) {
                            next[j] += adjoint[k] * slope[t + 1][k] * model.m_Whh[k * kHidden + j];
                        }
                    }
                }
                if (t >= options.firstLossStep) {
                    const float scaled = 2.0f * errors[t];
                    for (int j = 0; j < kHidden; ++j) {
                        next[j] += scaled * model.m_Why[j];
                        grad[whyAt + j] += scaled * h[t + 1][j];
                    }
                    grad[byAt] += scaled;
                }
                for (int j = 0; j < kHidden; ++j) {
                    const float dNet = next[j] * slope[t][j];
                    grad[bhAt + j] += dNet;
                    grad[wxhAt + j] += dNet * inputs[t];
                    for (int k = 0; k < kHidden; ++k) {
                        grad[whhAt + j * kHidden + k] += dNet * h[t][k];
                    }
                }
                adjoint = next;
            }
        }

        // Mean over batch and loss steps, then clip by global norm
        const float lossSteps = static_cast<float>(options.batchSize * (window - options.firstLossStep));
        float squaredNorm = 0.0f;
        for (auto& g : grad) {
            g /= lossSteps;
            squaredNorm += g * g;
        }
        const float norm = std::sqrt(squaredNorm);
        const float gradScale = (norm > options.maxGradientNorm) ? options.maxGradientNorm / norm : 1.0f;

        // Adam
        beta1Power *= beta1;
        beta2Power *= beta2;
        for (int i = 0; i < kParamCount; ++i) {
            const float g = grad[i] * gradScale;
            adamMean[i] = beta1 * adamMean[i] + (1.0f - beta1) * g;
            adamVariance[i] = beta2 * adamVariance[i] + (1.0f - beta2) * g * g;
            const float mean = adamMean[i] / (1.0f - beta1Power);
            const float variance = adamVariance[i] / (1.0f - beta2Power);
            *params[i] -= options.learningRate * mean / (std::sqrt(variance) + epsilon);
        }
    }
}

std::vector<std::shared_ptr<const RNNAnalyzer>> RNNTrainer::trainEnsemble(
    const std::vector<TrainingSeries>& data, const RNNTrainingOptions& options) {
    std::vector<std::shared_ptr<RNNAnalyzer>> models(options.modelCount);
    std::vector<std::exception_ptr> failures(options.modelCount);

    {
        std::vector<std::jthread> workers;
        workers.reserve(options.modelCount);
        for (size_t m = 0; m < options.modelCount; ++m) {
            auto rng = SimRandom::stream(SimRandom::kModelStreamBase + m);
            models[m] = std::make_shared<RNNAnalyzer>(rng());
            workers.emplace_back([&, m, rng]() {
                try {
                    trainModel(*models[m], data, options, rng);
                }
                catch (...) {
                    failures[m] = std::current_exception();
                }
                });
        }
    } // All workers join here

    for (const auto& failure : failures) {
        if (failure) std::rethrow_exception(failure);
    }
    return { models.begin(), models.end() };
}

void RNNTrainer::generateTrainingData(const std::filesystem::path& path, std::uint64_t baseSeed) {
    std::string csv(kCsvHeader);
    csv += '\n';
    char row[128];

    for (int year = 0; year < kTrainingYears; ++year) {
        const std::uint64_t seed = baseSeed + static_cast<std::uint64_t>(year);
        SimRandom::setSeed(seed);

        Market market(kTrainingTickers, kTrainingPlayers, false);
        for (int day = 0; day < kTrainingDaysPerYear; ++day) {
            market.updateMarket();
        }

        // Unbiased sample: includes calm tickers and bubbles alike
        const auto& tickers = market.getTickers();
        std::vector<size_t> order(tickers.size());
        std::iota(order.begin(), order.end(), size_t{ 0 });
        auto sampleRng = SimRandom::stream(SimRandom::kTrainingSampleStream);
        std::shuffle(order.begin(), order.end(), sampleRng);
        order.resize(std::min(kTrainingTickersPerYear, order.size()));
        std::sort(order.begin(), order.end());

        for (size_t idx : order) {
            const std::string& name = tickers[idx].getName();
            const auto history = market.getTickerPriceHisto(name);
            for (size_t day = 0; day < history.size(); ++day) {
                const int length = std::snprintf(row, sizeof(row), "%llu,%s,%zu,%.4f\n",
                    static_cast<unsigned long long>(seed), name.c_str(), day, history[day]);
                csv.append(row, static_cast<size_t>(length));
            }
        }

        std::cout << "Training data: year " << (year + 1) << "/" << kTrainingYears
            << " done (seed " << seed << ")" << std::endl;
    }

    // Binary mode keeps LF line endings on every platform
    std::ofstream file(path, std::ios::binary);
    file << csv;
    file.close();
    if (!file) {
        throw MarketException("[Training Data] Cannot write " + path.string());
    }
    std::cout << "Wrote " << csv.size() << " bytes to " << path.string() << std::endl;
}
