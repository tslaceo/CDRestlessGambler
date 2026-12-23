// Autoplay with a fake clock: when it presses, what it never presses, and when it gives the control back.
#include "autoplay.h"

#include <string>
#include <utility>
#include <vector>

#include "fake_ui.h"

using namespace rg;

namespace {

const char* name(Key key) {
    static const char* const names[] = {"None", "Check", "Call", "Raise", "Half", "AllIn", "Fold", "Start", "Back", "Accuse", "Autoplay", "Other"};
    return names[static_cast<int>(key)];
}

struct Play {   // a table for two: Kliff in seat 0, the opponent in seat 2; the clock starts at 100000 ms
    uint64_t now = 100000;
    TableView table{};
    std::vector<Row> rows;
    unsigned stamp = 1;
    uint64_t since = now;
    bool accuse = false;
    Move advice = NoMove;
    int percent = 45;
    Autoplay bot;

    Play() {
        table.phase = Phase::Ready;
        table.phaseTime = 1;
        table.winner = -1;
        table.seats[0] = {.here = true, .money = 1500};
        table.seats[2] = {.here = true, .money = 1500, .mind = 60, .order = 1};
    }
    void show(std::vector<std::pair<Key, bool>> keys) {   // new rows: the key, and whether it can be pressed
        rows.clear();
        for (const auto& [key, live] : keys) rows.push_back({key, !live, nullptr, actionOf(key), ""});
        ++stamp;
        since = now;
    }
    void turn(Move move) {   // Kliff's turn, with this advice
        table.phase = Phase::Bet;
        table.turn = 0;
        table.phaseTime = 0.1f;
        advice = move;
        show({{Key::Check, true}, {Key::AllIn, true}, {Key::Half, true}, {Key::Raise, true}, {Key::Call, false}, {Key::Fold, true}});
        step();   // the first frame with the rows is lit already
    }
    Key step() { return bot.step({now, &table, rows, stamp, since, accuse, advice, percent}); }
    // Frames for this long; says what was pressed and after how many ms: "Raise 1500". The game removes the rows after a press.
    std::string run(int ms) {
        std::string pressed;
        for (const uint64_t from = now, end = now + ms; now < end;) {
            now += 10;
            const Key key = step();
            if (key == Key::None) continue;
            pressed += (pressed.empty() ? "" : ", ") + std::string(name(key)) + " " + std::to_string(now - from);
            show({});
        }
        return pressed;
    }
};

struct On : Play {
    On() { bot.toggle(now); }
};

}  // namespace

TEST(off_at_a_new_table) {
    Play p;
    CHECK(!p.bot.on());
    CHECK_EQ(p.bot.reason(), "");
    p.show({{Key::Start, true}, {Key::Back, true}});
    CHECK_EQ(p.run(20000), "");
    p.turn(Raise);
    p.accuse = true;
    CHECK_EQ(p.run(20000), "");
}

TEST(toggle_on_and_off) {
    Play p;
    p.bot.toggle(p.now);
    CHECK(p.bot.on());
    p.bot.toggle(p.now + 16);   // the same press
    p.bot.toggle(p.now + 400);
    CHECK(p.bot.on());
    p.bot.toggle(p.now + 401);
    CHECK(!p.bot.on());
    CHECK(std::string(p.bot.reason()) != "");
    p.bot.toggle(p.now + 1000);
    CHECK(p.bot.on());
    CHECK_EQ(p.bot.reason(), "");
}

TEST(move_after_1500ms_once) {
    On p;
    p.turn(Raise);
    CHECK_EQ(p.run(1490), "");
    CHECK_EQ(p.run(100), "Raise 10");
    p.table.turn = 2;
    CHECK_EQ(p.run(9000), "");
    CHECK(p.bot.on());
}

TEST(a_new_light_is_shown_for_1500ms_too) {
    for (const bool on : {true, false}) {   // also when it changed before autoplay was turned on
        Play p;
        if (on) p.bot.toggle(p.now);
        p.turn(Raise);
        CHECK_EQ(p.run(1400), "");
        p.advice = Check;   // a stick has been turned over
        CHECK_EQ(p.run(400), "");
        if (!on) p.bot.toggle(p.now);
        CHECK_EQ(p.run(1000), "");
        p.percent = 47;   // the same move with another number
        CHECK_EQ(p.run(1500), "");
        CHECK_EQ(p.run(100), "Check 10");
    }
}

