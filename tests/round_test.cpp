// Watching a round: tables built by hand and played on as the game would do it, then every recorded game.
#include "advice/round.h"

#include <algorithm>
#include <map>
#include <memory>
#include <numeric>
#include <set>

#include "../tools/thread_time.h"
#include "check.h"
#include "fake_table.h"
#include "rules/hands.h"

using namespace fake;

namespace {

constexpr uint8_t kAllMoves = (1 << kMoves) - 1;
constexpr uint8_t bit(Move move) { return static_cast<uint8_t>(1 << move); }

// A table and the Round that watches it. Kliff sits in seat 0.
struct Play {
    FakeTable t;
    ShownSticks sticks;
    Round round;
    int made = 0;         // moves in this betting
    bool done = false;    // the betting is over

    explicit Play(Game game) : t(game) { t.phase(Phase::Deal); }

    TableView view() const {
        TableView v = t.read().view;
        sticks.fill(v);
        return v;
    }
    void see() { round.see(view()); }

    // Everybody pays the ante before the deal.
    void pay(int64_t ante) {
        const TableView before = t.read().view;
        int64_t pot = 0;
        for (int i = 0; i < kSeats; ++i)
            if (before.seats[i].here) t.bet(i, ante, NoMove).money(i, before.seats[i].money - ante), pot += ante;
        t.pot(pot).stakes(ante, static_cast<uint32_t>(ante));
    }
    // Everybody has paid the ante and the bets begin; `first` moves first.
    void bets(int first, int64_t ante) {
        int64_t pot = 0;
        for (int i = 0; i < kSeats; ++i)
            if (t.read().view.seats[i].here) t.bet(i, ante, NoMove), pot += ante;
        t.pot(pot).stakes(ante, static_cast<uint32_t>(ante)).canCheck(true).first(first).turn(first).moves(made = 0).phase(Phase::Bet);
    }
    // The seat on turn makes a move, and the table records it like the game does. Nobody has looked yet.
    void act(Move decision) {
        const Bets before = betsOf(t.read().view);
        const int seat = before.turn;
        const Bets after = apply(before, seat, decision);
        t.bet(seat, after.bet[seat], shown(before, seat, decision).move).money(seat, after.money[seat]).pot(after.pot).canCheck(after.canCheck);
        if (!after.done) t.turn(after.turn).moves(++made);
        done = after.done;
    }
    void move(Move decision) { act(decision), see(); }
};

// One opponent, on seat 2 with an open stick; the deal has been seen.
std::unique_ptr<Play> duoForTwo(uint8_t a, uint8_t b, uint8_t open, int mind = 60) {
    auto p = std::make_unique<Play>(Game::Duo);
    p->t.sit(2, 1500, mind).hand(0, {a, b}).hand(2, {open, duo(5)});
    p->see();
    return p;
}

double total(std::span<const World> worlds) {
    return std::accumulate(worlds.begin(), worlds.end(), 0.0, [](double sum, const World& w) { return sum + w.weight; });
}
// The share of the weight where Kliff alone has the best hand.
double ahead(const Round& round, Game game, SeatMask alive) {
    double sum = 0;
    for (const World& w : round.worlds())
        if (winners(game, w.hands, alive) == 1) sum += w.weight;
    return sum / total(round.worlds());
}
bool evenWeights(std::span<const World> worlds) {
    return !worlds.empty() && std::all_of(worlds.begin(), worlds.end(), [&](const World& w) { return w.weight == worlds[0].weight; });
}

std::string text(std::span<const World> worlds) {
    std::string s;
    for (const World& w : worlds) {
        s += check::show(w.weight);
        for (const Hand& h : w.hands) s += " " + std::to_string(h.rank) + "/" + std::to_string(h.blind) + "/" + std::to_string(h.warden + 4 * h.judge + 8 * h.exec);
        s += "\n";
    }
    return s;
}
std::string text(const Bets& b) {
    std::string s = "pot " + std::to_string(b.pot) + " ante " + std::to_string(b.ante) + " base " + std::to_string(b.base) + " check " +
                    std::to_string(b.canCheck) + " turn " + std::to_string(b.turn) + " out " + std::to_string(b.out);
    for (int i = 0; i < kSeats; ++i) s += " / " + std::to_string(b.bet[i]) + " " + std::to_string(b.money[i]) + " " + std::to_string(b.act[i]);
    return s;
}
std::string text(const Advice& a) {
    std::string s = std::to_string(a.move) + " " + std::to_string(a.percent);
    for (double v : a.value) s += " " + check::show(v);
    return s;
}
// "Dealt, Moved 2 Raise 200"
std::string text(const std::vector<Round::Note>& notes) {
    static const char* const kinds[] = {"Dealt", "Moved", "Impossible", "Replay", "Ended"};
    static const char* const moves[] = {"Fold", "Check", "Call", "Raise", "Half", "AllIn", "-"};
    std::string s;
    for (const Round::Note& n : notes) {
        s += (s.empty() ? "" : ", ") + std::string(kinds[n.kind]) + " " + std::to_string(n.seat);
        if (n.kind == Round::Note::Moved || n.kind == Round::Note::Impossible) s += std::string(" ") + moves[n.shown.move] + " " + std::to_string(n.shown.put);
    }
    return s;
}
std::string notes(Round& round) { return text(round.takeNotes()); }

}  // namespace

TEST(nothing_seen_yet) {
    Round round;
    CHECK(!round.ready());
    CHECK(round.worlds().empty());
    CHECK_EQ(round.advise(kAllMoves).move, NoMove);
    CHECK_EQ(notes(round), "");
}

TEST(worlds_are_built_when_the_bets_begin) {
    auto p = duoForTwo(duo(3, 1), duo(8, 1), duo(4));
    CHECK(!p->round.ready());
    p->bets(0, 100);
    p->see();
    CHECK(p->round.ready());
    CHECK_EQ(p->round.worlds().size(), 17u);
    CHECK(evenWeights(p->round.worlds()));
    CHECK_EQ(p->round.minds()[2], 60);
    CHECK_EQ(p->round.minds()[0], 0);
    CHECK_EQ(text(p->round.bets()), "pot 200 ante 100 base 100 check 1 turn 0 out 10 / 100 1500 6 / 0 0 6 / 100 1500 6 / 0 0 6");
    CHECK_EQ(p->round.advise(kAllMoves).percent, 100);                      // the best hand there is
    CHECK_EQ(notes(p->round), "Dealt -1");
    CHECK_EQ(notes(p->round), "");
}

