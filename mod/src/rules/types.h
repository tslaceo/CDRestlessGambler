#pragma once
// The basic types every part of the mod shares: games, moves, seats, hands and the random number generator.
#include <array>
#include <cstdint>

namespace rg {

enum class Game : uint8_t { Duo, FiveCard, Dice };
enum Move : uint8_t { Fold, Check, Call, Raise, Half, AllIn, NoMove };
constexpr int kSeats = 4, kMoves = 6;
using Chances = std::array<double, kMoves>;   // one number per Move
using SeatMask = uint8_t;                     // bit i = seat i

struct Hand {
    uint8_t rank = 0, blind = 0, warden = 0;
    bool judge = false, exec = false;
};
using Hands = std::array<Hand, kSeats>;

// splitmix64: Rng{seed} always gives the same numbers for the same seed.
struct Rng {
    uint64_t s;
    uint32_t below(uint32_t n) { return static_cast<uint32_t>((next() >> 32) * n >> 32); }   // 0 .. n-1
    double unit() { return static_cast<double>(next() >> 11) * 0x1p-53; }                    // 0 <= x < 1

private:
    uint64_t next() {
        uint64_t z = s += 0x9E3779B97F4A7C15;
        z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9;
        z = (z ^ (z >> 27)) * 0x94D049BB133111EB;
        return z ^ (z >> 31);
    }
};

}  // namespace rg