TEST(a_light_that_was_away_is_new) {   // the table did not take the moves for a moment
    On p;
    p.turn(Raise);
    CHECK_EQ(p.run(1000), "");
    p.advice = NoMove;
    CHECK_EQ(p.run(50), "");
    p.advice = Raise;
    CHECK_EQ(p.run(1500), "");
    CHECK_EQ(p.run(100), "Raise 10");
    CHECK(p.bot.on());
}

TEST(turned_on_in_the_middle_of_the_turn) {
    Play p;
    p.turn(Half);
    CHECK_EQ(p.run(1000), "");
    p.bot.toggle(p.now);
    CHECK_EQ(p.run(1000), "Half 500");
}

TEST(every_move_presses_its_key) {
    for (const Move move : {Fold, Check, Raise, Half, AllIn}) {
        On p;
        p.turn(move);
        CHECK_EQ(p.run(1600), std::string(name(keyOf(move))) + " 1500");
    }
}

TEST(accuse_after_500ms_goes_first) {
    On p;
    p.table.phase = Phase::Open;
    p.table.turn = 2;
    p.show({{Key::Accuse, true}, {Key::Start, true}});
    CHECK_EQ(p.run(1400), "");
    p.accuse = true;
    CHECK_EQ(p.run(1000), "Accuse 510");   // seen first at 10
}

TEST(accuse_waits_for_the_sign_to_last) {
    On p;
    p.table.phase = Phase::Open;
    p.show({{Key::Accuse, true}});
    for (int i = 0; i < 5; ++i) {   // a sign that comes and goes
        p.accuse = true;
        CHECK_EQ(p.run(400), "");
        p.accuse = false;
        CHECK_EQ(p.run(50), "");
    }
    p.accuse = true;
    CHECK_EQ(p.run(600), "Accuse 510");
}

TEST(accuse_sign_counts_while_off) {
    Play p;
    p.table.phase = Phase::Open;
    p.show({{Key::Accuse, true}});
    p.accuse = true;
    CHECK_EQ(p.run(1000), "");
    p.bot.toggle(p.now);
    CHECK_EQ(p.run(100), "Accuse 10");
}

TEST(accuse_needs_its_row) {
    On p;
    p.table.phase = Phase::Open;
    p.accuse = true;
    CHECK_EQ(p.run(1000), "");
    p.show({{Key::Accuse, false}});
    CHECK_EQ(p.run(1000), "");
    p.show({{Key::Accuse, true}});
    CHECK_EQ(p.run(1000), "Accuse 10");   // the sign has been there long enough
}

TEST(starts_the_round) {
    for (const Phase phase : {Phase::Ready, Phase::Result, Phase::Other}) {   // whatever the phase
        On p;
        p.table.phase = phase;
        p.show({{Key::Start, true}, {Key::Back, true}});
        CHECK_EQ(p.run(1600), "Start 1500");
        for (Seat& seat : p.table.seats) seat.bet = seat.here ? 100 : 0;
        CHECK_EQ(p.run(8000), "");   // the dice take six seconds to go on
        CHECK(p.bot.on());
    }
}

TEST(start_shown_for_long_before_turning_on) {   // the wait for the table is counted from the press, not from the rows
    Play p;
    p.show({{Key::Start, true}, {Key::Back, true}});
    CHECK_EQ(p.run(20000), "");
    p.bot.toggle(p.now);
    CHECK_EQ(p.run(1000), "Start 10");
    CHECK(p.bot.on());
    p.table.seats[0].bet = 100;
    CHECK_EQ(p.run(8000), "");
    CHECK(p.bot.on());
}

TEST(no_advice_no_move) {   // the player gets the turn back while there is time left for it
    On p;
    p.turn(NoMove);
    CHECK_EQ(p.run(1490), "");
    CHECK(p.bot.on());
    CHECK_EQ(p.run(10), "");
    CHECK(!p.bot.on());
    CHECK_EQ(p.bot.reason(), "no advice for this turn");

    On late;
    late.turn(NoMove);
    CHECK_EQ(late.run(1400), "");
    late.advice = Check;
    CHECK_EQ(late.run(1500), "");
    CHECK_EQ(late.run(100), "Check 10");
}

