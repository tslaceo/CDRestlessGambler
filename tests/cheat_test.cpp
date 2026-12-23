// When an opponent can be accused. A false accusation costs all the money on the table, so every recorded round is checked.
#include "table/cheat.h"

#include "check.h"
#include "fake_table.h"

using namespace fake;

namespace {

int accused(const FakeTable& t) {
    const Reading r = t.read();
    CHECK(r.ok);
    return accusable(r.view, r.marks);
}

// Lines of a log during which this seat really cheats, by what the log shows next: a stick appears in a stash after the deal,
// the third die turns into another one, the seat opens with the "false" animation, or the game itself confirms an accusation.
struct Window {
    int from, to, seat;
    bool operator==(const Window&) const = default;
};
struct Log {
    const char* name;
    std::vector<Window> cheats;
};
const Log kLogs[] = {
    // Duo
    {"table-20261222-003016", {}},
    {"table-20261222-003021", {}},
    {"table-20261222-003158", {{634, 634, 2}}},
    {"table-20261222-004731", {{4, 5, 2}}},                                                            // caught
    {"table-20261222-005418", {{154, 154, 2}, {163, 163, 2}, {165, 165, 2}, {345, 346, 2}}},           // the last one caught
    {"table-20261222-005911", {{5, 5, 2}, {7, 7, 2}, {9, 9, 2}, {11, 11, 2}, {162, 162, 2}, {164, 164, 1}}},   // lines 171-172: a false accusation
    // Five-Card
    {"table-20261222-163352", {{5, 5, 2}, {430, 431, 2}, {555, 555, 2}, {803, 803, 2}, {1116, 1116, 2}, {1556, 1556, 3}}},
    {"table-20261222-165443", {{136, 136, 2}, {362, 363, 2}, {406, 407, 2}}},                          // the last one caught
    // Banker's Dice; line 609 of the first log is Kliff's own swap
    {"table-20261222-172643", {{7, 7, 3}, {14, 15, 1}, {18, 18, 2}, {601, 601, 2}}},
    {"table-20261222-174402", {{5, 6, 1}}},                                                            // caught
};

int countAccusable(const char* log, Phase phase, int step) {
    int n = 0;
    for (const Record& line : recorded(log)) {
        const Reading r = FakeTable(line).read();
        n += r.view.phase == phase && r.view.step == step && accusable(r.view, r.marks) >= 0;
    }
    return n;
}

}  // namespace

TEST(recorded_rounds_exactly_the_real_cheats) {
    if (!rounds()) SKIP("RG_ROUNDS is not set");
    for (const Log& log : kLogs) {
        std::vector<Window> found;
        for (const Record& line : recorded(log.name)) {
            const int seat = accused(FakeTable(line));
            if (seat < 0) continue;
            if (!found.empty() && found.back().to == line.line - 1 && found.back().seat == seat) ++found.back().to;
            else found.push_back({line.line, line.line, seat});
        }
        if (CHECK(found == log.cheats)) continue;
        std::printf("  %s:", log.name);
        for (const Window& w : found) std::printf(" %d-%d seat %d;", w.from, w.to, w.seat);
        std::printf("\n");
    }
}

TEST(recorded_deals_only_after_the_roll) {
    if (!rounds()) SKIP("RG_ROUNDS is not set");
    for (const char* log : {"table-20261222-005418", "table-20261222-005911", "table-20261222-163352", "table-20261222-165443"}) {
        CHECK(countAccusable(log, Phase::Deal, 3) > 0);
        for (int step : {0, 1, 4, 5}) CHECK_EQ(countAccusable(log, Phase::Deal, step), 0);   // leftovers of the round before
    }
}

// For one frame the phase is already the next one, while the turn, the step and the marks are still from the one before.
TEST(nobody_before_the_phase_has_started) {
    for (Game game : {Game::Duo, Game::FiveCard}) {
        FakeTable t(game);
        t.sit(1, 1500, 60).sit(2, 1500, 60).phase(Phase::Deal).first(2).turn(1).step(3).mark(true);
        CHECK_EQ(accused(t.started(false)), -1);
        CHECK_EQ(accused(t.started(true)), 2);
        t.phase(Phase::Open).opens(1, true);
        CHECK_EQ(accused(t.started(false)), -1);
        CHECK(!t.read().marks.table && !t.read().marks.seat[1]);
        CHECK_EQ(accused(t.started(true)), 1);
    }
    FakeTable dice(Game::Dice);
    dice.sit(1, 2900, 30).phase(Phase::Roll).turn(1).step(4).swapped(1);
    CHECK_EQ(accused(dice.started(false)), -1);
    CHECK_EQ(dice.read().marks.dice, -1);
    CHECK_EQ(accused(dice.started(true)), 1);
}

