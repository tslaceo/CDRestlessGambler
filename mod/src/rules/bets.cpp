#include "rules/bets.h"

#include <algorithm>
#include <bit>
#include <cmath>

#include "rules/hands.h"

namespace rg {
namespace {

bool isOut(const Bets& b, int seat) { return b.out >> seat & 1; }

int64_t top(const Bets& b) { return *std::max_element(b.bet.begin(), b.bet.end()); }

// What a decision becomes: the first Call of a round is a Raise, and nobody puts in more than he has.
Shown settle(const Bets& b, int seat, Move move) {
    const auto paid = std::count_if(b.bet.begin(), b.bet.end(), [](int64_t bet) { return bet > 0; });
    if (move == Call && b.pot == paid * b.ante) move = Raise;
    const int64_t toCall = need(b, seat);
    int64_t put = 0;
    if (move == Call) put = toCall;
    if (move == Half) put = std::max(b.pot / 2, toCall);
    if (move == Raise) put = 2 * toCall;
    if (move == AllIn) put = b.money[seat];
    return {move, std::min(put, b.money[seat])};
}

}  // namespace

int64_t need(const Bets& b, int seat) {
    const int64_t behind = top(b) - b.bet[seat];
    return behind ? behind : b.bet[seat];
}

Bets apply(const Bets& before, int seat, Move decision) {
    const auto [move, put] = settle(before, seat, decision);
    Bets b = before;
    if (move != Check) b.canCheck = false;
    if (move == Fold) b.out |= 1 << seat;
    b.pot += put;
    b.bet[seat] += put;
    b.money[seat] -= put;
    b.act[seat] = b.money[seat] == 0 ? AllIn : move;
    b.turn = static_cast<int8_t>(seat);
    b.done = over(b);   // still with the old b.fresh: the game counts the move after this check
    b.fresh = false;
    if (!b.done) do b.turn = static_cast<int8_t>((b.turn + 1) % kSeats); while (isOut(b, b.turn) || b.money[b.turn] == 0);
    return b;
}

bool over(const Bets& b) {
    const int64_t highest = top(b);
    int live = 0, undecided = 0, ableToBet = 0;
    bool allEven = true, firstAnte = false;
    for (int i = 0; i < kSeats; ++i) {
        if (isOut(b, i)) continue;
        const bool broke = b.money[i] == 0;
        ++live;
        ableToBet += !broke;
        undecided += 1 - (b.act[i] == Check && b.bet[i] >= highest) - broke;
        if (!broke && b.bet[i] < highest) allEven = false;
        if (b.bet[i] == b.base) firstAnte = true;
    }
    if (b.fresh && !firstAnte && ableToBet <= 1) return true;   // happens only in a replay
    return live <= 1 || undecided <= 0 || ableToBet <= 0 || (highest > b.ante && allEven);
}

Chances decide(Game game, const Bets& b, int seat, const Hands& hands, int mind) {
    const auto rankOf = [&](int i) { return game == Game::FiveCard ? hands[i].blind : hands[i].rank; };
    int live = 0, beaten = 0, best = 0;
    for (int i = 0; i < kSeats; ++i) {
        if (isOut(b, i)) continue;
        ++live;
        best = std::max<int>(best, rankOf(i));
        beaten += i != seat && counts(game, hands[seat], hands[i]);
    }
    const double p = static_cast<double>(beaten) / live;
    const int rank = rankOf(seat);
    const int64_t money = b.money[seat];
    const Move stay = b.canCheck ? Check : Call;

    Chances chances{};
    if (money < need(b, seat)) {
        chances[money > b.base && p < 0.4 ? Fold : stay] = 1;
        return chances;
    }
    Move first;
    if (p >= 0.5) first = b.canCheck ? Check : rank >= best ? Half : Call;
    else first = hands[seat].warden ? Call : rank < 9 ? Fold : stay;
    chances[first] = 1;
    if (rank >= 25) return chances;

    // The first choice then goes through up to three random checks, and each can replace the move.
    const auto replace = [&](double chance, Move move) {
        for (double& c : chances) c *= 1 - chance;
        chances[move] += chance;
    };
    if (p > 0.7) replace(0.10, Call);
    else if (p < 0.4) replace(0.05, Raise);
    // The game counts this chance in floats: now and then it is one percentage point off.
    if (p < 0.6) replace(std::floor(std::min(1.0, static_cast<double>(b.pot) / static_cast<double>(money + 1)) * 50) / 100, Fold);
    replace(1 - mind / 100.0, p > 0.7 ? Fold : p < 0.3 ? Raise : stay);
    return chances;
}

Shown shown(const Bets& b, int seat, Move decision) {
    Shown s = settle(b, seat, decision);
    if (s.move == Fold || s.move == Check) return s;
    if (s.put == b.money[seat]) s.move = AllIn;
    else if (s.put == need(b, seat) && s.put != b.base) s.move = Call;   // the game leaves a bet of exactly the original ante as it is
    return s;
}

double likelihood(Game game, const Bets& b, int seat, const Hands& hands, int mind, Shown seen) {
    const Chances chances = decide(game, b, seat, hands, mind);
    double sum = 0;
    for (int i = 0; i < kMoves; ++i)
        if (chances[i] > 0 && shown(b, seat, static_cast<Move>(i)) == seen) sum += chances[i];
    return sum;
}

int64_t profit(const Bets& b, int winner, int seat) {
    const int64_t own = b.bet[seat];
    if (isOut(b, seat)) return -own;
    if (seat != winner) return -std::min(own, b.bet[winner]);   // the winner gives back what he could not match
    int64_t won = 0;
    for (int i = 0; i < kSeats; ++i)
        if (i != seat) won += isOut(b, i) ? b.bet[i] : std::min(b.bet[i], own);
    return won;
}

double payoff(Game game, const Bets& b, const Hands& hands, int seat) {
    if (isOut(b, seat)) return -static_cast<double>(b.bet[seat]);
    const SeatMask won = winners(game, hands, static_cast<SeatMask>(~b.out & ((1 << kSeats) - 1)));
    int64_t sum = 0;
    for (int winner = 0; winner < kSeats; ++winner)
        if (won >> winner & 1) sum += profit(b, winner, seat);
    return static_cast<double>(sum) / std::popcount(won);
}

}  // namespace rg