TEST(joined_in_the_middle) {
    for (Game game : {Game::Duo, Game::FiveCard, Game::Dice}) {
        Play p(game);
        const int64_t ante = game == Game::Duo ? 100 : game == Game::FiveCard ? 400 : 200;
        p.t.money(0, 20 * ante).sit(1, 20 * ante, 60).sit(3, 20 * ante, 70);
        if (game == Game::Duo) p.t.hand(0, {duo(2), duo(5)}).hand(1, {duo(4), duo(9, 1)}).hand(3, {duo(10), duo(1, 1)});
        if (game == Game::FiveCard) p.t.hand(0, {five(2), five(3), five(5), five(7), five(8)}).hand(1, {1, 2, 3, 5, 6}).hand(3, {11, 13, 15, 17, 18});
        if (game == Game::Dice) p.t.hand(0, {4, 4, 3}).hand(1, {2, 2, 5}).hand(3, {5, 1, 1});
        p.bets(1, ante);
        p.act(Raise);
        p.act(Call);
        p.see();                                                            // the first look: both have moved, Kliff is on turn
        CHECK(p.round.ready());
        CHECK_EQ(notes(p.round), "Dealt -1");
        CHECK_EQ(p.round.bets().turn, 0);
        CHECK(!p.round.bets().canCheck);
        if (game != Game::Dice) CHECK(evenWeights(p.round.worlds()));       // for dice the weights are the chances of the hidden die
        std::set<int> orders;
        for (const World& w : p.round.worlds()) orders.insert(w.hands[0].blind);
        CHECK_EQ(orders.size(), game == Game::FiveCard ? 2 : 1);            // the order he was dealt his five in is not known
        const Advice advice = p.round.advise(kAllMoves & ~bit(Check));
        CHECK(advice.move != NoMove && advice.move != Check);
        CHECK(advice.percent >= 1 && advice.percent <= 99);

        const std::string before = text(p.round.worlds());                  // from here on it goes as usual
        p.move(Raise);
        CHECK_EQ(text(p.round.worlds()), before);
        p.move(Fold);
        CHECK(text(p.round.worlds()) != before);
        CHECK_EQ(notes(p.round), "Moved 0 Raise " + std::to_string(4 * ante) + ", Moved 1 Fold 0");
        CHECK(p.round.advise(kAllMoves).move != NoMove);
    }
}

TEST(replay_counts_only_the_tied) {
    Play p(Game::Dice);
    p.t.sit(1, 2900, 30).sit(2, 2900, 30).sit(3, 2900, 30);
    p.t.hand(0, {3, 3, 4}).hand(1, {5, 5, 4}).hand(2, {2, 2, 1}).hand(3, {6, 6, 3}).phase(Phase::Roll);
    p.see();
    p.bets(2, 200);
    p.see();
    if (!CHECK(p.round.ready())) return;
    CHECK(p.round.worlds()[0].hands[3].rank != 0);
    p.move(Raise);
    p.move(Fold);
    p.move(Call);
    p.move(Call);
    CHECK_EQ(notes(p.round), "Dealt -1, Moved 2 Raise 400, Moved 3 Fold 0, Moved 0 Call 400, Moved 1 Call 400");
    p.t.phase(Phase::Open);
    p.see();
    p.t.phase(Phase::Regame);
    p.see(), p.see();
    CHECK(!p.round.ready());
    // Kliff and seat 1 throw again, seat 2 has lost.
    p.t.phase(Phase::Roll).folded(2).bet(0, 600, NoMove).bet(1, 600, NoMove).hand(0, {4, 4, 6}).hand(1, {6, 5, 5});
    p.t.stakes(600, 200).canCheck(true).turn(0).moves(0);
    p.see();
    p.t.phase(Phase::Bet);
    p.see();
    CHECK_EQ(notes(p.round), "Replay -1, Dealt -1");
    CHECK(p.round.ready());
    CHECK_EQ(text(p.round.bets()), "pot 2000 ante 600 base 200 check 1 turn 0 out 12 / 600 1100 6 / 600 2500 6 / 600 2500 3 / 200 2900 0");
    CHECK_NEAR(total(p.round.worlds()), 1.0, 1e-9);
    std::set<int> theirs;
    for (const World& w : p.round.worlds()) {
        CHECK_EQ(w.hands[0].rank, diceHand(4, 4, 6).rank);
        CHECK(w.hands[2].rank == 0 && w.hands[3].rank == 0);
        theirs.insert(w.hands[1].rank);
    }
    CHECK(theirs == (std::set<int>{diceHand(6, 5, 4).rank, diceHand(6, 5, 5).rank, diceHand(6, 5, 6).rank}));
    CHECK_EQ(p.round.advise(kAllMoves).percent, percent(Game::Dice, p.round.worlds(), 0b0011, 0));
    p.move(Check);
    p.move(Raise);
    CHECK_EQ(notes(p.round), "Moved 0 Check 0, Moved 1 Raise 1200");
}

TEST(kliff_does_not_replay) {
    auto p = duoForTwo(duo(2), duo(5), duo(4));
    p->t.sit(1, 1500, 30).hand(1, {duo(6), duo(7)}).bet(0, 100, Fold);
    p->see();
    p->bets(1, 100);
    p->t.bet(0, 100, Fold);
    p->see();
    CHECK(!p->round.ready());
    CHECK_EQ(p->round.advise(kAllMoves).move, NoMove);
    p->move(Raise);
    CHECK_EQ(notes(p->round), "Dealt -1, Moved 1 Raise 200");
}

TEST(no_advice_after_kliffs_fold) {
    auto p = duoForTwo(duo(2), duo(5), duo(4));
    p->t.sit(1, 1500, 30).hand(1, {duo(6), duo(7)});
    p->bets(0, 100);
    p->see();
    CHECK(p->round.ready());
    p->move(Fold);
    CHECK(!p->round.ready());
    p->move(Raise);
    CHECK_EQ(notes(p->round), "Dealt -1, Moved 0 Fold 0, Moved 1 Raise 200");
}

