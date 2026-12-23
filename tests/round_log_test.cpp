#include "round_log.h"

#include <set>

#include "check.h"
#include "fake_table.h"
#include "scratch.h"

using namespace rg;
using namespace fake;

namespace {

// Shows a table to a RoundLog, frame after frame.
struct Watch {
    TestJournal log{"round"};
    RoundLog rounds{log.journal};
    size_t read = 0;

    void see(const FakeTable& t, int frames = 3) {
        const Reading r = t.read();
        CHECK(r.ok);
        for (int i = 0; i < frames; ++i) rounds.see(r.view);
    }
    std::vector<std::string> news() {   // the lines since the last call
        std::vector<std::string> all = log.lines();
        all.erase(all.begin(), all.begin() + static_cast<long long>(read));
        read += all.size();
        return all;
    }
    std::string one() {
        const auto lines = news();
        std::string all;
        for (const std::string& line : lines) all += (all.empty() ? "" : " | ") + line;
        return all;
    }
};

}  // namespace

TEST(a_duo_round_from_start_to_end) {
    Watch w;
    FakeTable t(Game::Duo);
    t.sit(2, 1674, 60).gameId(9).first(0);
    w.see(t);
    CHECK_EQ(w.one(), "Table: Duo, game 0009, stake 1.00. Kliff sits in seat 0 with 15.00; seat 2: 16.74, skill 60");

    t.bet(0, 100, NoMove).bet(2, 100, NoMove).money(0, 1400).money(2, 1574).pot(200);
    w.see(t);
    CHECK_EQ(w.one(), "");   // still between rounds: the dealer has not begun
    t.phase(Phase::Deal);
    w.see(t);
    CHECK_EQ(w.one(), "Round 1: pot 2.00, first Kliff. Bets: Kliff 1.00, seat 2 1.00");

    t.hand(0, {duo(3, 1), duo(8)}, 1).hand(2, {duo(4), duo(9, 1)}, -1);
    w.see(t);
    CHECK_EQ(w.one(), "");   // not before the bets
    t.phase(Phase::Bet).turn(0);
    w.see(t);
    CHECK_EQ(w.one(), "Kliff's hand: red 3, yellow 8");
    t.hand(2, {duo(4), duo(9, 1)}, 0);   // the open one comes later
    w.see(t);
    CHECK_EQ(w.one(), "seat 2 shows yellow 4");

    t.bet(0, 300, Raise).money(0, 1200).pot(400).turn(2);
    w.see(t);
    CHECK_EQ(w.one(), "Kliff: Raise, puts 2.00. Pot 4.00");
    t.bet(2, 300, Call).money(2, 1374).pot(600);
    w.see(t);
    CHECK_EQ(w.one(), "seat 2: Call, puts 2.00. Pot 6.00");

    t.phase(Phase::Open).winner(0);
    w.see(t);
    CHECK_EQ(w.one(), "");
    t.phase(Phase::Result);
    w.see(t);   // a frame with the pot still there
    CHECK_EQ(w.one(), "");
    t.bet(0, 0, NoMove).bet(2, 0, NoMove).money(0, 1800).pot(0).hand(0, {}).hand(2, {});
    w.see(t);
    CHECK_EQ(w.one(), "Round 1 is over: Kliff wins. Kliff 18.00 (+3.00), seat 2 13.74 (-3.00)");
    t.phase(Phase::Ready).winner(-1);
    w.see(t);
    CHECK_EQ(w.one(), "");
}

TEST(check_and_fold_have_no_sum) {
    Watch w;
    FakeTable t(Game::Duo);
    t.sit(1, 1500, 30).phase(Phase::Bet).bet(0, 100, NoMove).bet(1, 100, NoMove).pot(200);
    w.see(t);
    w.news();
    t.bet(1, 100, Check);
    w.see(t);
    CHECK_EQ(w.one(), "seat 1: Check. Pot 2.00");
    t.bet(0, 100, Fold);
    w.see(t);
    CHECK_EQ(w.one(), "Kliff: Fold. Pot 2.00");
}

TEST(two_moves_in_one_frame_are_two_lines) {   // a slow frame
    Watch w;
    FakeTable t(Game::Dice);
    t.sit(1, 1500, 30).sit(2, 1500, 30).phase(Phase::Bet).pot(600);
    for (int i : {0, 1, 2}) t.bet(i, 200, NoMove);
    w.see(t);
    w.news();
    t.bet(1, 600, Raise).bet(2, 600, Call).pot(1400).phase(Phase::Open);
    w.see(t);
    CHECK_EQ(w.one(), "seat 1: Raise, puts 4.00. Pot 14.00 | seat 2: Call, puts 4.00. Pot 14.00");
}

