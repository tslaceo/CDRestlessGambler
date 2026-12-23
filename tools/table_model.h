#pragma once
// A gambling table without the game, to play whole games in a program. It deals, keeps the money and moves for the opponents by the
// rules in mod/src/rules, and shows the same pictures in the same order as the game. The player in seat 0 is Kliff: he gets only
// a TableView, made of his own hand and of what lies open.
#include <algorithm>
#include <bit>
#include <span>
#include <stdexcept>
#include <utility>

#include "advice/round.h"
#include "rules/hands.h"
#include "table/cheat.h"
#include "table/reader.h"

namespace rg {

// The winner takes the pot. Who is still in and has bet more than the winner gets the difference back.
inline void payOut(Bets& b, int winner) {
    for (int i = 0; i < kSeats; ++i) {
        const int64_t surplus = b.bet[i] - b.bet[winner];
        if (b.out >> i & 1 || surplus <= 0) continue;
        b.money[i] += surplus;
        b.pot -= surplus;
    }
    b.money[winner] += std::exchange(b.pot, 0);
    b.bet = {};
}

// A caught cheater: all bets go back and his money is split between the others at the table. Returns what could not be split.
inline int64_t splitMoney(Bets& b, int cheater, SeatMask here) {
    for (int i = 0; i < kSeats; ++i) b.money[i] += std::exchange(b.bet[i], 0);
    const int64_t money = std::exchange(b.money[cheater], 0);
    const int others = std::popcount(here) - 1;
    for (int i = 0; i < kSeats; ++i)
        if (i != cheater && here >> i & 1) b.money[i] += money / others;
    return money % others;
}

class TableModel {
public:
    // One mind per opponent, 1 to 3 of them, in percent.
    TableModel(Game game, std::span<const int> minds, uint64_t seed) : game_(game), rng_{seed} {
        const int opponents = static_cast<int>(minds.size());
        if (opponents < 1 || opponents >= kSeats) throw std::invalid_argument("a table has 1 to 3 opponents");
        static constexpr int64_t kAntes[] = {100, 400, 200}, kStart[] = {1500, 15000, 2500};
        bets_.base = bets_.ante = kAntes[static_cast<size_t>(game)];
        bets_.money[0] = kStart[static_cast<size_t>(game)];
        here_ = 1;
        for (int k = 0; k < opponents; ++k) {
            const int seat = k + (opponents == 3 ? 1 : 2);   // where the game puts them
            here_ |= bit(seat);
            minds_[seat] = minds[k];
            bets_.money[seat] = game == Game::Duo ? 1500 : game == Game::FiveCard ? 15000 + rng_.below(3000) : 2900 + rng_.below(100);
        }
        do first_ = static_cast<int8_t>(rng_.below(kSeats));
        while (!(here_ >> first_ & 1));
        clear();
    }

    bool goesOn() const { return bets_.money[0] >= bets_.base && here_ != 1; }
    int64_t money(int seat) const { return bets_.money[seat]; }
    int64_t lost() const { return lost_; }     // left the table with an opponent who could not pay the ante, or could not be split
    int rounds() const { return rounds_; }
    int bettings() const { return bettings_; }
    int replays() const { return replays_; }
    const Bets& bets() const { return bets_; }