// Against one opponent with the mind 60. A raise comes from a hand that is beaten; a fold mostly too.
TEST(fold_moves_weight_to_weaker_hands) {
    for (const auto& [a, b] : {std::pair{duo(3), duo(5)}, {duo(2), duo(5, 1)}, {duo(4, 1), duo(10)}, {duo(1), duo(2)}, {duo(10), duo(9)}}) {
        auto p = duoForTwo(a, b, duo(4));
        p->bets(0, 100);
        p->see();
        p->move(Check);
        const double before = ahead(p->round, Game::Duo, 0b0101);
        CHECK(before > 0.2 && before < 0.95);
        auto other = duoForTwo(a, b, duo(4));
        other->bets(0, 100);
        other->see();
        other->move(Check);
        p->move(Raise);
        CHECK(ahead(p->round, Game::Duo, 0b0101) >= 0.95);
        CHECK(p->round.advise(kAllMoves & ~bit(Check)).percent >= 95);
        other->move(Fold);
        CHECK(ahead(other->round, Game::Duo, 0b0101) > before);
    }
}

TEST(weights_follow_the_rules) {
    auto p = duoForTwo(duo(2), duo(5), duo(4));
    p->bets(2, 100);
    p->see();
    const std::vector<World> before(p->round.worlds().begin(), p->round.worlds().end());
    const Bets start = p->round.bets();
    p->move(Fold);
    double sum = 0;
    for (const World& w : before) sum += likelihood(Game::Duo, start, 2, w.hands, 60, {Fold, 0});
    CHECK(sum > 0);
    for (size_t i = 0; i < before.size(); ++i)
        CHECK_NEAR(p->round.worlds()[i].weight, likelihood(Game::Duo, start, 2, before[i].hands, 60, {Fold, 0}) / sum, 1e-12);
}

TEST(impossible_move_keeps_weights) {
    auto p = duoForTwo(duo(2), duo(5), duo(4));
    p->bets(2, 100);
    p->see();
    const std::string before = text(p->round.worlds());
    p->move(AllIn);                                                         // nobody does it with money to spare
    CHECK_EQ(text(p->round.worlds()), before);
    CHECK_EQ(notes(p->round), "Dealt -1, Moved 2 AllIn 1500, Impossible 2 AllIn 1500");
    CHECK_EQ(p->round.bets().bet[2], 1600);
    CHECK(p->round.ready());
    p->t.hand(2, {duo(4, 1), duo(5)});                                      // another stick is shown: the worlds change, the note does not come again
    p->see();
    CHECK(text(p->round.worlds()) != before);
    CHECK_EQ(notes(p->round), "");
}

// The opponents' sticks are turned over some seconds after the bets have begun, sometimes in the very frame of the first move.
TEST(late_open_stick_rebuilds) {
    const auto closed = [] {
        auto p = duoForTwo(duo(2), duo(5), duo(4));
        p->t.hand(2, {duo(4), duo(5)}, -1);
        p->bets(2, 100);
        p->see();
        return p;
    };
    const auto open = [](Play& p) { p.t.hand(2, {duo(4), duo(5)}); };

    auto known = duoForTwo(duo(2), duo(5), duo(4));
    known->bets(2, 100);
    known->see();
    CHECK_EQ(known->round.worlds().size(), 17u);

    auto first = closed();
    CHECK_EQ(first->round.worlds().size(), 18u * 17 / 2);
    CHECK(first->round.ready());
    open(*first), first->see();
    CHECK_EQ(text(first->round.worlds()), text(known->round.worlds()));
    first->move(Raise);
    known->move(Raise);
    CHECK_EQ(text(first->round.worlds()), text(known->round.worlds()));

    auto together = closed();
    open(*together), together->move(Raise);
    CHECK_EQ(text(together->round.worlds()), text(known->round.worlds()));

    auto after = closed();
    after->move(Raise);
    after->move(Call);
    known->move(Call);
    open(*after), after->see();
    CHECK_EQ(text(after->round.worlds()), text(known->round.worlds()));
    CHECK_EQ(text(after->round.advise(kAllMoves)), text(known->round.advise(kAllMoves)));
    for (const auto& p : {std::move(known), std::move(first), std::move(together), std::move(after)})
        CHECK(notes(p->round).starts_with("Dealt -1, Moved 2 Raise 200"));   // dealt once, and no move twice
}

TEST(late_open_stick_of_one_who_folded) {
    Play p(Game::Duo);
    p.t.sit(1, 1500, 60).sit(2, 1500, 60).hand(0, {duo(2), duo(5)}).hand(1, {duo(4), duo(9)}, -1).hand(2, {duo(6), duo(1)}, -1);
    p.see();
    p.bets(1, 100);
    p.see();
    p.move(Fold);
    p.t.hand(1, {duo(4), duo(9)}).hand(2, {duo(6), duo(1)});
    p.see();
    CHECK_EQ(p.round.worlds().size(), 16u * 15);                            // his fold still tells about the hands
    CHECK(!evenWeights(p.round.worlds()));
    p.t.hand(1, {duo(4), duo(9)}, -1);                                      // a stick once seen stays known
    p.see();
    CHECK_EQ(p.round.worlds().size(), 16u * 15);
}

TEST(five_card_order_is_the_dealt_one) {
    const auto blinds = [](const Round& round) {
        std::set<int> all;
        for (const World& w : round.worlds()) all.insert(w.hands[0].blind);
        return all;
    };
    const auto deal = [](Play& p) {
        p.t.sit(2, 16261, 70).sit(3, 17766, 70);
        p.t.hand(0, {five(7), five(2), five(7, 1), five(3), five(5)}).hand(2, {1, 2, 3, 4, 5}).hand(3, {30, 31, 32, 33, 34});
        p.sticks.clear();
    };
    const auto arrange = [](Play& p) {                                      // five seconds later the game puts the three that make ten in front
        p.t.hand(0, {five(2), five(3), five(5), five(7), five(7, 1)});
        const uint8_t stick[16] = {1, 1, 9, 0};
        p.sticks.show(1, 0, stick);
    };
    Play p(Game::FiveCard);
    deal(p);
    p.see();
    p.bets(2, 400);
    p.see();
    if (!CHECK(p.round.ready())) return;
    CHECK(blinds(p.round) == std::set<int>{0});                             // 7+2+7 is no ten: the opponents take him for a bust
    CHECK_EQ(p.round.worlds()[0].hands[0].rank, 21);
    arrange(p);
    p.see();
    CHECK(blinds(p.round) == std::set<int>{0});
    CHECK_EQ(notes(p.round), "Dealt -1");
    p.move(Check);
    CHECK(blinds(p.round) == std::set<int>{0});

    Play late(Game::FiveCard);                                              // the bets were on when we came
    deal(late);
    late.bets(2, 400);
    late.see();
    CHECK(blinds(late.round) == (std::set<int>{0, 21}));
    arrange(late);
    late.see();
    CHECK(blinds(late.round) == (std::set<int>{0, 21}));

    Play stuck(Game::FiveCard);                                             // a move has been made before the first look at the bets
    deal(stuck);
    stuck.pay(400);
    stuck.see();
    stuck.bets(2, 400);
    arrange(stuck);
    stuck.act(Check);
    stuck.see();
    CHECK(blinds(stuck.round) == std::set<int>{0});                         // but his hand was seen in the deal
}