TEST(no_advice_needed) {   // nothing to decide: somebody else's turn, the table does not listen yet, or there are no moves to press
    On p;
    p.turn(NoMove);
    p.table.turn = 2;
    CHECK_EQ(p.run(5000), "");
    p.table.turn = 0;
    p.table.phaseTime = 0;
    CHECK_EQ(p.run(5000), "");
    p.table.phaseTime = 0.1f;
    p.show({});
    CHECK_EQ(p.run(5000), "");
    p.show({{Key::Check, false}, {Key::Other, true}});
    CHECK_EQ(p.run(5000), "");
    CHECK(p.bot.on());
}

TEST(grey_row_not_pressed) {
    On p;
    p.turn(Call);
    CHECK_EQ(p.run(5000), "");
    p.show({{Key::Check, true}, {Key::Fold, true}});   // or no such row at all
    CHECK_EQ(p.run(5000), "");
    CHECK(p.bot.on());
}

TEST(only_in_own_turn) {
    On p;
    p.turn(Raise);
    p.table.turn = 2;
    CHECK_EQ(p.run(3000), "");
    p.table.turn = 0;
    p.table.phaseTime = 0;   // the game does not listen yet
    CHECK_EQ(p.run(3000), "");
    p.table.phaseTime = 0.1f;
    p.table.phase = Phase::Open;
    CHECK_EQ(p.run(3000), "");
    p.table.phase = Phase::Bet;
    CHECK_EQ(p.run(3000), "Raise 10");
}

TEST(player_move_start_back_accuse_turn_it_off) {
    for (const Key key : {Key::Check, Key::Call, Key::Raise, Key::Half, Key::AllIn, Key::Fold, Key::Start, Key::Back, Key::Accuse}) {
        On p;
        p.turn(Raise);
        p.bot.playerPressed(key);
        CHECK(!p.bot.on());
        CHECK(std::string(p.bot.reason()) != "");
        CHECK_EQ(p.run(3000), "");
    }
}

TEST(view_hands_and_help_do_not) {
    On p;
    p.turn(Raise);
    for (const Key key : {Key::Other, Key::None, Key::Autoplay}) p.bot.playerPressed(key);
    CHECK(p.bot.on());
    CHECK_EQ(p.run(1600), "Raise 1500");
}

TEST(start_grey_3s_stops) {
    On p;
    p.show({{Key::Start, false}, {Key::Back, true}});
    CHECK_EQ(p.run(3000), "");
    CHECK(p.bot.on());
    CHECK_EQ(p.run(10), "");
    CHECK(!p.bot.on());
    CHECK(std::string(p.bot.reason()).find("Start") != std::string::npos);
}

TEST(lone_back_for_3200ms_does_not_stop) {   // this is how every table begins
    On p;
    p.show({{Key::Back, true}});
    CHECK_EQ(p.run(3200), "");
    CHECK(p.bot.on());
    p.show({{Key::Start, true}, {Key::Back, true}});
    CHECK_EQ(p.run(1600), "Start 1500");
}

TEST(lone_back_for_10s_stops) {
    On p;
    p.show({{Key::Back, true}});
    CHECK_EQ(p.run(10000), "");
    CHECK(p.bot.on());
    CHECK_EQ(p.run(10), "");
    CHECK(!p.bot.on());
    CHECK(std::string(p.bot.reason()).find("Start") != std::string::npos);
}

TEST(no_rows_at_all_do_not_stop) {   // opponents may think, roll and open for a long time
    On p;
    p.table.phase = Phase::Roll;
    p.show({});
    CHECK_EQ(p.run(120000), "");
    CHECK(p.bot.on());
}

TEST(no_opponents_left_stops) {
    On p;
    p.show({{Key::Start, true}, {Key::Back, true}});
    p.table.seats[2].here = false;
    CHECK_EQ(p.run(5000), "");
    CHECK(!p.bot.on());
    CHECK_EQ(p.bot.reason(), "no opponents left");

    On caught;   // his chair still has him, but he is out of the order of play
    caught.show({{Key::Start, true}, {Key::Back, true}});
    caught.table.seats[2].order = 0xFFFFFFFF;
    CHECK_EQ(caught.run(5000), "");
    CHECK(!caught.bot.on());
    CHECK_EQ(caught.bot.reason(), "no opponents left");
}

