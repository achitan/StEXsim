#pragma once

#include <cstdint>
#include <limits>
#include <random>

// Every random number in the simulation comes from a stream derived from one root seed,
// so a run is reproducible from its seed regardless of the machine's thread count.
namespace SimRandom {

    // SplitMix64: 8 bytes of state, cheap enough for one generator per player
    class Rng {
    private:
        std::uint64_t m_state;

    public:
        using result_type = std::uint64_t;

        explicit Rng(std::uint64_t state = 0) : m_state(state) {}

        static constexpr result_type min() { return 0; }
        static constexpr result_type max() { return std::numeric_limits<result_type>::max(); }

        result_type operator()() {
            std::uint64_t z = (m_state += 0x9E3779B97F4A7C15ULL);
            z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
            z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
            return z ^ (z >> 31);
        }
    };

    // Stream ids: fixed ids for one-off streams, offset ranges for per-player and per-model streams
    constexpr std::uint64_t kTickerStream = 1;
    constexpr std::uint64_t kPlayerSetupStream = 2;
    constexpr std::uint64_t kEventStream = 3;
    constexpr std::uint64_t kTrainingSampleStream = 4;
    constexpr std::uint64_t kModelStreamBase = 1ULL << 20;
    constexpr std::uint64_t kPlayerStreamBase = 1ULL << 40;

    inline std::uint64_t& rootSeed() {
        static std::uint64_t seed = [] {
            std::random_device rd;
            return (static_cast<std::uint64_t>(rd()) << 32) | rd();
        }();
        return seed;
    }

    inline void setSeed(std::uint64_t seed) {
        rootSeed() = seed;
    }

    // Independent generator for a stream of the current root seed
    inline Rng stream(std::uint64_t streamId) {
        Rng mixSeed(rootSeed());
        Rng mixStream(streamId ^ 0xA5A5A5A5A5A5A5A5ULL);
        return Rng(mixSeed() ^ mixStream());
    }
}