    // Everything Kliff can see.
    TableView view() const {
        TableView v{};
        v.game = game_;
        v.gameId = 1;
        v.phase = phase_;
        v.step = 4;                            // cards: dealt; dice: the thrower looks under his cup
        v.turn = phase_ == Phase::Roll ? thrower_ : bets_.turn;
        v.first = first_;
        v.winner = winner_;
        v.pot = bets_.pot;
        v.ante = bets_.ante;
        v.base = bets_.base;
        v.canCheck = settled_ ? bets_.canCheck : oldCanCheck_;
        v.fresh = settled_ && bets_.fresh;
        uint32_t order = 0;
        for (int i = 0; i < kSeats; ++i) {
            if (!(here_ >> i & 1)) continue;
            Seat& seat = v.seats[i];
            seat.here = true;
            seat.folded = bets_.out >> i & 1;
            seat.money = bets_.money[i];
            seat.bet = bets_.bet[i];
            seat.act = bets_.act[i];
            seat.mind = minds_[i];
            seat.order = order++;
            if (!(holding_ >> i & 1)) continue;
            if (i == 0) {
                v.mine = settled_ && game_ == Game::FiveCard ? arranged(pieces_[0]) : pieces_[0];
                v.mineCount = static_cast<uint8_t>(handSize());
            } else if (game_ == Game::Dice) {
                seat.open = {pieces_[i][0], pieces_[i][1]};
                seat.openCount = 2;
            } else if (settled_) {
                seat.open[0] = pieces_[i][openAt_[i]];
                seat.openCount = 1;
            }
        }
        return v;
    }
    CheatMarks marks() const {
        CheatMarks marks;
        if (phase_ == Phase::Roll && cheaters_ >> thrower_ & 1) marks.dice = thrower_;
        return marks;
    }

    // ---- A round, step by step; playRound() below goes through them.

    void ante() {
        phase_ = game_ == Game::Dice ? Phase::Roll : Phase::Deal;
        thrower_ = -1;
        bets_.ante = bets_.base;
        bets_.pot = 0;                         // after a catch it still stands there
        bets_.out = static_cast<SeatMask>(~here_ & 0b1111);
        for (int i = 0; i < kSeats; ++i) {
            if (!(here_ >> i & 1)) continue;
            bets_.bet[i] = bets_.base;
            bets_.money[i] -= bets_.base;
            bets_.pot += bets_.base;
        }
        ++rounds_;
    }

    void deal() {
        holding_ = 0;
        cheaters_ = 0;
        std::array<uint8_t, 40> deck;
        const int sticks = game_ == Game::Duo ? 20 : 40;
        for (int i = 0; i < sticks; ++i) deck[i] = static_cast<uint8_t>(i);
        int dealt = 0;
        for (int seat = 0; seat < kSeats; ++seat) {
            if (bets_.out >> seat & 1) continue;
            if (game_ == Game::Dice) {
                throwDice(seat);
                continue;
            }
            for (int i = 0; i < handSize(); ++i, ++dealt) {
                std::swap(deck[dealt], deck[dealt + rng_.below(sticks - dealt)]);
                pieces_[seat][i] = deck[dealt];
            }
            openAt_[seat] = game_ == Game::Duo ? 0 : static_cast<uint8_t>(rng_.below(5));
            holding_ |= bit(seat);
        }
        lookAtHands();
    }

    // Dice: the turn to throw goes on. False: everybody has thrown.
    bool nextThrow() {
        if (game_ != Game::Dice) return false;
        for (int seat = thrower_ < 0 ? first_ : (thrower_ + 1) % kSeats; thrower_ < 0 || seat != first_; seat = (seat + 1) % kSeats) {
            thrower_ = static_cast<int8_t>(seat);
            if (bets_.out >> seat & 1) continue;
            holding_ |= bit(seat);
            return true;
        }
        return false;
    }

    // The first picture of the bets still has some of the last ones in it, and the opponents' sticks are not turned over yet.
    void beginBets() {
        phase_ = Phase::Bet;
        bets_.canCheck = bets_.fresh = true;
        bets_.done = over(bets_);
        bets_.turn = first_;
        while (!bets_.done && (bets_.out >> bets_.turn & 1 || bets_.money[bets_.turn] == 0)) bets_.turn = static_cast<int8_t>((bets_.turn + 1) % kSeats);
        ++bettings_;
    }
    void settle() { settled_ = true; }