TEST(the_dealer_cheats) {
    for (Game game : {Game::Duo, Game::FiveCard}) {
        FakeTable t(game);
        t.sit(1, 1500, 60).sit(2, 1500, 60).phase(Phase::Deal).first(2).turn(1).mark(true);
        for (int step = 0; step <= 5; ++step) CHECK_EQ(accused(t.step(step)), step == 2 || step == 3 ? 2 : -1);
        CHECK_EQ(accused(t.step(3).turn(0)), 2);       // whoever gets the stick, the dealer is the one to accuse
        CHECK_EQ(accused(t.mark(false)), -1);
        t.mark(true).first(0);                         // Kliff deals: his own cheating
        for (int step = 0; step <= 5; ++step) CHECK_EQ(accused(t.step(step)), -1);
    }
}

TEST(the_step_is_in_another_byte_in_every_game) {
    FakeTable duoTable(Game::Duo), fiveTable(Game::FiveCard);
    duoTable.sit(2, 1500, 60).phase(Phase::Deal).first(2).mark(true).step(4).put<uint8_t>(0x150, 3);
    fiveTable.sit(2, 1500, 60).phase(Phase::Deal).first(2).mark(true).step(4).put<uint8_t>(0x151, 3);
    CHECK_EQ(accused(duoTable), -1);
    CHECK_EQ(accused(fiveTable), -1);
}

TEST(only_the_one_who_opens_now) {
    for (Game game : {Game::Duo, Game::FiveCard}) {
        FakeTable t(game);
        t.sit(1, 1500, 60).sit(2, 1500, 60).phase(Phase::Open).first(1).opens(1, true);
        CHECK_EQ(accused(t), 1);
        CHECK_EQ(accused(t.opens(2, false)), -1);      // seat 1 cheated, but seat 2 opens now
        CHECK_EQ(accused(t.turn(0)), -1);              // Kliff opens
        CHECK_EQ(accused(t.mark(true)), -1);           // ... and the table still holds the mark of the one before
        CHECK_EQ(accused(t.turn(1)), 1);
        CHECK_EQ(accused(t.turn(-1)), -1);
    }
}

// Five-Card does not clear a seat's own mark: it stays through the next rounds, until that seat opens again.
TEST(a_seat_mark_of_an_older_round) {
    FakeTable t(Game::FiveCard);
    t.sit(2, 1500, 60).phase(Phase::Open).opens(2, true).putSeat<uint8_t>(2, 0x21, 0);     // +0x21: he has not opened yet
    CHECK_EQ(accused(t), -1);
    CHECK_EQ(accused(t.mark(false)), -1);
    CHECK_EQ(accused(t.putSeat<uint8_t>(2, 0x21, 1)), -1);   // he opens honestly: the table's mark is off
}

TEST(never_in_another_phase) {
    for (Game game : {Game::Duo, Game::FiveCard, Game::Dice}) {
        for (Phase phase : {Phase::Ready, Phase::Bet, Phase::Caught, Phase::Result, Phase::Regame, Phase::GameEnd}) {
            for (int step = 0; step <= 6; ++step) {
                FakeTable t(game);
                t.sit(2, 1500, 60).phase(phase).first(2).opens(2, true).swapped(2).step(step);
                CHECK_EQ(accused(t), -1);
            }
        }
    }
    CHECK_EQ(accusable(TableView{}, CheatMarks{}), -1);
    CHECK_EQ(accusable(TableView{}, CheatMarks{.table = true, .seat = {true, true, true, true}, .dice = 1}), -1);
}

TEST(a_swapped_die) {
    FakeTable t(Game::Dice);
    t.sit(1, 2900, 30).sit(2, 2900, 30).phase(Phase::Roll).turn(1).hand(1, {3, 2, 2}).swapped(1);
    for (int step = 0; step <= 6; ++step) CHECK_EQ(accused(t.step(step)), step == 4 ? 1 : -1);
    t.step(4);
    CHECK_EQ(accused(t.swapped(-1)), -1);
    CHECK_EQ(accused(t.swapped(2)), -1);               // not the one who throws
    CHECK_EQ(accused(t.swapped(0).turn(0)), -1);       // Kliff's own "Change Dice"
    CHECK_EQ(accused(t.swapped(7).turn(7)), -1);
    CHECK_EQ(accused(t.swapped(-1).turn(1).mark(true)), -1);     // the cards' flag means something else here
    CHECK_EQ(accused(t.phase(Phase::Open).opens(1, true)), -1);
}

TEST(nobody_accuses_an_empty_or_folded_seat) {
    FakeTable t(Game::Duo);
    t.sit(1, 1500, 60).sit(2, 1500, 60).phase(Phase::Open).opens(2, true);
    CHECK_EQ(accused(t), 2);
    CHECK_EQ(accused(t.folded(2)), -1);
    CHECK_EQ(accused(t.folded(2, false).leave(2)), -1);
    t.phase(Phase::Deal).step(3).first(2);
    CHECK_EQ(accused(t), -1);
}