// Nobody has moved, but the clock of the first turn runs: the sticks lie in order already.
TEST(five_card_order_is_not_trusted_after_a_gap) {
    const auto blinds = [](float clock, int counted, bool begun, bool inOrder) {
        Play p(Game::FiveCard);
        p.t.sit(2, 16261, 70).hand(2, {1, 2, 3, 4, 5});
        p.see();                                                            // Kliff has no sticks yet
        p.t.hand(0, {five(7), five(2), five(7, 1), five(3), five(5)});
        p.bets(2, 400);
        if (inOrder) p.t.hand(0, {five(2), five(3), five(5), five(7), five(7, 1)});
        p.t.phaseTime(clock).moves(counted).started(begun);
        p.see();
        std::set<int> all;
        for (const World& w : p.round.worlds()) all.insert(w.hands[0].blind);
        return all;
    };
    CHECK(blinds(3, 0, true, true) == (std::set<int>{0, 21}));
    Play again(Game::FiveCard);                                             // seen before the bets, but not in the deal
    again.t.sit(2, 16261, 70).hand(0, {five(2), five(3), five(5), five(7), five(7, 1)}).hand(2, {1, 2, 3, 4, 5}).phase(Phase::Regame);
    again.see();
    again.bets(2, 400);
    again.t.phaseTime(3);
    again.see();
    std::set<int> all;
    for (const World& w : again.round.worlds()) all.insert(w.hands[0].blind);
    CHECK(all == (std::set<int>{0, 21}));
    CHECK(blinds(1.04f, 4, false, false) == std::set<int>{0});              // the clock of the deal, while the bets have not begun
    CHECK(blinds(0.013f, 0, true, false) == std::set<int>{0});              // their first frame
    CHECK(blinds(0, 0, true, false) == std::set<int>{0});                   // then the clock waits for the sticks to be turned over
}

// A tie of three after a fold, one of the three all in. On the table stay the fold and the All-In, and for the first seconds the old flag.
TEST(five_card_replay_with_a_fold_and_an_all_in) {
    Play p(Game::FiveCard);
    p.t.money(0, 20000).sit(1, 15000, 60).sit(2, 600, 70).sit(3, 20000, 70);
    p.t.hand(0, {1, 5, 9, 13, 17}).hand(1, {2, 6, 10, 14, 18}).hand(2, {3, 7, 11, 15, 19}).hand(3, {21, 25, 29, 33, 37});
    p.see();
    p.bets(1, 400);
    p.see();
    for (Move move : {Fold, Raise, Call, Call}) p.move(move);               // seats 1, 2, 3, Kliff
    CHECK(p.done);
    CHECK_EQ(notes(p.round), "Dealt -1, Moved 1 Fold 0, Moved 2 AllIn 600, Moved 3 Call 600, Moved 0 Call 600");
    p.t.phase(Phase::Open), p.see();
    p.t.phase(Phase::Regame).stakes(1000, 400).bet(0, 1000, NoMove).bet(3, 1000, NoMove);
    p.see();
    p.t.phase(Phase::Deal).hand(0, {five(7), five(2), five(7, 1), five(3), five(5)}), p.see();

    p.t.phase(Phase::Bet).turn(3).moves(4).started(false).phaseTime(1.04f);
    p.see();
    if (!CHECK(p.round.ready())) return;
    const auto asDealt = [&] {
        return std::all_of(p.round.worlds().begin(), p.round.worlds().end(), [](const World& w) { return w.hands[0].blind == 0 && w.hands[0].rank == 21; });
    };
    CHECK(asDealt());
    CHECK(p.round.bets().canCheck);
    p.t.turn(0);                                                            // something changes, and the flag is still the old one
    p.see();
    CHECK(p.round.bets().canCheck);
    p.t.moves(p.made = 0).started(true).canCheck(true).phaseTime(0);
    p.see();
    CHECK(asDealt());
    CHECK_EQ(text(p.round.bets()), "pot 3400 ante 1000 base 400 check 1 turn 0 out 2 / 1000 19400 6 / 400 15000 0 / 1000 0 5 / 1000 19400 6");
    CHECK(evenWeights(p.round.worlds()));
    for (const World& w : p.round.worlds()) CHECK(w.hands[1].rank == 0 && w.hands[1].blind == 0);   // seat 1 gets no sticks
    CHECK_EQ(p.round.advise(kAllMoves).percent, percent(Game::FiveCard, p.round.worlds(), 0b1101, 0));
    p.move(Check);
    p.move(Check);
    CHECK_EQ(notes(p.round), "Replay -1, Dealt -1, Moved 0 Check 0, Moved 3 Check 0");
}

