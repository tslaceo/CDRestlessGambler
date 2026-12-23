#include "rules/hands.h"

#include <algorithm>
#include <bit>

namespace rg {
namespace {

// Ranks of Duo hands: 0-9 points, 10-15 named combinations, 16-24 pairs of 1-9, 25 the pair of tens, then these two.
constexpr int kLowestPair = 16, kPairOfTens = 25, kSuperior = 26, kPrime = 27;

bool beatenByJudge(int rank) { return rank >= kLowestPair && rank < kPairOfTens; }

int duoRank(int low, int high, bool bothRed) {
    if (bothRed && low == 3 && high == 8) return kPrime;
    if (bothRed && low == 1 && (high == 3 || high == 8)) return kSuperior;
    if (low == high) return kLowestPair - 1 + low;
    if (low == 1) {
        switch (high) {
            case 2: return 15;
            case 4: return 14;
            case 9: return 13;
            case 10: return 12;
        }
    }
    if (low == 4 && high == 10) return 11;
    if (low == 4 && high == 6) return 10;
    return (low + high) % 10;
}

// The two sticks left after a three: 1 is zero points, 2-10 are points 1-9, 15-24 are pairs.
int fiveRank(int a, int b) { return a == b ? 14 + a : (a + b) % 10 + 1; }

Hand plain(int rank, int blind) { return {.rank = static_cast<uint8_t>(rank), .blind = static_cast<uint8_t>(blind)}; }

}  // namespace

Hand duoHand(uint8_t a, uint8_t b) {
    const auto [low, high] = std::minmax({a / 2 + 1, b / 2 + 1});
    const bool bothRed = a & b & 1;
    if (low == 4 && high == 9) return {.warden = static_cast<uint8_t>(bothRed ? 2 : 1)};
    if (low == 3 && high == 7) return {.judge = true};
    if (low == 4 && high == 7 && bothRed) return {.rank = 1, .blind = 1, .exec = true};
    const int rank = duoRank(low, high, bothRed);
    return plain(rank, rank);
}

Hand fiveHand(const std::array<uint8_t, 5>& dealt) {
    std::array<int, 5> n;
    std::transform(dealt.begin(), dealt.end(), n.begin(), [](uint8_t stick) { return stick / 4 + 1; });
    const int sum = n[0] + n[1] + n[2] + n[3] + n[4];
    int best = 0;
    for (int i = 0; i < 5; ++i)
        for (int j = i + 1; j < 5; ++j)
            if ((sum - n[i] - n[j]) % 10 == 0) best = std::max(best, fiveRank(n[i], n[j]));
    return plain(best, (n[0] + n[1] + n[2]) % 10 ? 0 : fiveRank(n[3], n[4]));
}

Hand diceHand(uint8_t a, uint8_t b, uint8_t c) {
    std::array<int, 3> d{a, b, c};
    std::sort(d.begin(), d.end());
    int rank = 0;
    if (d == std::array{4, 5, 6}) rank = 15;
    else if (d == std::array{1, 2, 3}) rank = 1;
    else if (d[0] == d[2]) rank = d[0] + 7;
    else if (d[0] == d[1]) rank = d[2] + 1;
    else if (d[1] == d[2]) rank = d[0] + 1;
    return plain(rank, rank);
}

uint8_t bestThirdDie(uint8_t a, uint8_t b) {
    uint8_t best = 1;
    for (uint8_t die = 2; die <= 6; ++die)
        if (diceHand(a, b, die).rank >= diceHand(a, b, best).rank) best = die;
    return best;
}

bool counts(Game game, const Hand& own, const Hand& other) {
    if (game == Game::FiveCard) return own.blind >= other.blind;   // the game fills the opponents' list before it finds the best split
    if (game == Game::Dice) return own.rank >= other.rank;

    if ((other.judge || other.exec) && beatenByJudge(own.rank)) return false;
    if (other.exec && own.rank == kSuperior) return false;
    return own.rank >= other.rank || ((own.judge || own.exec) && beatenByJudge(other.rank)) || (own.exec && other.rank == kSuperior) ||
           (own.warden == 2 && other.rank < kPairOfTens) || (own.warden == 1 && other.rank < kLowestPair);
}

SeatMask winners(Game game, const Hands& hands, SeatMask alive) {
    const auto those = [&](auto has) {
        int seats = 0;
        for (int i = 0; i < kSeats; ++i)
            if (alive >> i & 1 && has(hands[i])) seats |= 1 << i;
        return static_cast<SeatMask>(seats);
    };
    int top = 0;
    for (int i = 0; i < kSeats; ++i)
        if (alive >> i & 1) top = std::max<int>(top, hands[i].rank);
    const SeatMask best = those([&](const Hand& h) { return h.rank == top; });
    if (game != Game::Duo || top == kPairOfTens || top == kPrime) return best;

    const SeatMask low = those([](const Hand& h) { return h.warden == 1; }), high = those([](const Hand& h) { return h.warden == 2; });
    if ((low && top < kLowestPair) || (high && top < kPairOfTens)) {   // a Warden: everybody replays, unless he alone is the best
        return std::has_single_bit(best) && best == (low | high) ? best : alive;
    }
    SeatMask special = 0;
    if (top == kSuperior) special = those([](const Hand& h) { return h.exec; });
    if (beatenByJudge(top)) special = those([](const Hand& h) { return h.judge; });
    return special ? special : best;
}

}  // namespace rg