TEST(dice_are_told_at_the_bets) {
    Watch w;
    FakeTable t(Game::Dice);
    t.sit(1, 1500, 30).phase(Phase::Roll).step(4).bet(0, 200, NoMove).bet(1, 200, NoMove).pot(400).hand(0, {4, 5, 6}).hand(1, {3, 3, 1});
    w.see(t);
    CHECK_EQ(w.news().size(), 2);   // the table and the round
    t.phase(Phase::Bet);
    w.see(t);
    CHECK_EQ(w.one(), "Kliff's hand: 4 5 6 | seat 1 shows 3 3");
}

TEST(the_stick_of_one_who_folds_at_once) {   // turned over in the frame of his fold: everybody sees it, and the advice counts it
    Watch w;
    FakeTable t(Game::Duo);
    t.sit(1, 1500, 30).sit(2, 1500, 60).phase(Phase::Bet).pot(300).hand(1, {duo(4), duo(9, 1)}, -1).hand(2, {duo(6), duo(1)}, -1);
    for (int i : {0, 1, 2}) t.bet(i, 100, NoMove);
    w.see(t);
    w.news();
    t.bet(1, 100, Fold).hand(1, {duo(4), duo(9, 1)}).hand(2, {duo(6), duo(1)});
    w.see(t);
    CHECK_EQ(w.one(), "seat 1 shows yellow 4 | seat 2 shows yellow 6 | seat 1: Fold. Pot 3.00");
}

TEST(a_replay_goes_on_with_the_same_round) {
    Watch w;
    FakeTable t(Game::Dice);
    t.sit(1, 1500, 30).sit(2, 1500, 30).phase(Phase::Bet).pot(1400).hand(0, {4, 4, 3}).hand(1, {5, 5, 3}).hand(2, {1, 1, 6});
    t.bet(0, 600, Raise).bet(1, 600, Call).bet(2, 200, Fold);
    w.see(t);
    w.news();
    t.phase(Phase::Regame);
    w.see(t);
    CHECK_EQ(w.one(), "");
    t.phase(Phase::Roll).stakes(600, 200).bet(0, 600, NoMove).bet(1, 600, NoMove);
    w.see(t);
    CHECK_EQ(w.one(), "A tie: Kliff, seat 1 play again. Pot 14.00, stake 6.00");
    t.phase(Phase::Bet).hand(0, {1, 2, 3}).hand(1, {5, 5, 5});
    w.see(t);
    CHECK_EQ(w.one(), "Kliff's hand: 1 2 3 | seat 1 shows 5 5");
    t.phase(Phase::Result).winner(1).pot(0);
    for (int i : {0, 1, 2}) t.bet(i, 0, NoMove);
    w.see(t);
    CHECK_EQ(w.news().size(), 1);
}

TEST(an_accusation_and_what_it_brings) {
    Watch w;
    FakeTable t(Game::FiveCard);
    t.sit(2, 16841, 70).money(0, 14600).stakes(400, 400).phase(Phase::Deal).bet(0, 400, NoMove).bet(2, 400, NoMove).pot(800).first(2);
    w.see(t);
    w.news();
    t.phase(Phase::Caught);
    w.see(t);
    CHECK_EQ(w.one(), "Accused: the game judges");
    t.money(2, 0).bet(2, 0, NoMove);
    w.see(t);
    CHECK_EQ(w.one(), "seat 2 has lost the money on the table: 168.41");
    t.phase(Phase::Ready).money(0, 32641).bet(0, 0, NoMove).pot(0);
    w.see(t);
    CHECK_EQ(w.one(), "Round 1 is over after an accusation. Kliff 326.41 (+176.41), seat 2 0.00 (-172.41)");
}

TEST(a_player_who_left_is_in_the_result) {
    Watch w;
    FakeTable t(Game::Duo);
    t.sit(2, 0, 60).phase(Phase::Bet).money(0, 0).bet(0, 1000, AllIn).bet(2, 1000, AllIn).pot(2000).winner(0);
    w.see(t);
    w.news();
    t.leave(2).phase(Phase::Result).bet(0, 0, NoMove).bet(2, 0, NoMove).pot(0).money(0, 2000);
    w.see(t);
    CHECK_EQ(w.one(), "Round 1 is over: Kliff wins. Kliff 20.00 (+10.00), seat 2 left (-10.00)");
}

TEST(seen_from_the_middle) {
    Watch w;
    FakeTable t(Game::Duo);
    t.sit(2, 1500, 60).phase(Phase::Bet).bet(0, 100, Check).bet(2, 300, Raise).pot(400).first(0).hand(0, {duo(1), duo(2, 1)}).hand(2, {duo(5, 1), duo(6)});
    w.see(t);
    const auto lines = w.news();
    if (!CHECK_EQ(lines.size(), 4)) return;
    CHECK_EQ(lines[1], "Round 1, seen from the bets on: pot 4.00, first Kliff. Bets: Kliff 1.00, seat 2 3.00");
    CHECK_EQ(lines[2], "Kliff's hand: yellow 1, red 2");
    CHECK_EQ(lines[3], "seat 2 shows red 5");
}