// The deal was seen, then nothing until somebody had moved: the table before his move is known, and so is the move.
TEST(first_move_missed) {
    const auto deal = [](Game game) {
        auto p = std::make_unique<Play>(game);
        p->t.money(0, 5000).sit(1, 5000, 60).sit(2, 700, 60).sit(3, 5000, 70);
        if (game == Game::Duo) p->t.hand(0, {duo(2), duo(8)}).hand(1, {duo(4), duo(9)}).hand(2, {duo(6), duo(1)}).hand(3, {duo(3), duo(7)});
        else if (game == Game::Dice) p->t.hand(0, {1, 2, 4}).hand(1, {3, 3, 5}).hand(2, {6, 1, 1}).hand(3, {2, 5, 5});
        else p->t.hand(0, {five(7), five(2), five(7, 1), five(3), five(5)}).hand(1, {1, 2, 3, 4, 5}).hand(2, {30, 31, 32, 33, 34}).hand(3, {11, 12, 15, 16, 39});
        p->pay(100);
        p->see();
        return p;
    };
    const std::vector<std::vector<Move>> missed = {{Check}, {Raise}, {Fold}, {AllIn}, {Check, Fold}, {Fold, AllIn}, {Raise, Raise, Call}, {Fold, Fold, Fold}};
    for (Game game : {Game::Duo, Game::FiveCard, Game::Dice}) {
        for (const std::vector<Move>& moves : missed) {
            const auto seen = deal(game), late = deal(game);
            seen->bets(1, 100);
            seen->see();
            for (Move move : moves) seen->move(move);
            late->bets(1, 100);
            for (Move move : moves) late->act(move);
            late->see();
            const std::string all = notes(seen->round);
            CHECK(all.find(", Moved 1 ") != std::string::npos);
            CHECK_EQ(notes(late->round), all);
            CHECK_EQ(text(late->round.bets()), text(seen->round.bets()));
            CHECK(text(late->round.worlds()) == text(seen->round.worlds()));
            CHECK_EQ(text(late->round.advise(kAllMoves)), text(seen->round.advise(kAllMoves)));
        }
    }
}

// The same in a replay: who is out or all in still has his last move on the table, and it is not told again.
TEST(first_move_of_a_replay_missed) {
    for (bool all : {true, false}) {
        Play p(Game::Duo);
        p.t.money(0, 5000).sit(1, 5000, 60).sit(2, 0, 60).sit(3, 5000, 70).hand(0, {duo(2), duo(8)});
        p.t.bet(0, 600, NoMove).bet(1, 100, Fold).bet(2, 600, AllIn).bet(3, 600, NoMove).pot(1900).stakes(600, 100).phase(Phase::Regame);
        p.see();
        p.t.phase(Phase::Deal).hand(3, {duo(3), duo(7)}).hand(2, {duo(6), duo(1)});
        p.see();
        p.t.phase(Phase::Bet).first(3).turn(3).moves(0).canCheck(true);
        if (all) p.see();
        p.act(Raise);                                                       // seat 3
        p.see();
        CHECK_EQ(notes(p.round), "Dealt -1, Moved 3 Raise 1200");
        CHECK(!evenWeights(p.round.worlds()));
    }
}

// Nothing is made up when the table does not fit to what was seen before it.
TEST(first_move_stays_unknown) {
    enum { FromTheMiddle, NotPaidYet, OtherMoney, OtherPlayers };
    for (int why : {FromTheMiddle, NotPaidYet, OtherMoney, OtherPlayers}) {
        Play p(Game::Duo);
        p.t.sit(2, 1500, 60).hand(0, {duo(2), duo(8)}).hand(2, {duo(6), duo(1)});
        if (why == NotPaidYet) p.see();
        p.pay(100);
        if (why == OtherMoney || why == OtherPlayers) p.see();
        if (why == OtherMoney) p.t.money(2, 1900);
        if (why == OtherPlayers) p.t.leave(2).sit(3, 1400, 60).hand(3, {duo(6), duo(1)});
        p.bets(why == OtherPlayers ? 3 : 2, 100);
        p.act(Raise);
        p.see();
        CHECK_EQ(notes(p.round), "Dealt -1");
        CHECK(evenWeights(p.round.worlds()));
        CHECK(!p.round.bets().canCheck);
        p.move(Call);
        CHECK_EQ(notes(p.round), "Moved 0 Call 200");
    }
}

// A folded opponent was dealt in too: his open stick is not in the deck, whether we saw him fold or came later.
TEST(stick_of_one_who_folded_stays_out_of_the_deck) {
    for (bool fromTheDeal : {true, false}) {
        Play p(Game::Duo);
        p.t.sit(1, 1500, 60).sit(2, 1500, 60).hand(0, {duo(2), duo(5)}).hand(1, {duo(9, 1), duo(4)}).hand(2, {duo(9), duo(1)});
        if (fromTheDeal) p.see();
        p.bets(1, 100);
        if (fromTheDeal) p.see();
        p.act(Fold);
        p.see();
        CHECK_EQ(p.round.worlds().size(), 16u * 15);
        for (const World& w : p.round.worlds()) CHECK(w.hands[2].rank != duoHand(duo(9), duo(9, 1)).rank);
        CHECK_EQ(p.round.advise(kAllMoves).percent, percent(Game::Duo, p.round.worlds(), 0b0101, 0));
    }
}

TEST(kliffs_moves_change_the_bets_only) {
    auto p = duoForTwo(duo(2), duo(5), duo(4));
    p->bets(2, 100);
    p->see();
    p->move(Raise);
    const std::string before = text(p->round.worlds());
    p->move(Raise);
    CHECK_EQ(text(p->round.worlds()), before);
    CHECK_EQ(notes(p->round), "Dealt -1, Moved 2 Raise 200, Moved 0 Raise 400");
    CHECK_EQ(p->round.bets().bet[0], 500);
    CHECK_EQ(p->round.bets().turn, 2);
}

TEST(several_moves_in_one_frame) {
    const auto play = [](bool everyFrame) {
        Play p(Game::Duo);
        p.t.sit(1, 1500, 30).sit(2, 1500, 60).sit(3, 1500, 70);
        p.t.hand(0, {duo(2), duo(5)}).hand(1, {duo(4), duo(9)}).hand(2, {duo(6), duo(1)}).hand(3, {duo(8), duo(1, 1)});
        p.see();
        p.bets(2, 100);
        p.see();
        for (Move move : {Check, Raise, Call, Fold}) {                      // seats 2, 3, Kliff, 1
            p.act(move);
            if (everyFrame) p.see();
        }
        p.see();
        return notes(p.round) + "\n" + text(p.round.bets()) + "\n" + text(p.round.worlds()) + text(p.round.advise(kAllMoves));
    };
    const std::string one = play(true);
    CHECK(one.starts_with("Dealt -1, Moved 2 Check 0, Moved 3 Raise 200, Moved 0 Call 200, Moved 1 Fold 0\n"));
    CHECK_EQ(play(false), one);
}