TEST(an_opponent_all_in_is_still_an_opponent) {
    On p;
    p.turn(Check);
    p.table.seats[2].money = 0;
    p.table.seats[2].folded = true;
    CHECK_EQ(p.run(1600), "Check 1500");
}

TEST(nothing_changed_in_2s_stops_without_a_second_press) {
    for (const bool start : {false, true}) {
        On p;
        if (start) p.show({{Key::Start, true}, {Key::Back, true}});
        else p.turn(Raise);
        CHECK_EQ(p.run(1500), start ? "Start 1500" : "Raise 1500");
        if (start) p.show({{Key::Start, true}, {Key::Back, true}});   // the rows are back, and the table is as it was
        else p.turn(Raise);
        CHECK_EQ(p.run(1990), "");
        CHECK(p.bot.on());
        CHECK_EQ(p.run(10), "");
        CHECK(!p.bot.on());
        CHECK_EQ(p.bot.reason(), "the table did not change after the press");
        CHECK_EQ(p.run(10000), "");
    }
}

TEST(accuse_waits_10s_for_the_table) {   // the game deals or looks under the cup to the end before it answers
    const auto accused = [](On& p) {
        p.table.phase = Phase::Roll;
        p.table.turn = 2;
        p.accuse = true;
        p.show({{Key::Accuse, true}});
        CHECK_EQ(p.run(510), "Accuse 510");
        p.show({{Key::Accuse, true}});   // the row is back and the sign is still there: no second press
    };
    On p;
    accused(p);
    CHECK_EQ(p.run(7720), "");   // the longest answer in the recorded games
    CHECK(p.bot.on());
    p.table.phase = Phase::Caught;
    p.accuse = false;
    p.show({});
    CHECK_EQ(p.run(20000), "");
    CHECK(p.bot.on());

    On ignored;
    accused(ignored);
    CHECK_EQ(ignored.run(9990), "");
    CHECK(ignored.bot.on());
    CHECK_EQ(ignored.run(10), "");
    CHECK(!ignored.bot.on());
    CHECK_EQ(ignored.bot.reason(), "the table did not change after the press");
}

TEST(changed_table_means_accepted) {
    void (*const changes[])(TableView&) = {
        [](TableView& t) { t.phase = Phase::Open; },
        [](TableView& t) { t.turn = 2; },
        [](TableView& t) { t.seats[0].bet += 200; },
        [](TableView& t) { t.seats[0].act = Raise; },
    };
    for (const auto change : changes) {
        On p;
        p.turn(Raise);
        CHECK_EQ(p.run(1510), "Raise 1500");
        change(p.table);
        CHECK_EQ(p.run(5000), "");
        CHECK(p.bot.on());
        p.turn(Check);   // and the next turn is played
        CHECK_EQ(p.run(1600), "Check 1500");
    }
    On p;   // the clock and the money alone do not count
    p.turn(Raise);
    CHECK_EQ(p.run(1510), "Raise 1500");
    p.table.phaseTime = 5;
    p.table.seats[2].money = 1;
    CHECK_EQ(p.run(5000), "");
    CHECK(!p.bot.on());
}

TEST(same_rows_never_pressed_twice) {
    On p;
    p.turn(Raise);
    p.now += 1500;
    CHECK_EQ(name(p.step()), "Raise");   // the rows stay, for whatever reason
    p.table.seats[0].act = Raise;
    for (int i = 0; i < 500; ++i) {
        p.now += 10;
        CHECK_EQ(name(p.step()), "None");
    }
    CHECK(p.bot.on());
    p.bot.toggle(p.now);   // off and on again: still the same rows
    p.bot.toggle(p.now + 500);
    p.now += 5000;
    CHECK_EQ(name(p.step()), "None");
    CHECK(p.bot.on());
}

TEST(table_gone_turns_off) {
    On p;
    {
        auto table = std::make_unique<TableView>(p.table);
        p.turn(Raise);
        *table = p.table;
        p.now += 1500;
        CHECK_EQ(name(p.bot.step({p.now, table.get(), p.rows, p.stamp, p.since, false, Raise, 45})), "Raise");
        std::fill_n(reinterpret_cast<unsigned char*>(table.get()), sizeof(TableView), 0xDD);
    }
    p.bot.tableGone();   // while it waits for that table to change
    CHECK(!p.bot.on());
    CHECK_EQ(p.bot.reason(), "the table is gone");
    p.show({{Key::Start, true}, {Key::Back, true}});
    CHECK_EQ(p.run(5000), "");
    p.bot.toggle(p.now);   // the next table, and nothing is left of the old press
    p.show({{Key::Start, true}, {Key::Back, true}});
    CHECK_EQ(p.run(1600), "Start 1500");

    On none;
    CHECK_EQ(name(none.bot.step({none.now, nullptr, none.rows, 1, 0, true, Raise, 45})), "None");
}