    Move opponentsMove() {
        const Chances chances = decide(game_, bets_, bets_.turn, hands_, minds_[bets_.turn]);
        double left = rng_.unit();
        Move move = Fold;
        for (int i = 0; i < kMoves; ++i) {
            if (chances[i] <= 0) continue;
            move = static_cast<Move>(i);
            if ((left -= chances[i]) < 0) break;
        }
        return move;
    }
    void act(Move decision) {
        const int seat = bets_.turn;
        const Move written = shown(bets_, seat, decision).move;
        bets_ = apply(bets_, seat, decision);
        bets_.act[seat] = written;
    }

    void open() { phase_ = Phase::Open; }
    SeatMask won() const { return winners(game_, hands_, static_cast<SeatMask>(~bets_.out & 0b1111)); }

    // A tie: the pot and the bets stay, and only the tied get new hands.
    void regame() { phase_ = Phase::Regame; }
    void replay(SeatMask tied) {
        phase_ = game_ == Game::Dice ? Phase::Roll : Phase::Deal;
        thrower_ = -1;
        bets_.ante = std::max(bets_.ante, *std::max_element(bets_.bet.begin(), bets_.bet.end()));
        bets_.out = static_cast<SeatMask>(~tied & 0b1111);
        for (int i = 0; i < kSeats; ++i)
            if (tied >> i & 1) bets_.act[i] = bets_.money[i] ? NoMove : AllIn;
        if (game_ != Game::Dice) first_ = static_cast<int8_t>(std::countr_zero(tied));   // dice: the same one as before
        forget();
        ++replays_;
    }

    void pay(int winner) {
        payOut(bets_, winner);
        phase_ = Phase::Result;
        winner_ = first_ = static_cast<int8_t>(winner);
        clear();
    }
    // The one who has just thrown is caught cheating.
    void caught() { phase_ = Phase::Caught; }
    void punish() {
        lost_ += splitMoney(bets_, thrower_, here_);
        here_ &= static_cast<SeatMask>(~bit(thrower_));
        do first_ = static_cast<int8_t>(rng_.below(kSeats));
        while (!(here_ >> first_ & 1));
        clear();
    }
    // Between two rounds. Who cannot pay the ante stands up.
    void ready() {
        phase_ = Phase::Ready;
        winner_ = -1;
        for (int i = 1; i < kSeats; ++i) {
            if (bets_.money[i] >= bets_.base) continue;
            lost_ += std::exchange(bets_.money[i], 0);
            here_ &= static_cast<SeatMask>(~bit(i));
        }
        clear();
    }

protected:
    static constexpr double kCheats = 0.16;    // the chance that an opponent swaps his third die

    static constexpr SeatMask bit(int seat) { return static_cast<SeatMask>(1 << seat); }
    int handSize() const { return game_ == Game::Duo ? 2 : game_ == Game::FiveCard ? 5 : 3; }

    // The hands are gone, the flags of the last bets stay until the next ones settle.
    void forget() {
        if (settled_) oldCanCheck_ = bets_.canCheck;
        settled_ = false;
        holding_ = 0;
    }
    void clear() {
        forget();
        bets_.out = static_cast<SeatMask>(~here_ & 0b1111);
        bets_.act.fill(NoMove);
    }

    void throwDice(int seat) {
        auto& dice = pieces_[seat];
        do
            for (int i = 0; i < 3; ++i) dice[i] = static_cast<uint8_t>(1 + rng_.below(6));
        while (!diceHand(dice[0], dice[1], dice[2]).rank);
        if (seat == 0 || rng_.unit() >= kCheats) return;
        dice[2] = bestThirdDie(dice[0], dice[1]);
        cheaters_ |= bit(seat);
    }

    void lookAtHands() {
        for (int seat = 0; seat < kSeats; ++seat) {
            const auto& p = pieces_[seat];
            hands_[seat] = {};
            if (bets_.out >> seat & 1) continue;
            hands_[seat] = game_ == Game::Duo ? duoHand(p[0], p[1]) : game_ == Game::FiveCard ? fiveHand(p) : diceHand(p[0], p[1], p[2]);
        }
    }