TEST(last_move_seen_together_with_the_opening) {
    auto p = duoForTwo(duo(2), duo(5), duo(4));
    p->bets(0, 100);
    p->see();
    p->move(Raise);
    p->act(Fold);
    p->t.phase(Phase::Open);
    p->see();
    CHECK_EQ(notes(p->round), "Dealt -1, Moved 0 Raise 200, Moved 2 Fold 0");
    CHECK(!p->round.ready());
    CHECK_EQ(p->round.bets().out, 0b1110);
}

TEST(every_note_comes_once) {
    auto p = duoForTwo(duo(2), duo(5), duo(4));
    const auto look = [&] { p->see(), p->see(); };
    look();
    p->bets(0, 100);
    look();
    p->act(Check), look();
    p->act(Check), look();
    p->t.phase(Phase::Open).turn(0), look();
    p->t.turn(2).winner(2), look();
    p->t.phase(Phase::Result), look();                                      // the pot is still there for a frame
    p->t.pot(0).bet(0, 0, NoMove).bet(2, 0, NoMove).money(2, 1700), look();
    p->t.phase(Phase::Ready).winner(-1), look();
    p->t.pot(200).bet(0, 100, NoMove).bet(2, 100, NoMove).phase(Phase::Deal), look();
    CHECK_EQ(notes(p->round), "Dealt -1, Moved 0 Check 0, Moved 2 Check 0, Ended 2");
    p->t.hand(0, {duo(1), duo(7)});
    p->bets(2, 100);
    look();
    CHECK_EQ(notes(p->round), "Dealt -1");
    CHECK(evenWeights(p->round.worlds()));
}

// A tie of cards may pass through the Result phase: the pot stays, so the round is not over.
TEST(a_tie_is_not_the_end) {
    auto p = duoForTwo(duo(2), duo(5), duo(4));
    p->bets(0, 100);
    p->see();
    p->move(Check);
    p->move(Check);
    for (Phase phase : {Phase::Open, Phase::Result, Phase::Regame, Phase::Deal}) p->t.phase(phase), p->see();
    p->t.hand(0, {duo(1), duo(7)}).hand(2, {duo(6), duo(5)});
    p->bets(0, 100);
    p->see();
    CHECK_EQ(notes(p->round), "Dealt -1, Moved 0 Check 0, Moved 2 Check 0, Replay -1, Dealt -1");
    CHECK(evenWeights(p->round.worlds()));
}

// For the first seconds of the bets the table still says what it said at the end of the round before.
TEST(check_is_possible_until_somebody_bets) {
    auto p = duoForTwo(duo(2), duo(5), duo(4));
    p->bets(0, 100);
    p->t.canCheck(false).moves(4).started(false);
    p->see();
    CHECK(p->round.bets().canCheck);
    Play joined(Game::Duo);
    joined.t.sit(2, 1500, 60).hand(0, {duo(2), duo(5)}).hand(2, {duo(4), duo(5)});
    joined.bets(0, 100);
    joined.t.canCheck(false).moves(4).started(false);
    joined.see();
    CHECK(joined.round.bets().canCheck);
    p->t.canCheck(true).moves(0).started(true);
    p->move(Check);
    CHECK(p->round.bets().canCheck);
    p->move(Raise);
    CHECK(!p->round.bets().canCheck);
}

// On the first frame of the bets the turn and the count of moves are still those of the deal.
TEST(the_first_frame_of_the_bets_is_half_old) {
    auto p = duoForTwo(duo(2), duo(5), duo(4));
    p->bets(2, 100);
    p->t.turn(0).moves(4).started(false);
    p->see();
    const World* const where = p->round.worlds().data();
    const std::string before = text(p->round.worlds());
    p->t.turn(2).moves(0).started(true);
    p->see();
    CHECK(p->round.bets().fresh);
    CHECK_EQ(p->round.bets().turn, 2);
    CHECK(p->round.worlds().data() == where);
    CHECK_EQ(text(p->round.worlds()), before);
    p->move(Check);
    CHECK(!p->round.bets().fresh);
    CHECK_EQ(notes(p->round), "Dealt -1, Moved 2 Check 0");
}

// In a replay the turn can come to somebody who is all in already: whatever the table writes down, he has not decided anything.
TEST(no_move_without_money) {
    for (Move empty : {Check, Call, AllIn}) {
        Play p(Game::Duo);
        p.t.sit(1, 1500, 30).sit(2, 1500, 60).hand(0, {duo(2), duo(5)}).hand(1, {duo(4), duo(9)}).hand(2, {duo(6), duo(1)});
        p.t.phase(Phase::Regame).money(2, 0).bet(2, 600, AllIn);            // the game leaves him his All-In
        p.see();
        p.bets(2, 600);
        p.t.stakes(600, 100).bet(2, 600, AllIn);
        p.see();
        const std::string before = text(p.round.worlds());
        p.t.bet(2, 600, empty).canCheck(empty == Check).moves(1).turn(0);
        p.see();
        CHECK_EQ(notes(p.round), "Dealt -1");
        CHECK_EQ(text(p.round.worlds()), before);
        CHECK_EQ(p.round.bets().canCheck, empty == Check);
        CHECK_EQ(p.round.bets().turn, 0);
        CHECK(!p.round.bets().fresh);
        CHECK(p.round.advise(kAllMoves).move != NoMove);
    }
}

TEST(weights_stay_in_range) {
    auto p = duoForTwo(duo(2), duo(5), duo(4), 70);
    p->t.money(0, int64_t{1} << 60).money(2, int64_t{1} << 60);
    p->bets(2, 100);
    p->see();
    for (int i = 0; i < 40; ++i) {
        p->move(Raise);
        CHECK_NEAR(total(p->round.worlds()), 1.0, 1e-9);
    }
    CHECK(notes(p->round).find("Impossible") == std::string::npos);
}

