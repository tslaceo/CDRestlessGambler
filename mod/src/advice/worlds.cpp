#include "advice/worlds.h"

#include <algorithm>
#include <bit>
#include <cmath>

#include "advice/chance.h"

namespace rg {
namespace {

constexpr int kDuoSticks = 20, kFiveSticks = 40, kMostSticks = 40;
constexpr int kEnumerated = 3000;                       // more worlds than this are sampled
constexpr int kDuoSample = 400, kFiveSample = 1000;
constexpr double kCheater = 0.16;                       // how often an opponent swaps his hidden die for the best one

struct Deck {
    std::array<uint8_t, kMostSticks> sticks;
    int size = 0;
};

// Calls visit(seat) for every opponent who was dealt in.
template <class Visit>
void eachOpponent(const Seen& seen, Visit visit) {
    for (int seat = 0; seat < kSeats; ++seat)
        if (seat != seen.me && seen.alive >> seat & 1) visit(seat);
}

// The sticks nobody has seen.
Deck hiddenSticks(const Seen& seen, int all) {
    uint64_t known = 0;
    for (int i = 0; i < seen.mineCount; ++i) known |= uint64_t{1} << seen.mine[i];
    eachOpponent(seen, [&](int seat) {
        for (int i = 0; i < seen.openCount[seat]; ++i) known |= uint64_t{1} << seen.open[seat][i];
    });
    Deck deck;
    for (int stick = 0; stick < all; ++stick)
        if (!(known >> stick & 1)) deck.sticks[deck.size++] = static_cast<uint8_t>(stick);
    return deck;
}

// Moves `count` random sticks to places from .. from+count-1.
void draw(Deck& deck, int from, int count, Rng& rng) {
    for (int i = from; i < from + count; ++i) std::swap(deck.sticks[i], deck.sticks[i + rng.below(deck.size - i)]);
}

// Every way to give the opponents from `seat` on their hidden sticks.
void enumerateDuo(const Seen& seen, const Deck& deck, uint64_t taken, int seat, World& world, std::vector<World>& worlds) {
    while (seat < kSeats && (seat == seen.me || !(seen.alive >> seat & 1))) ++seat;
    if (seat == kSeats) {
        worlds.push_back(world);
        return;
    }
    const auto give = [&](uint8_t a, uint8_t b, uint64_t used) {
        world.hands[seat] = duoHand(a, b);
        enumerateDuo(seen, deck, taken | used, seat + 1, world, worlds);
    };
    const auto& open = seen.open[seat];
    if (seen.openCount[seat] == 2) return give(open[0], open[1], 0);
    for (int i = 0; i < deck.size; ++i) {
        if (taken >> i & 1) continue;
        if (seen.openCount[seat] == 1) give(open[0], deck.sticks[i], uint64_t{1} << i);
        else
            for (int j = i + 1; j < deck.size; ++j)
                if (!(taken >> j & 1)) give(deck.sticks[i], deck.sticks[j], uint64_t{1} << i | uint64_t{1} << j);
    }
}

std::vector<World> duoWorlds(const Seen& seen, Rng& rng) {
    Deck deck = hiddenSticks(seen, kDuoSticks);
    World world;
    world.hands[seen.me] = duoHand(seen.mine[0], seen.mine[1]);

    int64_t count = 1;
    int left = deck.size;
    eachOpponent(seen, [&](int seat) {
        if (seen.openCount[seat] == 0) count *= left * (left - 1) / 2, left -= 2;
        if (seen.openCount[seat] == 1) count *= left--;
    });
    std::vector<World> worlds;
    if (count <= kEnumerated) {
        worlds.reserve(count);
        enumerateDuo(seen, deck, 0, 0, world, worlds);
        return worlds;
    }
    worlds.reserve(kDuoSample);
    world.sampled = true;
    for (int i = 0; i < kDuoSample; ++i) {
        int dealt = 0;
        eachOpponent(seen, [&](int seat) {
            std::array<uint8_t, 2> hand = seen.open[seat];
            for (int k = seen.openCount[seat]; k < 2; ++k, ++dealt) {
                draw(deck, dealt, 1, rng);
                hand[k] = deck.sticks[dealt];
            }
            world.hands[seat] = duoHand(hand[0], hand[1]);
        });
        worlds.push_back(world);
    }
    return worlds;
}

std::vector<World> fiveWorlds(const Seen& seen, Rng& rng) {
    Deck deck = hiddenSticks(seen, kFiveSticks);
    World world;
    world.hands[seen.me] = fiveHand(seen.mine);
    world.sampled = true;

    std::vector<World> worlds;
    worlds.reserve(kFiveSample);
    for (int i = 0; i < kFiveSample; ++i) {
        if (!seen.dealtOrder) {   // the opponents go by the first three sticks as dealt, so the order matters
            std::array<uint8_t, 5> mine = seen.mine;
            for (int k = 0; k < 4; ++k) std::swap(mine[k], mine[k + rng.below(5 - k)]);
            world.hands[seen.me] = fiveHand(mine);
        }
        int dealt = 0;
        eachOpponent(seen, [&](int seat) {
            draw(deck, dealt, 5, rng);
            std::array<uint8_t, 5> hand;
            std::copy_n(deck.sticks.begin() + dealt, 5, hand.begin());
            if (seen.openCount[seat]) hand[rng.below(5)] = seen.open[seat][0];   // the open stick may be any of the five
            world.hands[seat] = fiveHand(hand);
            dealt += 5;
        });
        worlds.push_back(world);
    }
    return worlds;
}

// The chance of every rank for an opponent with 0 to 2 open dice.
std::array<double, 16> diceRanks(int openCount, const std::array<uint8_t, 2>& open) {
    std::array<double, 16> chances{};
    int all = 0;
    for (uint8_t a = 1; a <= 6; ++a)
        for (uint8_t b = 1; b <= 6; ++b) {
            if ((openCount > 0 && a != open[0]) || (openCount > 1 && b != open[1])) continue;
            int rolls = 0;   // a roll without a combination is thrown again
            for (uint8_t c = 1; c <= 6; ++c)
                if (const int rank = diceHand(a, b, c).rank) chances[rank] += 1 - kCheater, ++rolls;
            chances[diceHand(a, b, bestThirdDie(a, b)).rank] += kCheater * rolls;
            all += rolls;
        }
    for (double& chance : chances) chance /= all;
    return chances;
}

std::vector<World> diceWorlds(const Seen& seen) {
    std::vector<World> worlds(1);
    worlds[0].hands[seen.me] = diceHand(seen.mine[0], seen.mine[1], seen.mine[2]);
    eachOpponent(seen, [&](int seat) {
        const auto chances = diceRanks(seen.openCount[seat], seen.open[seat]);
        std::vector<World> next;
        next.reserve(worlds.size() * chances.size());
        for (World world : worlds) {
            const double weight = world.weight;
            for (size_t rank = 1; rank < chances.size(); ++rank) {
                if (chances[rank] == 0) continue;
                world.weight = weight * chances[rank];
                world.hands[seat] = {.rank = static_cast<uint8_t>(rank), .blind = static_cast<uint8_t>(rank)};
                next.push_back(world);
            }
        }
        worlds = std::move(next);
    });
    return worlds;
}

// Kliff has his whole hand, and there is no stick or die that does not exist.
bool makesSense(const Seen& seen) {
    if (seen.me < 0 || seen.me >= kSeats) return false;
    const bool dice = seen.game == Game::Dice;
    const auto exists = [&](uint8_t value) {
        return dice ? value >= 1 && value <= 6 : value < (seen.game == Game::Duo ? kDuoSticks : kFiveSticks);
    };
    const int handSize = dice ? 3 : seen.game == Game::Duo ? 2 : 5;
    if (seen.mineCount != handSize || !std::all_of(seen.mine.begin(), seen.mine.begin() + handSize, exists)) return false;
    bool good = true;
    eachOpponent(seen, [&](int seat) {
        const auto& open = seen.open[seat];
        good = good && seen.openCount[seat] <= open.size() && std::all_of(open.begin(), open.begin() + seen.openCount[seat], exists);
    });
    return good;
}

}  // namespace

std::vector<World> buildWorlds(const Seen& seen, Rng& rng) {
    if (!makesSense(seen)) return {};
    switch (seen.game) {
        case Game::Duo: return duoWorlds(seen, rng);
        case Game::FiveCard: return fiveWorlds(seen, rng);
        case Game::Dice: return diceWorlds(seen);
    }
    return {};
}

Chance chanceOf(Game game, std::span<const World> worlds, SeatMask alive, int seat) {
    if (!(alive >> seat & 1)) return {.share = 0};
    if (std::has_single_bit(alive)) return {.share = 1};
    double all = 0, won = 0, least = 1, most = 0;
    bool sampled = false;
    for (const World& world : worlds) {
        if (world.weight <= 0) continue;
        const SeatMask pot = winners(game, world.hands, alive);
        const double share = pot >> seat & 1 ? 1.0 / std::popcount(pot) : 0;
        all += world.weight;
        won += world.weight * share;
        least = std::min(least, share);
        most = std::max(most, share);
        sampled = sampled || world.sampled;
    }
    if (all == 0) return {};
    return {won / all, least == most && !sampled};
}

int percentOf(Chance chance) {
    const int rounded = static_cast<int>(std::lround(100 * chance.share));
    if (chance.known) return rounded;
    return std::clamp(rounded, 1, 99);
}

int percent(Game game, std::span<const World> worlds, SeatMask alive, int seat) { return percentOf(chanceOf(game, worlds, alive, seat)); }

}  // namespace rg