TEST(table_gone_resets_the_wait_after_accuse) {
    On p;
    p.table.phase = Phase::Open;
    p.accuse = true;
    p.show({{Key::Accuse, true}});
    CHECK_EQ(p.run(510), "Accuse 510");
    p.bot.tableGone();
    p.now += 500;
    p.bot.toggle(p.now);   // another table that looks the same, with a sign from its first frame: it has to last here, too
    p.show({{Key::Accuse, true}});
    CHECK_EQ(p.run(1000), "Accuse 510");
}

TEST(table_gone_keeps_the_first_reason) {
    On p;
    p.bot.playerPressed(Key::Back);
    const std::string why = p.bot.reason();
    p.bot.tableGone();
    p.bot.playerPressed(Key::Raise);
    CHECK_EQ(p.bot.reason(), why);
}

TEST(never_change_dice) {   // the same key without the sign is Kliff's own cheating
    On p;
    p.table.phase = Phase::Roll;
    p.show({{Key::Accuse, true}});
    CHECK_EQ(p.run(30000), "");
    p.turn(NoMove);
    p.show({{Key::Accuse, true}, {Key::Back, true}});
    CHECK_EQ(p.run(5000), "");
}

TEST(never_back) {
    for (const Move move : {NoMove, Fold, Check}) {
        On p;
        p.turn(move);
        p.show({{Key::Back, true}});
        CHECK_EQ(p.run(30000), "");
        CHECK(!p.bot.on());
    }
}

TEST(a_round_of_dice_with_the_screen) {   // Screen and Autoplay together, with the times of a real round
    FakeUi ui;
    Screen screen(ui);
    ui.screen = &screen;
    FakeView& dice = ui.view(0x0016);
    Play p;
    std::string pressed;
    const auto run = [&](int ms) {
        for (const uint64_t end = p.now + ms; p.now < end;) {
            p.now += 10;
            screen.frame(p.now);
            screen.setAutoplay(p.bot.on());
            const Key key = p.bot.step({p.now, &p.table, screen.rows(), screen.stamp(), screen.since(), p.accuse, p.advice, p.percent});
            if (key == Key::None) continue;
            pressed += (pressed.empty() ? "" : " ") + std::string(name(key));
            ui.clear(dice);
            if (key == Key::Start) p.table.seats[0].bet = p.table.seats[2].bet = 200;
            if (moveOf(key) != NoMove) p.table.seats[0].act = moveOf(key), p.table.turn = 2;
        }
    };
    ui.clear(dice);
    ui.row(dice, "CardMiniGameButtonB", "Back");
    run(500);
    p.bot.toggle(p.now);
    run(2634);
    CHECK_EQ(see(dice), "Stop Autoplay, Back");
    ui.clear(dice);
    ui.ready(dice);
    run(1500 + 5790);
    CHECK_EQ(pressed, "Start");
    p.table.phase = Phase::Roll;
    ui.clear(dice);
    run(4420);
    ui.row(dice, "CardMiniGameButtonYPress", "Change Dice");
    run(4540);
    ui.clear(dice);
    p.table.turn = 2;
    run(7220);
    ui.row(dice, "CardMiniGameButtonYPress", "Accuse");   // an honest roll
    run(4530);
    ui.clear(dice);
    CHECK_EQ(pressed, "Start");
    p.table.phase = Phase::Bet;
    p.table.turn = 0;
    p.advice = Check;
    ui.clear(dice);
    ui.turn(dice);
    run(1600);
    CHECK_EQ(pressed, "Start Check");
    p.advice = NoMove;
    run(25700);
    p.table.turn = 0;
    p.advice = Call;
    ui.turn(dice, false, true);
    run(1700);
    CHECK_EQ(pressed, "Start Check Call");
    CHECK(p.bot.on());
    CHECK_EQ(see(dice), "Stop Autoplay");
}
