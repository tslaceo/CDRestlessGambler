#include "advice/round.h"

#include <algorithm>
#include <utility>

#include "table/reader.h"

namespace rg {
namespace {

bool sameTable(const TableView& a, const TableView& b) { return a.game == b.game && a.gameId == b.gameId && a.me == b.me; }

// Nothing a round depends on has changed. The clock and the steps of the phase do not matter.
bool samePicture(const TableView& a, const TableView& b) {
    if (a.phase != b.phase || a.turn != b.turn || a.pot != b.pot || a.canCheck != b.canCheck || a.fresh != b.fresh) return false;
    if (a.mineCount != b.mineCount || a.mine != b.mine) return false;
    for (int i = 0; i < kSeats; ++i) {
        const Seat &x = a.seats[i], &y = b.seats[i];
        if (x.here != y.here || x.folded != y.folded || x.act != y.act || x.bet != y.bet || x.money != y.money) return false;
        if (x.openCount != y.openCount || x.open != y.open) return false;
    }
    return true;
}

// A seed made of numbers: the same numbers always give the same one.
class Seed {
public:
    Seed& operator<<(int64_t number) {
        value_ = (value_ ^ static_cast<uint64_t>(number)) * 0x9E3779B97F4A7C15;
        value_ ^= value_ >> 29;
        return *this;
    }
    template <class T, size_t N>
    Seed& operator<<(const std::array<T, N>& numbers) {
        for (const T& number : numbers) *this << number;
        return *this;
    }
    Rng rng() const { return Rng{value_}; }

private:
    uint64_t value_ = 1;
};
Seed seedOf(const Seen& s) {
    return Seed{} << static_cast<int64_t>(s.game) << s.alive << s.me << s.mineCount << s.mine << s.openCount << s.open;
}

}  // namespace

void Round::see(const TableView& view) {
    const bool same = started_ && sameTable(view, last_);
    if (same && samePicture(view, last_)) return;
    if (!same && stage_ != Stage::None) {   // the old table is gone
        note(Note::Ended, -1);
        stage_ = Stage::None;
    }

    if (view.phase == Phase::Bet) {
        if (stage_ != Stage::Betting || isAnotherRound(view)) begin(view, same && last_.phase != Phase::Bet);
        else {
            if (learn(view)) build();
            follow(view);
        }
    } else {
        if (stage_ == Stage::Betting) {
            follow(view);
            stage_ = Stage::Showdown;
        }
        if (stage_ == Stage::Showdown && view.phase == Phase::Regame) {
            note(Note::Replay, -1);
            stage_ = Stage::Replay;
        }
        if (stage_ != Stage::None && view.pot == 0) {   // somebody has got it; after a tie it stays on the table
            note(Note::Ended, view.winner);
            stage_ = Stage::None;
        }
    }
    last_ = view;
    started_ = true;
}

void Round::begin(const TableView& view, bool sawTheDeal) {
    if (stage_ == Stage::Showdown) note(Note::Replay, -1);    // the pot was not paid out, and we have not seen the phase that says so
    if (stage_ == Stage::Betting) note(Note::Ended, -1);
    stage_ = Stage::Betting;

    // The deal was seen, or at least the stakes: what is on the table since then are the first moves.
    const bool known = sawTheDeal && last_.pot > 0 && sameRound(last_, view);
    bets_ = betsOf(view);
    Bets before = bets_;
    before.turn = std::max<int8_t>(view.first, 0);
    before.canCheck = before.fresh = true;
    steps_.clear();
    seen_ = {};
    bool nobodyMoved = true;
    for (int i = 0; i < kSeats; ++i) {
        const Seat& seat = view.seats[i];
        minds_[i] = std::clamp(seat.mind, 0, 100);
        // In a replay those who are out or all in keep their last move from the bets before.
        const bool out = bets_.out >> i & 1, old = sawTheDeal && seat.act == last_.seats[i].act && (out || seat.act == AllIn);
        if (seat.act != NoMove && !old) {
            nobodyMoved = false;
            before.pot -= seat.bet - last_.seats[i].bet;
            before.bet[i] = last_.seats[i].bet;
            before.money[i] = last_.seats[i].money;
            before.act[i] = NoMove;
            before.out &= static_cast<SeatMask>(~(1 << i));
        }
        if (seat.here && !(out && old)) seen_.alive |= static_cast<SeatMask>(1 << i);   // folded since the deal: he has his sticks
    }
    begun_ = view.fresh || !nobodyMoved;
    if (!begun_) bets_.canCheck = true;

    seen_.game = view.game;
    seen_.me = view.me;
    seen_.mineCount = view.mineCount;
    seen_.mine = view.mine;
    // Some five seconds into the bets the game puts the sticks in order, and only then the clock starts (it may tick once before).
    // Until the betting has begun, it shows the time of the deal.
    const bool clockRuns = view.fresh && view.phaseTime > 0.1f;
    seen_.dealtOrder = sawTheDeal && nobodyMoved && !clockRuns;
    if (last_.phase == Phase::Deal && std::is_permutation(last_.mine.begin(), last_.mine.end(), view.mine.begin())) {
        seen_.mine = last_.mine;
        seen_.dealtOrder = true;
    }
    learn(view);
    note(Note::Dealt, -1);
    build();
    if (!known) return;
    bets_ = before;
    follow(view);
}

// The bets go only up, and a move is replaced only by another one.
bool Round::isAnotherRound(const TableView& view) const {
    for (int i = 0; i < kSeats; ++i)
        if (view.seats[i].bet < bets_.bet[i] || (view.seats[i].act == NoMove && bets_.act[i] != NoMove)) return true;
    if (!seen_.mineCount || !view.mineCount || view.mine == last_.mine) return false;
    return !std::is_permutation(view.mine.begin(), view.mine.end(), seen_.mine.begin());   // Five-Card: only put in order
}

// Takes the hands that have become visible; what was seen once stays known. True if there was something new.
bool Round::learn(const TableView& view) {
    bool news = false;
    if (!seen_.mineCount && view.mineCount) {
        seen_.mineCount = view.mineCount;
        seen_.mine = view.mine;
        seen_.dealtOrder = false;
        news = true;
    }
    for (int i = 0; i < kSeats; ++i) {
        const Seat& seat = view.seats[i];
        if (i == seen_.me || !(seen_.alive >> i & 1) || seat.openCount == 0 || seat.openCount < seen_.openCount[i]) continue;
        if (seat.openCount == seen_.openCount[i] && seat.open == seen_.open[i]) continue;
        seen_.openCount[i] = seat.openCount;
        seen_.open[i] = seat.open;
        news = true;
    }
    return news;
}

void Round::build() {
    worlds_.clear();
    if (!(seen_.alive >> seen_.me & 1)) return;   // Kliff only watches this one
    Rng rng = seedOf(seen_).rng();
    worlds_ = buildWorlds(seen_, rng);
    for (Step& step : steps_) weigh(step);
}

// Finds the moves made since the last look, in the order of the turns, and takes over the table.
void Round::follow(const TableView& view) {
    for (int k = 0, seat = bets_.turn; k < kSeats; ++k, seat = (seat + 1) % kSeats) {
        const Seat& now = view.seats[seat];
        const Shown shown{now.act, now.bet - bets_.bet[seat]};
        if (now.act == NoMove || shown.put < 0 || bets_.out >> seat & 1) continue;
        if (now.act == bets_.act[seat] && shown.put == 0) continue;

        begun_ = true;
        bets_.turn = static_cast<int8_t>(seat);
        if (bets_.money[seat] > 0) {   // in a replay the turn can come to a player who is all in: he decides nothing
            note(Note::Moved, seat, shown);
            if (seat != seen_.me) weigh(steps_.emplace_back(Step{bets_, seat, shown}));
        }
        bets_.pot += shown.put;
        bets_.bet[seat] += shown.put;
        bets_.money[seat] -= shown.put;
        bets_.act[seat] = shown.move;
        if (shown.move == Fold) bets_.out |= static_cast<SeatMask>(1 << seat);
        if (shown.move != Check) bets_.canCheck = false;
    }
    if (view.phase != Phase::Bet) return;   // the pot and the bets may be cleared already
    begun_ |= view.fresh;
    bets_ = betsOf(view);
    if (!begun_) bets_.canCheck = true;   // for the first seconds the table has it from the round before
}

// Multiplies the weight of every world by the chance of this move in it. The sum is kept at 1: in a long round it would come to nothing.
void Round::weigh(Step& step) {
    weights_.resize(worlds_.size());
    double sum = 0;
    for (size_t i = 0; i < worlds_.size(); ++i) {
        const World& world = worlds_[i];
        weights_[i] = world.weight;
        if (world.weight > 0) weights_[i] *= likelihood(seen_.game, step.before, step.seat, world.hands, minds_[step.seat], step.shown);
        sum += weights_[i];
    }
    if (sum > 0) {
        for (size_t i = 0; i < worlds_.size(); ++i) worlds_[i].weight = weights_[i] / sum;
    } else if (!worlds_.empty() && !std::exchange(step.impossible, true)) {
        note(Note::Impossible, step.seat, step.shown, step.before);
    }
}

void Round::note(Note::Kind kind, int seat, Shown shown, const Bets& before) { notes_.push_back({kind, seat, shown, before}); }

bool Round::ready() const { return stage_ == Stage::Betting && !worlds_.empty() && !(bets_.out >> seen_.me & 1); }
std::span<const World> Round::worlds() const { return worlds_; }
const Bets& Round::bets() const { return bets_; }
const std::array<int, kSeats>& Round::minds() const { return minds_; }
std::vector<Round::Note> Round::takeNotes() { return std::exchange(notes_, {}); }

Advice Round::advise(uint8_t allowedMoves) {
    if (!ready()) return {};
    Seed seed = seedOf(seen_);
    seed << bets_.pot << bets_.bet << bets_.money << bets_.act << bets_.out << bets_.ante << bets_.base;
    seed << bets_.canCheck << bets_.fresh << bets_.turn << minds_;
    Rng rng = seed.rng();
    return choose(seen_.game, bets_, worlds_, minds_, allowedMoves, seen_.me, rng);
}

}  // namespace rg
