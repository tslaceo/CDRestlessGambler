#include "advice/master.h"

#include <algorithm>
#include <bit>
#include <cmath>

#include "advice/chance.h"
#include "rules/hands.h"

namespace rg {
namespace {

constexpr int kPlayouts = 400;       // per move
constexpr int kLongestRound = 500;   // moves in a playout; only bets that make no sense get this far
constexpr std::array<Move, kMoves> kOrder{Check, Fold, Call, Half, Raise, AllIn};   // of equal moves the first one is taken

// How much an amount of money is worth. Careful play: the last coins count the most, because losing them ends the game.
double utility(Game game, double money, int64_t base) {
    if (game == Game::FiveCard) return -std::pow(std::max(static_cast<double>(base) / 4, money), -0.7);
    return std::pow(std::max(0.0, money), 0.2);
}

Move pick(const Chances& chances, Rng& rng) {
    double left = rng.unit();
    Move last = Fold;
    for (int i = 0; i < kMoves; ++i) {
        if (chances[i] <= 0) continue;
        last = static_cast<Move>(i);
        if ((left -= chances[i]) < 0) break;
    }
    return last;
}

SeatMask living(const Bets& b) { return static_cast<SeatMask>(~b.out & ((1 << kSeats) - 1)); }

struct Playout {
    Game game;
    double money;    // Kliff's before the round
    int64_t base;
    const std::array<int, kSeats>& minds;
    int seat;
    double chance;   // Kliff's chance over all worlds: he does not know which one he is in

    // How much his money is worth to him after the round, when it goes on from here in this world.
    double play(Bets b, const Hands& hands, Rng rng) const {
        for (int i = 0; i < kLongestRound && !b.done && !(b.out >> seat & 1); ++i) {   // after his fold nothing changes for him
            const Move move = b.turn == seat ? plainMove(b) : pick(decide(game, b, b.turn, hands, minds[b.turn]), rng);
            b = apply(b, b.turn, move);
        }
        const auto after = [&](int winner) { return utility(game, money + static_cast<double>(profit(b, winner, seat)), base); };
        const SeatMask alive = living(b);
        if (!(alive >> seat & 1)) return after(seat);
        // A tie is a replay: one of them takes everything. So the utility is averaged and not the money.
        const SeatMask won = winners(game, hands, alive);
        double sum = 0;
        for (int winner = 0; winner < kSeats; ++winner)
            if (won >> winner & 1) sum += after(winner);
        return sum / std::popcount(won);
    }

    // His later moves: check if possible, call when the chance pays for it.
    Move plainMove(const Bets& b) const {
        if (b.canCheck) return Check;
        const double put = static_cast<double>(std::min(need(b, seat), b.money[seat]));
        return chance >= put / (static_cast<double>(b.pot) + put) ? Call : Fold;
    }
};

// Picks worlds by weight, with even steps along the sum of the weights: less noise than independent draws.
std::array<const Hands*, kPlayouts> sample(std::span<const World> worlds, Rng& rng) {
    double all = 0;
    for (const World& world : worlds) all += world.weight;
    std::array<const Hands*, kPlayouts> picked;
    const double step = all / kPlayouts, first = rng.unit();
    double sum = 0;
    int n = 0;
    const Hands* last = nullptr;
    for (const World& world : worlds) {
        if (world.weight <= 0) continue;
        last = &world.hands;
        sum += world.weight;
        while (n < kPlayouts && (first + n) * step < sum) picked[n++] = last;
    }
    while (n < kPlayouts) picked[n++] = last;   // rounding
    return picked;
}

}  // namespace

Advice choose(Game game, const Bets& bets, std::span<const World> worlds, const std::array<int, kSeats>& minds, uint8_t allowedMoves, int seat, Rng& rng) {
    if (std::none_of(worlds.begin(), worlds.end(), [](const World& world) { return world.weight > 0; })) return {};
    const Chance chance = chanceOf(game, worlds, living(bets), seat);
    Advice advice{.percent = percentOf(chance)};

    // Every move is played out in the same worlds with the same luck, so the moves differ only by themselves.
    const auto picked = sample(worlds, rng);
    std::array<Rng, kPlayouts> luck;
    for (Rng& r : luck) r = Rng{rng.below(UINT32_MAX)};

    if (allowedMoves >> Check & 1) allowedMoves &= ~(1 << Fold);   // a check is free, and he can still fold later
    const Playout playout{game, static_cast<double>(bets.money[seat] + bets.bet[seat]), bets.base, minds, seat, chance.share};
    for (const Move move : kOrder) {
        if (!(allowedMoves >> move & 1)) continue;
        const Bets after = apply(bets, seat, move);
        double sum = 0;
        for (int i = 0; i < kPlayouts; ++i) sum += playout.play(after, *picked[i], luck[i]);
        advice.value[move] = sum / kPlayouts;
        if (advice.move == NoMove || advice.value[move] > advice.value[advice.move]) advice.move = move;
    }
    return advice;
}

}  // namespace rg