TEST(another_table_starts_from_nothing) {
    auto p = duoForTwo(duo(2), duo(5), duo(4));
    p->bets(2, 100);
    p->see();
    p->move(Raise);
    CHECK_EQ(notes(p->round), "Dealt -1, Moved 2 Raise 200");
    Play other(Game::FiveCard);
    other.t.sit(2, 15000, 70).gameId(77).hand(0, {1, 5, 9, 13, 17}).hand(2, {2, 6, 10, 14, 18});
    other.bets(2, 400);
    other.act(Raise);
    p->round.see(other.view());
    CHECK_EQ(notes(p->round), "Ended -1, Dealt -1");
    CHECK(evenWeights(p->round.worlds()));
    CHECK_EQ(p->round.bets().pot, 1600);
}

TEST(another_round_without_a_phase_between) {                              // the frames between were not seen
    auto p = duoForTwo(duo(2), duo(5), duo(4));
    p->bets(2, 100);
    p->see();
    p->move(Raise);
    p->t.hand(0, {duo(1), duo(7)});
    p->bets(2, 100);
    p->see();
    CHECK_EQ(notes(p->round), "Dealt -1, Moved 2 Raise 200, Ended -1, Dealt -1");
    CHECK(evenWeights(p->round.worlds()));
    CHECK_EQ(p->round.worlds()[0].hands[0].rank, duoHand(duo(1), duo(7)).rank);
}

TEST(same_picture_same_advice) {
    const auto advice = [](float time, uint16_t id, int frames, int step) {
        Play p(Game::Duo);
        p.t.sit(1, 1500, 30).sit(2, 1500, 60).sit(3, 1500, 70).gameId(id).step(step);
        p.t.hand(0, {duo(2), duo(6)}).hand(1, {duo(4), duo(9)}).hand(2, {duo(6, 1), duo(1)}).hand(3, {duo(8), duo(1, 1)});
        p.see();
        p.bets(1, 100);
        for (int i = 0; i < frames; ++i) p.t.phaseTime(time + static_cast<float>(i)), p.see();
        for (Move move : {Check, Raise, Fold}) p.move(move);
        CHECK_EQ(text(p.round.advise(kAllMoves)), text(p.round.advise(kAllMoves)));
        return text(p.round.advise(kAllMoves));
    };
    CHECK_EQ(advice(0, 5, 1, 0), advice(3.5f, 6, 40, 4));
}

// Two tables that look the same and differ in what is hidden: everything the mod works out must be the same to the last bit.
TEST(hidden_cards_change_nothing) {
    Rng rng{2026};
    int different = 0;
    for (int pair = 0; pair < 200; ++pair) {
        const Game game = static_cast<Game>(pair % 3);
        const int players = 2 + static_cast<int>(rng.below(3));
        const int sticks = game == Game::Duo ? 20 : 40, size = game == Game::Duo ? 2 : game == Game::FiveCard ? 5 : 3;
        // Kliff's hand and the first stick (two dice) of everybody are common; the rest of the opponents' hands is not.
        std::array<std::array<std::vector<uint8_t>, kSeats>, 2> hands;
        std::vector<uint8_t> deck(sticks);
        std::iota(deck.begin(), deck.end(), uint8_t{0});
        const auto draw = [&](std::vector<uint8_t>& from) {
            if (game == Game::Dice) return static_cast<uint8_t>(1 + rng.below(6));
            const size_t i = rng.below(static_cast<uint32_t>(from.size()));
            const uint8_t card = from[i];
            from.erase(from.begin() + static_cast<ptrdiff_t>(i));
            return card;
        };
        const int common = game == Game::Dice ? 2 : 1;
        for (int seat = 0; seat < players; ++seat)
            for (int k = 0; k < (seat ? common : size); ++k) {
                const uint8_t card = draw(deck);
                hands[0][seat].push_back(card), hands[1][seat].push_back(card);
            }
        for (auto& table : hands) {
            std::vector<uint8_t> rest = deck;
            for (int seat = 1; seat < players; ++seat)
                while (static_cast<int>(table[seat].size()) < size) table[seat].push_back(draw(rest));
        }
        different += hands[0] != hands[1];

        const int64_t ante = game == Game::Duo ? 100 : game == Game::FiveCard ? 400 : 200;
        const int first = static_cast<int>(rng.below(players));
        std::array<int, kSeats> minds{};
        std::array<Move, 8> moves;
        for (int seat = 1; seat < players; ++seat) minds[seat] = std::array{30, 60, 70}[rng.below(3)];
        for (Move& move : moves) move = std::array{Check, Raise, Half, Fold, Raise, AllIn}[rng.below(6)];
        const auto play = [&](const std::array<std::vector<uint8_t>, kSeats>& table) {
            Play p(game);
            std::string all;
            const auto put = [&](int seat, int open) {
                const auto& h = table[seat];
                if (size == 2) p.t.hand(seat, {h[0], h[1]}, open);
                if (size == 3) p.t.hand(seat, {h[0], h[1], h[2]});
                if (size == 5) p.t.hand(seat, {h[0], h[1], h[2], h[3], h[4]});
            };
            for (int seat = 1; seat < players; ++seat) p.t.sit(seat, 15 * ante, minds[seat]);
            for (int seat = 0; seat < players; ++seat) put(seat, -1);
            p.see();
            p.bets(first, ante);
            p.see();
            all += text(p.round.worlds());
            for (int seat = 1; seat < players; ++seat) {                    // the first stick is turned over
                put(seat, 0);
                const uint8_t card = table[seat][0];
                const uint8_t stick[16] = {card % 2 == 0, 1, static_cast<uint8_t>(card / 4 + 1), static_cast<uint8_t>(card % 4)};
                if (game == Game::FiveCard) p.sticks.show(p.t.read().view.seats[seat].order, 0, stick);
            }
            p.see();
            for (Move move : moves) {
                all += text(p.round.worlds()) + text(p.round.bets()) + "\n" + text(p.round.advise(kAllMoves)) + "\n" + notes(p.round) + "\n";
                if (p.done) break;
                p.move(move == Check && !p.view().canCheck ? Call : move);
            }
            return all;
        };
        const std::string one = play(hands[0]);
        CHECK(one.size() > 200);
        if (!CHECK(one == play(hands[1]))) return;
    }
    CHECK(different > 190);
}