    // Five-Card: the game puts the three sticks that make ten first, so that the other two count the most.
    static std::array<uint8_t, 5> arranged(const std::array<uint8_t, 5>& dealt) {
        const int best = fiveHand(dealt).rank;
        for (int i = 0; best && i < 5; ++i)
            for (int j = i + 1; j < 5; ++j) {
                std::array<uint8_t, 5> sticks;
                int n = 0;
                for (int k = 0; k < 5; ++k)
                    if (k != i && k != j) sticks[n++] = dealt[k];
                sticks[3] = dealt[i], sticks[4] = dealt[j];
                if (fiveHand(sticks).blind == best) return sticks;
            }
        return dealt;
    }

    Game game_;
    Rng rng_;
    Phase phase_ = Phase::Ready;
    Bets bets_;
    SeatMask here_ = 0;
    std::array<int, kSeats> minds_{};
    int8_t first_ = 0, winner_ = -1, thrower_ = -1;
    bool settled_ = false, oldCanCheck_ = true;
    int64_t lost_ = 0;
    int rounds_ = 0, bettings_ = 0, replays_ = 0;

    std::array<std::array<uint8_t, 5>, kSeats> pieces_{};   // sticks or dice as dealt
    std::array<uint8_t, kSeats> openAt_{};                  // which stick everybody sees
    SeatMask holding_ = 0;                                  // who has his hand already
    SeatMask cheaters_ = 0;
    Hands hands_{};                                         // what the pieces are worth
};

// ---- The player. He has see(view) for every picture, accuse(view, marks) while an opponent looks under his cup, and move(view).

template <class Kliff>
void playRound(TableModel& table, Kliff& kliff) {
    constexpr int kMostReplays = 50;
    const auto show = [&] { kliff.see(table.view()); };
    table.ante();
    for (int replay = 0;; ++replay) {
        show();
        table.deal();
        while (table.nextThrow()) {
            show();
            if (!kliff.accuse(table.view(), table.marks())) continue;
            table.caught(), show();
            table.punish(), table.ready(), show();
            return;
        }
        table.beginBets(), show();
        table.settle(), show();
        while (!table.bets().done) {
            table.act(table.bets().turn == 0 ? kliff.move(table.view()) : table.opponentsMove());
            show();
        }
        table.open(), show();
        const SeatMask won = table.won();
        if (std::has_single_bit(won) || replay == kMostReplays) {
            table.pay(std::countr_zero(won)), show();
            table.ready(), show();
            return;
        }
        table.regame(), show();
        table.replay(won);
    }
}

// Plays until Kliff or everybody else is out of money. True if he has got it all.
template <class Kliff>
bool playGame(TableModel& table, Kliff& kliff) {
    constexpr int kMostRounds = 1000;
    while (table.goesOn() && table.rounds() < kMostRounds) playRound(table, kliff);
    return !table.goesOn() && table.money(0) >= table.bets().base;
}

// Kliff who does what the mod says.
struct Follower {
    bool accuses = false;
    Round round;
    int64_t refused = 0;                       // the advice was not possible, or the mod was wrong about what is
    int64_t impossible = 0, dealt = 0, replays = 0;
    std::array<int64_t, kMoves> moves{};

    void see(const TableView& view) {
        round.see(view);
        for (const Round::Note& note : round.takeNotes()) {
            impossible += note.kind == Round::Note::Impossible;
            dealt += note.kind == Round::Note::Dealt;
            replays += note.kind == Round::Note::Replay;
        }
    }
    bool accuse(const TableView& view, const CheatMarks& marks) const { return accuses && accusable(view, marks) == view.turn; }
    Move move(const TableView& view) {
        const bool canCheck = round.bets().canCheck;
        const Move move = round.advise(static_cast<uint8_t>(canCheck ? 0b111111 : 0b111111 & ~(1 << Check))).move;
        if (canCheck != view.canCheck || move == NoMove) ++refused;
        ++moves[move == NoMove ? Call : move];
        return move == NoMove || (move == Check && !view.canCheck) ? Call : move;
    }
};

}  // namespace rg