TEST(a_replay_without_kliff) {   // his old dice lie in front of him: they are not a new hand
    Watch w;
    FakeTable t(Game::Dice);
    t.sit(1, 1500, 30).sit(2, 1500, 30).phase(Phase::Bet).pot(1400).hand(0, {4, 4, 3}).hand(1, {5, 5, 3}).hand(2, {1, 1, 6});
    t.bet(0, 200, Fold).bet(1, 600, Call).bet(2, 600, Raise);
    w.see(t);
    t.phase(Phase::Regame);
    w.see(t);
    w.news();
    t.phase(Phase::Roll).stakes(600, 200).bet(1, 600, NoMove).bet(2, 600, NoMove);
    w.see(t);
    t.phase(Phase::Bet).hand(1, {1, 2, 3}).hand(2, {5, 5, 5});
    w.see(t);
    CHECK_EQ(w.one(), "A tie: seat 1, seat 2 play again. Pot 14.00, stake 6.00 | seat 1 shows 1 2 | seat 2 shows 5 5");
}

TEST(moves_before_the_first_look_at_the_bets) {
    enum { Dealt, Paid, NotPaid, OtherMoney };
    for (int seen : {Dealt, Paid, NotPaid, OtherMoney}) {
        Watch w;
        FakeTable t(Game::Duo);
        t.sit(1, 1400, 30).sit(2, 1400, 60).phase(seen == Dealt ? Phase::Deal : Phase::Ready).first(2).turn(0);
        if (seen == NotPaid) t.money(0, 1500).money(1, 1500).money(2, 1500);
        else t.money(0, 1400).bet(0, 100, NoMove).bet(1, 100, NoMove).bet(2, 100, NoMove).pot(300);
        w.see(t);
        w.news();
        t.money(0, seen == OtherMoney ? 3000 : 1400).money(1, 1400).bet(1, 100, NoMove);
        t.phase(Phase::Bet).turn(1).money(2, 1200).bet(2, 300, Raise).bet(0, 100, Fold).pot(500);
        w.see(t);
        const std::string round = "Round 1: pot 5.00, first seat 2. Bets: Kliff 1.00, seat 1 1.00, seat 2 3.00";
        const std::string moves = "seat 2: Raise, puts 2.00. Pot 5.00 | Kliff: Fold. Pot 5.00";
        CHECK_EQ(w.one(), seen == Dealt ? moves : seen == Paid ? round + " | " + moves : round);
    }
}

TEST(nothing_is_left_of_the_round_before) {
    Watch w;
    FakeTable t(Game::Duo);
    t.sit(2, 1400, 60).first(2).hand(0, {duo(1), duo(2, 1)}).hand(2, {duo(5, 1), duo(6)});
    const std::vector<std::vector<Phase>> rounds = {{Phase::Caught}, {Phase::Result}, {}, {Phase::Regame}, {}};
    const char* const ends[] = {" after an accusation. ", ": seat 2 wins. ", ": nobody wins. ", ": nobody wins. ", ": nobody wins. "};
    for (size_t n = 0; n < rounds.size(); ++n) {
        const std::string number = "Round " + std::to_string(n + 1);
        t.phase(Phase::Deal).bet(0, 100, NoMove).bet(2, 100, NoMove).pot(200).winner(-1);
        w.see(t);
        CHECK_EQ(w.news().back(), number + ": pot 2.00, first seat 2. Bets: Kliff 1.00, seat 2 1.00");
        t.phase(Phase::Bet);
        w.see(t);
        CHECK_EQ(w.one(), "Kliff's hand: yellow 1, red 2 | seat 2 shows red 5");
        for (Phase phase : rounds[n]) {
            t.phase(phase).winner(2);
            if (phase == Phase::Regame) t.bet(0, 0, NoMove).bet(2, 0, NoMove).pot(0);   // it ends there
            w.see(t);
        }
        t.phase(Phase::Ready).bet(0, 0, NoMove).bet(2, 0, NoMove).pot(0).winner(-1);
        w.see(t);
        CHECK(w.news().back().starts_with(number + " is over" + ends[n]));
    }
}

// The recorded games: every round begins and ends, and the opponents' moves are all there.
TEST(recorded_games_are_retold) {
    if (!rounds()) SKIP("RG_ROUNDS is not set");
    const struct { const char* name; int roundsOver, opponentsMoves; } games[] = {{"table-20261222-163352", 11, 22}, {"table-20261222-172643", 3, 16}};
    for (const auto& game : games) {
        TestJournal log("recorded");
        RoundLog told(log.journal);
        std::set<Phase> phases;
        for (const Record& line : recorded(game.name)) {
            const Reading r = FakeTable(line).read();
            if (r.ok) told.see(r.view), phases.insert(r.view.phase);
        }
        int moves = 0;
        for (const std::string& line : log.lines()) moves += line.starts_with("seat ") && line.find(". Pot ") != std::string::npos;
        CHECK_EQ(moves, game.opponentsMoves);
        CHECK_EQ(log.count(" is over"), game.roundsOver);
        CHECK(log.lines().size() < 25u * static_cast<size_t>(game.roundsOver));
    }
}