TEST(nothing_new_costs_nothing) {
    Play p(Game::Duo);
    p.t.sit(1, 1500, 30).sit(2, 1500, 60).sit(3, 1500, 70);
    p.t.hand(0, {duo(2), duo(6)}).hand(1, {duo(4), duo(9)}).hand(2, {duo(6, 1), duo(1)}).hand(3, {duo(8), duo(1, 1)});
    p.see();
    p.bets(1, 100);
    p.see();
    p.move(Raise);
    TableView view = p.view();
    const World* const where = p.round.worlds().data();
    const std::string before = text(p.round.worlds());
    constexpr int kFrames = 1000000;
    const ThreadTimer timer;
    for (int i = 0; i < kFrames; ++i) {
        view.phaseTime += 0.001f;                                           // the clock runs, nothing else happens
        p.round.see(view);
    }
    CHECK(timer.ms() < 1000);   // for all of them: a microsecond each
    CHECK(p.round.worlds().data() == where);
    CHECK_EQ(text(p.round.worlds()), before);
    CHECK_EQ(notes(p.round), "Dealt -1, Moved 1 Raise 200");
}

// The dearest frame: four players of Duo, three moves made, and the sticks are turned over.
TEST(rebuilding_fits_into_a_frame) {
    std::vector<double> times;
    for (int i = 0; i < 200; ++i) {
        Play p(Game::Duo);
        p.t.sit(1, 1500, 30).sit(2, 1500, 60).sit(3, 1500, 70);
        const auto hands = [&](int open) {
            p.t.hand(0, {duo(2), duo(6)}).hand(1, {duo(4), duo(9)}, open).hand(2, {duo(6, 1), duo(1)}, open).hand(3, {duo(8), duo(1, 1)}, open);
        };
        hands(-1);
        p.see();
        p.bets(1, 100);
        p.see();
        for (Move move : {Check, Raise, Call}) p.move(move);
        hands(0);
        const TableView view = p.view();
        const ThreadTimer timer;
        p.round.see(view);
        times.push_back(timer.ms());
        CHECK_EQ(p.round.worlds().size(), 15u * 14 * 13);
    }
    std::sort(times.begin(), times.end());
    CHECK(times[189] <= 2.0);
}

// Every move in the recorded games is found, and the rules allow each one: in the worlds the mod sees, and with the true hands.
TEST(recorded_games) {
    if (!rounds()) SKIP("RG_ROUNDS is not set");
    struct Sum { int moves = 0, impossible = 0, dealt = 0, replays = 0, ended = 0; double seen = 0, truth = 0; };
    std::map<Game, Sum> sums;
    for (const char* log : {"table-20261222-003016", "table-20261222-003021", "table-20261222-003158", "table-20261222-004731", "table-20261222-005418",
                            "table-20261222-005911", "table-20261222-163352", "table-20261222-165443", "table-20261222-172643", "table-20261222-174402"}) {
        Round round;
        ShownSticks sticks;
        Hands truth{};
        bool betting = false;
        for (const Record& r : recorded(log)) {
            Sum& sum = sums[r.game];
            TableView view = FakeTable(r).read().view;
            const bool bets = view.phase == Phase::Bet;
            if (!bets) sticks.clear();
            for (const RecordedSeat& s : r.seats) {
                if (s.hand.empty() || !bets) continue;
                const auto card = [&](int i) {
                    const Bytes& piece = s.hand[i];
                    return r.game == Game::Duo ? duo(piece[2], piece[0]) : r.game == Game::FiveCard ? five(piece[2], piece[3]) : piece[2];
                };
                if (!betting) {
                    if (r.game == Game::Duo) truth[s.seat] = duoHand(card(0), card(1));
                    if (r.game == Game::FiveCard) truth[s.seat] = fiveHand({card(0), card(1), card(2), card(3), card(4)});
                    if (r.game == Game::Dice) truth[s.seat] = diceHand(card(0), card(1), card(2));
                }
                // The log does not tell which of the five sticks was on the screen: any will do.
                if (r.game == Game::FiveCard && s.hand[0][1]) sticks.show(s.order(), 0, s.hand[(r.line + s.seat) % 5].data());
            }
            sticks.fill(view);
            betting = bets;

            const std::vector<World> worlds(round.worlds().begin(), round.worlds().end());
            const Bets before = round.bets();
            round.see(view);
            int moved = 0;
            for (const Round::Note& note : round.takeNotes()) {
                sum.dealt += note.kind == Round::Note::Dealt;
                sum.replays += note.kind == Round::Note::Replay;
                sum.ended += note.kind == Round::Note::Ended;
                sum.impossible += note.kind == Round::Note::Impossible;
                if (note.kind != Round::Note::Moved || note.seat == 0) continue;
                ++moved;
                ++sum.moves;
                const auto chance = [&](const Hands& hands) { return likelihood(r.game, before, note.seat, hands, round.minds()[note.seat], note.shown); };
                double all = 0, fits = 0;
                for (const World& w : worlds) all += w.weight, fits += w.weight * chance(w.hands);
                sum.seen += fits / all;
                sum.truth += chance(truth);
                if (!CHECK(chance(truth) > 0) || !CHECK(fits > 0)) std::printf("  in %s, line %d: seat %d\n", log, r.line, note.seat);
            }
            CHECK(moved <= 1);
            if (!bets) continue;
            // Until the betting has begun, the table's own flag is a leftover of the round before.
            const bool begun = view.fresh || std::any_of(view.seats.begin(), view.seats.end(), [](const Seat& seat) { return seat.act != NoMove; });
            CHECK_EQ(round.bets().canCheck, begun ? view.canCheck : true);
            CHECK_EQ(round.bets().fresh, view.fresh);
            if (r.game == Game::FiveCard)                                   // the order of the deal is known in every round
                for (const World& w : round.worlds()) CHECK_EQ(w.hands[0].blind, truth[0].blind);
            if (round.ready()) CHECK(round.advise(kAllMoves).move != NoMove);
        }
    }
    CHECK_EQ(sums[Game::Duo].moves, 13);
    CHECK_EQ(sums[Game::FiveCard].moves, 24);
    CHECK_EQ(sums[Game::Dice].moves, 16);
    CHECK_EQ(sums[Game::Dice].replays, 1);
    for (const auto& [game, s] : sums) {
        CHECK_EQ(s.impossible, 0);
        CHECK_EQ(s.dealt, s.ended + s.replays);
        // A chance to see just this move: a wrong rule or a wrong state before the move would make it small.
        CHECK(s.seen / s.moves > 0.45);
        CHECK(s.truth / s.moves > 0.65);
    }
}
