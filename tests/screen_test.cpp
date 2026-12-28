// Screen on a fake game interface: which rows there are, which one is lit, and that no removed row is ever touched.
#include "screen.h"

#include <algorithm>
#include <utility>

#include "fake_ui.h"
#include "game/key_map.h"

#include <windows.h>   // after check.h: it defines "near" and "far"

using namespace rg;

namespace {

struct Desk {   // a Duo table's screen with nothing on it yet
    FakeUi ui;
    Screen screen{ui};
    FakeView& duo = ui.view(0x0009);
    Desk() { ui.screen = &screen; }
};

std::string keys(const Screen& screen) {
    static const char* const names[] = {"None", "Check", "Call", "Raise", "Half", "AllIn", "Fold", "Start", "Back", "Accuse", "Other"};
    std::string all;
    for (const Row& row : screen.rows()) all += (all.empty() ? "" : " ") + std::string(names[static_cast<int>(row.key)]) + (row.off ? "-" : "");
    return all;
}

void frames(Desk& d, uint64_t from, uint64_t to) {   // every 16 ms
    for (uint64_t now = from; now <= to; now += 16) d.screen.frame(now);
}

}  // namespace

TEST(one_autoplay_row_after_clear_and_phase) {
    Desk d;
    d.ui.clear(d.duo);
    d.ui.clear(d.duo);
    CHECK_EQ(see(d.duo), "");
    frames(d, 1000, 1160);
    CHECK_EQ(see(d.duo), "Autoplay");
    d.ui.clear(d.duo);   // the two messages come in different frames
    d.screen.frame(1176);
    d.ui.clear(d.duo);
    d.ui.row(d.duo, "CardMiniGameButtonB", "Back");
    frames(d, 1192, 1400);
    CHECK_EQ(see(d.duo), "Autoplay, Back");
    CHECK_EQ(d.ui.count("addRow"), 2);
}

TEST(our_row_stands_after_start) {   // the keys to hold, which have a frame, stay together: View Hands and Start
    Desk d;
    d.ui.clear(d.duo);
    d.ui.row(d.duo, "CardMiniGameButtonB", "Back");   // the first seconds at a table: no Start yet
    CHECK_EQ(see(d.duo), "Autoplay, Back");
    d.ui.clear(d.duo);
    d.ui.ready(d.duo);
    CHECK_EQ(see(d.duo), "Start, Autoplay, Back");    // it has not moved: the list grows upwards
    d.ui.clear(d.duo);
    d.ui.ready(d.duo, false);
    CHECK_EQ(see(d.duo), "Start (off), Autoplay, Back");   // a grey Start is still Start
    d.ui.clear(d.duo);
    d.ui.turn(d.duo);
    CHECK_EQ(see(d.duo).substr(0, 15), "Autoplay, Check");   // on a turn it is the first
    d.ui.clear(d.duo);
    d.ui.row(d.duo, "CardMiniGameButtonAPress", "Start");
    CHECK_EQ(see(d.duo), "Start");
    frames(d, 1000, 1160);
    CHECK_EQ(see(d.duo), "Start, Autoplay");          // nothing after Start: it comes by itself
    d.ui.row(d.duo, "CardMiniGameButtonB", "Back");
    CHECK_EQ(see(d.duo), "Start, Autoplay, Back");    // and only once
}

TEST(our_row_waits_for_quiet) {   // the game removes the rows several times in a row; ours must not blink in between
    Desk d;
    d.screen.frame(5);
    d.ui.clear(d.duo);
    d.screen.frame(5000);   // quiet is counted from the first frame after the removal
    d.screen.frame(5070);
    d.ui.clear(d.duo);
    d.screen.frame(5080);
    d.screen.frame(5159);
    CHECK_EQ(see(d.duo), "");
    d.screen.frame(5160);
    CHECK_EQ(see(d.duo), "Autoplay");
    d.ui.clear(d.duo);
    d.screen.frame(5170);
    d.ui.row(d.duo, "CardMiniGameButtonYPress", "Accuse");   // the game's row comes first: no waiting
    CHECK_EQ(see(d.duo), "Autoplay, Accuse");
}

TEST(no_blinking_in_recorded_removals) {   // milliseconds between the messages of real tables; "" is a removal
    const std::pair<int, const char*> recorded[] = {
        // Duo: the end of a round and the next deal
        {0, ""}, {14, ""}, {10503, ""}, {15, ""}, {1, "Back"}, {15, ""}, {0, "Start"}, {1, "Back"}, {2046, ""}, {1299, ""}, {5084, ""},
        {29, "Accuse"}, {5491, ""}, {45, "Accuse"}, {5630, ""}, {46, "Accuse"}, {5230, ""}, {44, "Accuse"}, {2962, ""}, {29, ""}, {3132, ""},
        // dice, half a minute later: Start is pressed, the first roll
        {30000, ""}, {1, ""}, {5777, ""}, {14, ""}, {4422, "Change Dice"}, {4537, ""},
        // Duo again: the player leaves the table
        {30000, ""}, {17, ""}, {1027, ""}, {30, ""},
    };
    Desk d;
    uint64_t now = 100000, frame = now, alone = 0;   // alone: when our row was added without a row of the game
    int added = 0;
    for (const auto& [after, label] : recorded) {
        for (now += after; frame <= now; frame += 16) {
            const int before = d.ui.count("addRow");
            d.screen.frame(frame);
            if (d.ui.count("addRow") == before) continue;
            alone = frame;
            ++added;
        }
        if (*label) {
            const std::string_view text = label;
            d.ui.row(d.duo, text == "Back" ? "CardMiniGameButtonB" : text == "Start" ? "CardMiniGameButtonAPress" : "CardMiniGameButtonYPress", label);
        } else {
            CHECK(!alone || now - alone > 500);   // it was there for a while, not for a frame or two
            d.ui.clear(d.duo);
        }
        alone = 0;
    }
    CHECK_EQ(added, 9);
    CHECK_EQ(d.ui.count("addRow"), 15);   // six more at once, before a row of the game
}

// While an accusation is judged the game shows no keys at all, not even "View Hands": it takes them away with the list of the players.
TEST(our_row_leaves_with_the_games_keys) {
    Desk d;
    d.ui.clear(d.duo);
    d.screen.setAutoplay(true);
    frames(d, 1000, 1160);
    CHECK_EQ(see(d.duo), "Stop Autoplay");
    CHECK(!d.screen.hidden());

    d.ui.clear(d.duo);   // the scene begins: a new phase first, the players a moment later
    d.screen.frame(1176);
    d.duo.players = 0;
    for (uint64_t now = 1192; now < 16'000; now += 16) {
        d.screen.frame(now);
        if (!CHECK_EQ(see(d.duo), "")) return;
        CHECK(d.screen.hidden());
    }
    CHECK_EQ(d.ui.count("addRow"), 1);

    d.duo.players = 1;   // the next round: the game removes the rows once more before it adds its own
    frames(d, 16'000, 16'048);
    d.ui.clear(d.duo);
    frames(d, 16'064, 16'096);
    CHECK_EQ(see(d.duo), "");
    d.ui.ready(d.duo);
    frames(d, 16'112, 17'000);
    CHECK_EQ(see(d.duo), "Start, Stop Autoplay, Back");
    CHECK(!d.screen.hidden());
    CHECK_EQ(d.ui.count("addRow"), 2);
}

TEST(our_row_is_taken_away_when_the_players_go_late) {   // it is on the screen again already
    Desk d;
    d.ui.clear(d.duo);
    frames(d, 1000, 1160);
    CHECK_EQ(see(d.duo), "Autoplay");
    d.duo.players = 0;
    frames(d, 1176, 5000);
    CHECK_EQ(see(d.duo), "");
    CHECK_EQ(d.ui.count("clearRows"), 1);
    d.screen.setAutoplay(true);   // no dead row gets a new label
    d.duo.players = 1;            // and it comes back without any row of the game, too
    d.screen.frame(5016);
    d.screen.frame(5079);
    CHECK_EQ(see(d.duo), "");
    d.screen.frame(5080);
    CHECK_EQ(see(d.duo), "Stop Autoplay");
    d.screen.setAutoplay(false);
    CHECK_EQ(see(d.duo), "Autoplay");
    CHECK_EQ(d.ui.count("addRow"), 2);
}

TEST(our_row_stays_beside_a_row_of_the_game) {   // before the first round the players are not shown yet, but Back is
    Desk d;
    d.duo.players = 0;
    d.ui.clear(d.duo);
    frames(d, 1000, 1500);
    CHECK_EQ(see(d.duo), "");
    CHECK(d.screen.hidden());
    d.ui.row(d.duo, "CardMiniGameButtonB", "Back");
    frames(d, 1516, 2000);
    CHECK_EQ(see(d.duo), "Autoplay, Back");
    CHECK(!d.screen.hidden());
    CHECK_EQ(d.ui.count("clearRows"), 0);
}

TEST(an_unknown_screen_is_not_hidden) {
    Desk d;
    CHECK(!d.screen.hidden());
    d.duo.players = 0;
    d.ui.clear(d.duo);
    CHECK(d.screen.hidden());
    d.ui.close(d.duo);
    d.screen.forget();
    CHECK(!d.screen.hidden());   // and nothing of the old one is touched
}

TEST(our_row_is_first_on_a_turn) {
    Desk d;
    d.ui.clear(d.duo);
    d.ui.turn(d.duo);
    d.screen.frame(16);
    CHECK_EQ(see(d.duo), "Autoplay, Check, All-in, Half-Pot, Raise, Call (off), Fold");
    CHECK_EQ(d.duo.rows[0]->action, kOwnAction);
}

// The game may read its key map while a table is open, or read it again. A row on the screen and the key that Session listens for stay one.
TEST(our_row_keeps_its_action_at_a_table) {
    Desk d;
    d.ui.ownAction = kHatAction;
    CHECK(!d.screen.autoplayAction());   // no row yet, so no key either
    d.ui.clear(d.duo);
    d.ui.ownAction = kOwnAction;
    for (int round = 0; round < 3; ++round) {
        d.ui.turn(d.duo);
        CHECK_EQ(d.duo.rows[0]->action, kHatAction);
        CHECK_EQ(d.screen.autoplayAction(), kHatAction);
        d.ui.clear(d.duo);
        frames(d, 1000, 1160);
        CHECK_EQ(d.duo.rows[0]->action, kHatAction);
        d.ui.clear(d.duo);
    }
    d.ui.turn(d.duo);
    d.screen.forget();   // the row is still there: its key stays ours
    d.ui.row(d.duo, "CardMiniGameButtonLB", "View Hands");
    CHECK_EQ(d.duo.rows[0]->action, kHatAction);
    CHECK_EQ(d.screen.autoplayAction(), kHatAction);

    FakeView& next = d.ui.view(0x0016);
    d.ui.clear(next);
    d.ui.turn(next);
    CHECK_EQ(next.rows[0]->action, kOwnAction);
    CHECK_EQ(d.screen.autoplayAction(), kOwnAction);
    d.ui.ownAction = kHatAction;
    d.screen.forget();
    CHECK_EQ(d.screen.autoplayAction(), kOwnAction);
    d.ui.clear(next);   // the same screen, but a new table, and no row of ours is left on it
    d.ui.turn(next);
    CHECK_EQ(next.rows[0]->action, kHatAction);
    CHECK_EQ(d.screen.autoplayAction(), kHatAction);
}

TEST(no_row_when_autoplay_is_removed) {
    Desk d;
    d.ui.ownAction = nullptr;
    d.ui.clear(d.duo);
    frames(d, 1000, 1160);
    CHECK_EQ(see(d.duo), "");
    d.ui.ready(d.duo);
    frames(d, 1176, 1400);
    CHECK_EQ(see(d.duo), "Start, Back");
    d.ui.clear(d.duo);
    d.duo.players = 0;   // the scene after an accusation, and back
    frames(d, 1416, 1600);
    d.duo.players = 2;
    frames(d, 1616, 1900);
    d.ui.turn(d.duo);
    d.screen.light(Key::Raise, 33);
    frames(d, 1916, 2100);
    CHECK_EQ(see(d.duo), "Check, All-in, Half-Pot, Raise [rg-lit rg-raise 33%], Call (off), Fold");
    CHECK_EQ(d.ui.count("addRow") + d.ui.count("relabel") + d.ui.count("clearRows"), 0);
    CHECK(!d.screen.autoplayAction());
}

TEST(a_row_of_the_hat_is_the_games) {
    Desk d;
    d.ui.clear(d.duo);
    d.ui.row(d.duo, kHatAction, "Look");
    CHECK_EQ(see(d.duo), "Autoplay, Look");
    CHECK_EQ(keys(d.screen), "Other");
}

TEST(our_row_reported_back_is_not_a_row_of_the_game) {
    Desk d;
    d.ui.ownRowsReported = true;
    d.ui.clear(d.duo);
    d.ui.ready(d.duo);
    d.ui.clear(d.duo);
    frames(d, 1000, 1160);
    d.ui.ready(d.duo);
    CHECK_EQ(see(d.duo), "Autoplay, Start, Back");   // it was there already; the game itself removes the rows right before Start
    CHECK_EQ(keys(d.screen), "Start Back");
}

TEST(no_second_autoplay_row_when_the_first_message_is_a_row) {   // the rows before it are unknown: ours may be there already
    Desk d;
    d.ui.row(d.duo, "CardMiniGameButtonYPress", "Accuse");
    d.screen.frame(16);
    CHECK_EQ(see(d.duo), "Accuse");
    CHECK_EQ(keys(d.screen), "Accuse");
    CHECK_EQ(d.screen.gameId(), 0x0009);
    d.ui.clear(d.duo);
    frames(d, 1000, 1160);
    CHECK_EQ(see(d.duo), "Autoplay");
}

TEST(other_minigame_untouched) {
    Desk d;
    FakeView& wrestling = d.ui.view(0x0003, false);
    d.ui.usedWidgets = true;   // even a widget that looks like ours is left as it is
    d.ui.clear(wrestling);
    d.ui.row(wrestling, "CardMiniGameButtonA", "Push");
    d.screen.light(Key::Call, 40);
    d.screen.frame(16);
    CHECK_EQ(see(wrestling), "Push [rg-allin rg-lit 88%]");
    CHECK(d.screen.rows().empty());
    CHECK_EQ(d.screen.gameId(), 0);
    CHECK_EQ(d.ui.count("addRow") + d.ui.count("+") + d.ui.count("-") + d.ui.count("text"), 0);
}

TEST(message_for_another_screen_ignored) {
    Desk d;
    FakeView& other = d.ui.view(0x0003, false);
    d.ui.clear(d.duo);
    d.ui.turn(d.duo);
    d.screen.light(Key::Raise, 33);
    const std::string before = see(d.duo);
    const unsigned stamp = d.screen.stamp();
    d.ui.clear(other);
    d.ui.ready(other);
    d.ui.clear(other);
    d.screen.frame(16);
    CHECK_EQ(see(d.duo), before);
    CHECK_EQ(d.screen.stamp(), stamp);
    CHECK_EQ(d.screen.rows().size(), 6);
    CHECK_EQ(d.screen.gameId(), 0x0009);
}

TEST(another_table_takes_over) {   // from Duo to the dice: nothing of the old screen is used
    Desk d;
    FakeView& dice = d.ui.view(0x0016);
    d.ui.clear(d.duo);
    d.ui.turn(d.duo);
    d.screen.setAutoplay(true);
    d.screen.light(Key::Raise, 33);
    d.ui.close(d.duo);
    d.ui.clear(dice);
    d.ui.turn(dice);
    d.screen.frame(16);
    CHECK_EQ(see(dice), "Autoplay, Check, All-in, Half-Pot, Raise, Call (off), Fold");
    CHECK_EQ(d.screen.gameId(), 0x0016);

    d.screen.light(Key::Raise, 33);   // and back, when a row is the first thing we hear of the other screen
    d.ui.close(dice);
    FakeView& duo = d.ui.view(0x0009);
    d.ui.turn(duo);
    CHECK_EQ(see(duo), "Check, All-in, Half-Pot, Raise, Call (off), Fold");
    CHECK_EQ(d.screen.rows().size(), 6);
    CHECK_EQ(d.screen.gameId(), 0x0009);
}

TEST(b_is_fold_only_in_a_turn) {
    Desk d;
    d.ui.clear(d.duo);
    d.ui.turn(d.duo, false, true);
    CHECK_EQ(keys(d.screen), "Check- AllIn Half Raise Call Fold");
    d.ui.clear(d.duo);
    d.ui.row(d.duo, "CardMiniGameButtonB", "Back");
    CHECK_EQ(keys(d.screen), "Back");
    d.ui.clear(d.duo);
    d.ui.ready(d.duo, false);
    CHECK_EQ(keys(d.screen), "Start- Back");
}

TEST(rows_hold_what_the_game_said) {
    Desk d;
    d.ui.clear(d.duo);
    d.ui.row(d.duo, "CardMiniGameButtonAPress", "Start", true);
    d.ui.row(d.duo, "SomethingNew", "New");
    if (!CHECK_EQ(d.screen.rows().size(), 2)) return;
    const Row &start = d.screen.rows()[0], &other = d.screen.rows()[1];
    CHECK(start.key == Key::Start && start.off);
    CHECK_EQ(start.action, "CardMiniGameButtonAPress");
    CHECK_EQ(start.label, "Start");
    CHECK(start.widget == d.duo.rows[0]);   // the next one is ours
    CHECK(other.key == Key::Other && !other.off);
    CHECK_EQ(other.action, "SomethingNew");
    CHECK(other.widget == d.duo.rows[2]);
}

TEST(stamp_and_since) {
    Desk d;
    const unsigned empty = d.screen.stamp();
    d.screen.frame(1000);
    d.ui.clear(d.duo);
    d.ui.row(d.duo, "CardMiniGameButtonAPress", "Start");
    const unsigned one = d.screen.stamp();
    CHECK(one != empty);
    CHECK_EQ(d.screen.since(), 1000);   // between frames: the last known time
    d.ui.row(d.duo, "CardMiniGameButtonB", "Back");
    const unsigned two = d.screen.stamp();
    CHECK(two != one);
    d.screen.frame(5000);   // the frame that sees the change knows better, for example after a pause
    CHECK_EQ(d.screen.since(), 5000);
    d.screen.frame(5016);
    d.screen.light(Key::Raise, 5);
    d.screen.setAutoplay(true);
    d.screen.frame(5032);
    CHECK_EQ(d.screen.since(), 5000);
    CHECK_EQ(d.screen.stamp(), two);
    d.ui.clear(d.duo);
    CHECK(d.screen.stamp() != two);
    CHECK_EQ(d.screen.since(), 5032);
}

TEST(light_marks_one_row_with_colour_and_percent) {
    Desk d;
    d.ui.clear(d.duo);
    d.ui.turn(d.duo);
    d.screen.light(Key::Raise, 33);
    CHECK_EQ(see(d.duo), "Autoplay, Check, All-in, Half-Pot, Raise [rg-lit rg-raise 33%], Call (off), Fold");
    d.screen.light(Key::Raise, 34);
    CHECK_EQ(see(d.duo), "Autoplay, Check, All-in, Half-Pot, Raise [rg-lit rg-raise 34%], Call (off), Fold");
    d.screen.light(Key::Check, 0);
    CHECK_EQ(see(d.duo), "Autoplay, Check [rg-check rg-lit 0%], All-in, Half-Pot, Raise, Call (off), Fold");
}

TEST(every_key_has_its_colour) {
    const std::pair<Key, const char*> all[] = {{Key::Check, "Check [rg-check rg-lit 50%]"}, {Key::Call, "Call [rg-call rg-lit 50%]"},
                                               {Key::Raise, "Raise [rg-lit rg-raise 50%]"}, {Key::Half, "Half-Pot [rg-half rg-lit 50%]"},
                                               {Key::AllIn, "All-in [rg-allin rg-lit 50%]"}, {Key::Fold, "Fold [rg-fold rg-lit 50%]"}};
    Desk d;
    d.ui.clear(d.duo);
    d.ui.turn(d.duo, true, true);
    for (const auto& [key, lit] : all) {
        d.screen.light(key, 50);
        const std::string now = see(d.duo);
        CHECK(now.find(lit) != std::string::npos);
        CHECK_EQ(now.find('['), now.rfind('['));   // and no other row
    }
}

TEST(accuse_has_no_percent) {
    Desk d;
    d.ui.clear(d.duo);
    d.ui.row(d.duo, "CardMiniGameButtonYPress", "Accuse");
    d.screen.light(Key::Accuse, -1);
    CHECK_EQ(see(d.duo), "Autoplay, Accuse [rg-accuse rg-lit]");
    d.screen.dark();
    CHECK_EQ(see(d.duo), "Autoplay, Accuse");
}

TEST(only_moves_and_accuse_can_be_lit) {
    Desk d;
    d.ui.clear(d.duo);
    d.ui.ready(d.duo);
    for (const Key key : {Key::Start, Key::Back, Key::Other, Key::None}) d.screen.light(key, 50);
    CHECK_EQ(see(d.duo), "Start, Autoplay, Back");
    d.ui.clear(d.duo);
    d.ui.turn(d.duo);
    d.screen.light(Key::Raise, 50);
    d.screen.light(Key::None, 50);   // no advice: nothing stays lit
    CHECK_EQ(see(d.duo), "Autoplay, Check, All-in, Half-Pot, Raise, Call (off), Fold");
}

TEST(grey_row_never_lit) {
    Desk d;
    d.ui.clear(d.duo);
    d.ui.turn(d.duo);
    d.screen.light(Key::Raise, 33);
    d.screen.light(Key::Call, 40);
    CHECK_EQ(see(d.duo), "Autoplay, Check, All-in, Half-Pot, Raise, Call (off), Fold");
    d.ui.clear(d.duo);
    d.ui.turn(d.duo);
    CHECK_EQ(see(d.duo), "Autoplay, Check, All-in, Half-Pot, Raise, Call (off), Fold");
}

TEST(dark_clears_everything) {
    Desk d;
    d.ui.clear(d.duo);
    d.ui.turn(d.duo);
    d.screen.light(Key::Fold, 7);
    d.screen.dark();
    CHECK_EQ(see(d.duo), "Autoplay, Check, All-in, Half-Pot, Raise, Call (off), Fold");
    const size_t calls = d.ui.calls.size();
    d.screen.dark();
    CHECK_EQ(d.ui.calls.size(), calls);
    d.ui.clear(d.duo);
    d.ui.turn(d.duo);   // and it does not come back
    CHECK_EQ(see(d.duo), "Autoplay, Check, All-in, Half-Pot, Raise, Call (off), Fold");
}

TEST(same_light_makes_no_calls) {
    Desk d;
    d.ui.clear(d.duo);
    d.ui.turn(d.duo);
    d.screen.light(Key::Raise, 33);
    size_t calls = d.ui.calls.size();
    d.screen.light(Key::Raise, 33);
    CHECK_EQ(d.ui.calls.size(), calls);
    d.screen.light(Key::Call, 40);   // grey
    calls = d.ui.calls.size();
    d.screen.light(Key::Call, 40);
    d.screen.light(Key::Accuse, -1);   // not there
    d.screen.light(Key::Accuse, -1);
    d.screen.frame(16);
    CHECK_EQ(d.ui.calls.size(), calls);
}

TEST(rows_rebuilt_keep_the_light) {   // the player opened the help or took the other controller in his turn
    Desk d;
    const char* const lit = "Autoplay, Check, All-in, Half-Pot, Raise [rg-lit rg-raise 33%], Call (off), Fold";
    d.ui.clear(d.duo);
    d.ui.turn(d.duo);
    d.screen.light(Key::Raise, 33);
    d.ui.clear(d.duo);
    d.ui.turn(d.duo);
    CHECK_EQ(see(d.duo), lit);
    d.ui.clear(d.duo);   // twice, with frames between, while the advice is repeated every frame
    d.screen.frame(16);
    d.screen.light(Key::Raise, 33);
    d.ui.clear(d.duo);
    d.screen.frame(32);
    d.screen.light(Key::Raise, 33);
    d.ui.turn(d.duo);
    d.screen.light(Key::Raise, 33);
    CHECK_EQ(see(d.duo), lit);
}

TEST(light_stays_when_autoplay_is_on) {
    Desk d;
    const char* const lit = "Stop Autoplay, Check, All-in, Half-Pot, Raise [rg-lit rg-raise 33%], Call (off), Fold";
    d.ui.clear(d.duo);
    d.ui.turn(d.duo);
    d.screen.light(Key::Raise, 33);
    d.screen.setAutoplay(true);
    CHECK_EQ(see(d.duo), lit);
    d.ui.clear(d.duo);
    d.ui.turn(d.duo);
    CHECK_EQ(see(d.duo), lit);
    d.screen.dark();
    d.screen.light(Key::Raise, 33);
    CHECK_EQ(see(d.duo), lit);
    d.screen.setAutoplay(false);
    CHECK_EQ(see(d.duo), std::string(lit).substr(5));
}

TEST(accuse_light_never_comes_back_by_itself) {   // the same key may be Kliff's own cheating or an honest opponent's turn now
    for (const char* const label : {"Change Dice", "Hide Hand", "Accuse"}) {
        Desk d;
        d.ui.clear(d.duo);
        d.ui.row(d.duo, "CardMiniGameButtonYPress", "Accuse");
        d.screen.light(Key::Accuse, -1);
        d.ui.clear(d.duo);
        d.ui.row(d.duo, "CardMiniGameButtonYPress", label);
        CHECK_EQ(see(d.duo), "Autoplay, " + std::string(label));
        d.screen.light(Key::Accuse, -1);   // the caller says so again: lit again
        CHECK_EQ(see(d.duo), "Autoplay, " + std::string(label) + " [rg-accuse rg-lit]");
    }
}

TEST(light_waits_for_its_row) {
    Desk d;
    d.ui.clear(d.duo);
    d.ui.row(d.duo, "CardMiniGameButtonRB", "Check");
    d.screen.light(Key::Raise, 33);   // the advice is faster than the rows
    d.ui.row(d.duo, "CardMiniGameButtonRT", "All-in");
    CHECK_EQ(see(d.duo), "Autoplay, Check, All-in");
    d.ui.row(d.duo, "CardMiniGameButtonY", "Raise");
    CHECK_EQ(see(d.duo), "Autoplay, Check, All-in, Raise [rg-lit rg-raise 33%]");
    d.screen.dark();
    d.ui.clear(d.duo);
    d.screen.light(Key::Fold, 5);   // before any row
    d.ui.turn(d.duo);
    CHECK_EQ(see(d.duo), "Autoplay, Check, All-in, Half-Pot, Raise, Call (off), Fold [rg-fold rg-lit 5%]");
}

TEST(light_forgotten_with_other_rows) {
    Desk d;
    d.ui.clear(d.duo);
    d.ui.turn(d.duo);
    d.screen.light(Key::Raise, 33);
    d.ui.clear(d.duo);
    d.ui.row(d.duo, "CardMiniGameButtonYPress", "Accuse");   // the turn is over
    d.ui.clear(d.duo);
    d.ui.turn(d.duo);
    CHECK_EQ(see(d.duo), "Autoplay, Check, All-in, Half-Pot, Raise, Call (off), Fold");
    d.screen.light(Key::Raise, 33);   // the same advice in a new turn is a new light
    CHECK_EQ(see(d.duo), "Autoplay, Check, All-in, Half-Pot, Raise [rg-lit rg-raise 33%], Call (off), Fold");
    d.ui.clear(d.duo);
    d.ui.row(d.duo, "CardMiniGameButtonRB", "Check");
    d.screen.light(Key::Check, 60);
    d.ui.clear(d.duo);
    d.ui.row(d.duo, "CardMiniGameButtonRB", "Check");
    CHECK_EQ(see(d.duo), "Autoplay, Check [rg-check rg-lit 60%]");
    d.ui.row(d.duo, "CardMiniGameButtonAPress", "Start");   // a row the old set did not have: it is another set after all
    CHECK_EQ(see(d.duo), "Autoplay, Check, Start");
    d.screen.light(Key::Check, 60);
    d.ui.clear(d.duo);
    const unsigned stamp = d.screen.stamp();
    d.ui.clear(d.duo);   // the second message changes nothing: the light still belongs to Check and Start
    CHECK_EQ(d.screen.stamp(), stamp);
    d.ui.row(d.duo, "CardMiniGameButtonYPress", "Accuse");
    d.ui.row(d.duo, "CardMiniGameButtonRB", "Check");
    CHECK_EQ(see(d.duo), "Autoplay, Accuse, Check");
}

TEST(reused_widget_starts_dark) {
    Desk d;
    d.ui.usedWidgets = true;
    d.ui.clear(d.duo);
    d.ui.turn(d.duo);
    CHECK_EQ(see(d.duo), "Autoplay, Check, All-in, Half-Pot, Raise, Call (off), Fold");
    d.screen.light(Key::Raise, 33);
    d.ui.clear(d.duo);
    d.ui.turn(d.duo);
    CHECK_EQ(see(d.duo), "Autoplay, Check, All-in, Half-Pot, Raise [rg-lit rg-raise 33%], Call (off), Fold");
}

TEST(lit_without_a_place_for_the_percent) {
    Desk d;
    d.ui.percentPlace = false;
    d.ui.clear(d.duo);
    d.ui.turn(d.duo);
    d.screen.light(Key::Raise, 33);
    CHECK_EQ(see(d.duo), "Autoplay, Check, All-in, Half-Pot, Raise [rg-lit rg-raise], Call (off), Fold");
    d.screen.dark();
    CHECK_EQ(see(d.duo), "Autoplay, Check, All-in, Half-Pot, Raise, Call (off), Fold");
}

TEST(label_switches) {
    Desk d;
    d.ui.clear(d.duo);
    d.ui.ready(d.duo);
    d.screen.setAutoplay(true);
    CHECK_EQ(see(d.duo), "Start, Stop Autoplay, Back");
    const size_t calls = d.ui.calls.size();
    d.screen.setAutoplay(true);
    CHECK_EQ(d.ui.calls.size(), calls);
    d.ui.clear(d.duo);
    frames(d, 1000, 1160);
    CHECK_EQ(see(d.duo), "Stop Autoplay");   // a new row has the right label at once
    d.screen.setAutoplay(false);
    CHECK_EQ(see(d.duo), "Autoplay");
    d.ui.clear(d.duo);
    d.screen.setAutoplay(true);   // while there is no row to change
    d.ui.ready(d.duo);
    CHECK_EQ(see(d.duo), "Start, Stop Autoplay, Back");
}

// Byte by byte, so that nothing depends on how this file is read: "Автоплей", "Выключить автоплей", "자동 플레이", "자동 플레이 끄기".
static const std::string kRussian = "\xD0\x90\xD0\xB2\xD1\x82\xD0\xBE\xD0\xBF\xD0\xBB\xD0\xB5\xD0\xB9";
static const std::string kRussianStop = "\xD0\x92\xD1\x8B\xD0\xBA\xD0\xBB\xD1\x8E\xD1\x87\xD0\xB8\xD1\x82\xD1\x8C "
                                        "\xD0\xB0\xD0\xB2\xD1\x82\xD0\xBE\xD0\xBF\xD0\xBB\xD0\xB5\xD0\xB9";
static const std::string kKorean = "\xEC\x9E\x90\xEB\x8F\x99 \xED\x94\x8C\xEB\xA0\x88\xEC\x9D\xB4";
static const std::string kKoreanStop = kKorean + " \xEB\x81\x84\xEA\xB8\xB0";

TEST(our_label_is_in_the_games_language) {
    const struct {
        const char* label;
        std::string off, on;
    } languages[] = {{"Назад", kRussian, kRussianStop}, {"뒤로", kKorean, kKoreanStop}, {"Back", "Autoplay", "Stop Autoplay"},
                     {"Zurück", "Autoplay", "Stop Autoplay"}, {"戻る", "Autoplay", "Stop Autoplay"}, {"返回", "Autoplay", "Stop Autoplay"}};
    for (const auto& [label, off, on] : languages) {
        Desk d;
        d.ui.clear(d.duo);
        d.ui.row(d.duo, "CardMiniGameButtonB", label);
        CHECK_EQ(see(d.duo), off + ", " + label);
        CHECK_EQ(d.ui.count("relabel"), 0);   // right from the start: the game's label is known before our row is added
        d.screen.setAutoplay(true);
        CHECK_EQ(see(d.duo), on + ", " + label);
        d.ui.clear(d.duo);
        frames(d, 1000, 1160);
        CHECK_EQ(see(d.duo), on);   // it stands alone, and the language is still known
    }
}

TEST(our_row_is_there_before_the_language_is_known) {
    for (const bool on : {false, true}) {
        Desk d;
        d.ui.clear(d.duo);
        d.screen.setAutoplay(on);
        frames(d, 1000, 1160);
        CHECK_EQ(see(d.duo), on ? "Stop Autoplay" : "Autoplay");
        d.ui.row(d.duo, "CardMiniGameButtonAPress", "Начать");
        d.ui.row(d.duo, "CardMiniGameButtonB", "Назад");
        CHECK_EQ(see(d.duo), (on ? kRussianStop : kRussian) + ", Начать, Назад");
        CHECK_EQ(d.ui.count("relabel"), 1);
        CHECK_EQ(d.ui.count("addRow"), 1);
    }
}

TEST(a_label_in_no_language_changes_nothing) {
    Desk d;
    d.ui.clear(d.duo);
    d.ui.row(d.duo, "CardMiniGameButtonB", "Назад");
    for (const char* label : {"", "5", "100%", "LT", "Esc"}) {
        d.ui.clear(d.duo);
        d.ui.row(d.duo, "CardMiniGameButtonB", label);
        CHECK_EQ(see(d.duo), kRussian + ", " + label);
    }
    d.ui.clear(d.duo);
    d.ui.row(d.duo, "CardMiniGameButtonB", "5 монет");   // one letter is enough
    d.ui.row(d.duo, "CardMiniGameButtonA", "X 뒤로");
    CHECK_EQ(see(d.duo), kKorean + ", 5 монет, X 뒤로");
}

TEST(the_next_table_may_be_in_another_language) {
    Desk d;
    d.ui.clear(d.duo);
    d.ui.row(d.duo, "CardMiniGameButtonB", "Назад");
    d.screen.forget();
    d.ui.clear(d.duo);
    frames(d, 1000, 1160);
    CHECK_EQ(see(d.duo), kRussian);   // most likely the same one: no English for a moment at every table
    d.ui.ready(d.duo);
    CHECK_EQ(see(d.duo), "Autoplay, Start, Back");

    FakeView& dice = d.ui.view(0x0016);   // and without a word that the old one is gone
    d.ui.clear(dice);
    d.ui.row(dice, "CardMiniGameButtonB", "뒤로");
    CHECK_EQ(see(dice), kKorean + ", 뒤로");
    FakeView& five = d.ui.view(0x0123);
    d.ui.clear(five);
    d.ui.ready(five);
    CHECK_EQ(see(five), "Start, Autoplay, Back");
}

TEST(another_screen_does_not_tell_the_language) {
    Desk d;
    d.ui.clear(d.duo);
    d.ui.ready(d.duo);
    FakeView& other = d.ui.view(0x0002, false);
    d.ui.row(other, "CardMiniGameButtonB", "Назад");
    CHECK_EQ(see(d.duo), "Start, Autoplay, Back");
}

TEST(the_edges_of_the_alphabets_and_broken_labels) {
    // Each label ends right before memory that cannot be read: one byte too far would crash.
    auto* const page = static_cast<char*>(VirtualAlloc(nullptr, 0x2000, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));
    DWORD old;
    if (!CHECK(page) || !CHECK(VirtualProtect(page + 0x1000, 0x1000, PAGE_NOACCESS, &old))) return;
    const auto ourLabel = [&](std::string_view label) {
        char* const at = page + 0x1000 - label.size() - 1;
        *std::copy(label.begin(), label.end(), at) = '\0';
        Desk d;
        d.ui.clear(d.duo);
        d.screen.beforeRow(&d.duo, "CardMiniGameButtonB", at);
        return see(d.duo);
    };
    for (const char* label : {"\xD0\x80", "\xD3\xBF", "\xD1\x91", "\xD0\xD0\x90", "\xFF\xD0\x90"}) CHECK_EQ(ourLabel(label), kRussian);
    for (const char* label : {"\xEA\xB0\x80", "\xED\x9E\xA3", "\xEA\xEA\xB0\x80"}) CHECK_EQ(ourLabel(label), kKorean);
    for (const char* label : {"\xCF\xBF", "\xD4\x80", "\xEA\xAF\xBF", "\xED\x9E\xA4",      // the letters next to them
                              "\xD0", "\xD0 ", "\xEA", "\xEA\xB0", "\xEA\xB0 ", "\xEA\x80",   // cut
                              "\x90\xD0", "\x80\x80\x80", "\xF0\x9F\x8E\xB2", "\xFF\xFE", ""})
        CHECK_EQ(ourLabel(label), "Autoplay");
    CHECK_EQ(ourLabel(kRussianStop.substr(0, 5)), kRussian);   // two whole letters and a half
    VirtualFree(page, 0, MEM_RELEASE);

    Desk d;
    d.ui.clear(d.duo);
    d.screen.beforeRow(&d.duo, nullptr, nullptr);
    CHECK_EQ(see(d.duo), "Autoplay");
}

TEST(no_calls_after_forget) {
    Desk d;
    d.ui.clear(d.duo);
    d.ui.turn(d.duo);
    d.screen.light(Key::Raise, 33);
    d.ui.clear(d.duo);   // our row is due
    d.ui.close(d.duo);
    const size_t calls = d.ui.calls.size();
    d.screen.forget();
    CHECK(d.screen.rows().empty());
    CHECK_EQ(d.screen.gameId(), 0);
    d.screen.frame(16);
    d.screen.setAutoplay(true);
    d.screen.light(Key::Call, 40);
    d.screen.dark();
    d.screen.setAutoplay(false);
    frames(d, 1000, 1160);
    CHECK_EQ(d.ui.calls.size(), calls);

    FakeView& next = d.ui.view(0x0009);   // the next table works as the first one
    d.ui.clear(next);
    d.ui.turn(next);
    CHECK_EQ(see(next), "Autoplay, Check, All-in, Half-Pot, Raise, Call (off), Fold");
}

TEST(forget_with_rows_on_screen) {
    Desk d;
    d.ui.clear(d.duo);
    d.ui.turn(d.duo);
    d.screen.setAutoplay(true);
    d.screen.light(Key::Raise, 33);
    const unsigned stamp = d.screen.stamp();
    const size_t calls = d.ui.calls.size();
    d.screen.forget();
    d.screen.dark();
    CHECK_EQ(d.ui.calls.size(), calls);
    CHECK(d.screen.stamp() != stamp);
    d.ui.clear(d.duo);
    frames(d, 1000, 1160);
    CHECK_EQ(see(d.duo), "Autoplay");   // a new table starts with autoplay off
}

TEST(forget_drops_every_pointer) {   // the screen is destroyed with a lit row and our row on it
    Desk d;
    d.ui.clear(d.duo);
    d.ui.turn(d.duo);
    d.screen.setAutoplay(true);
    d.screen.light(Key::Raise, 33);
    d.ui.close(d.duo);
    const size_t calls = d.ui.calls.size();
    d.screen.forget();
    d.screen.setAutoplay(false);
    d.screen.dark();
    d.screen.setAutoplay(true);
    d.screen.light(Key::Call, 40);
    frames(d, 1000, 1160);
    d.screen.dark();
    CHECK_EQ(d.ui.calls.size(), calls);
}

TEST(forgotten_screen_is_looked_at_again) {   // the same address may belong to another mini-game's screen now
    Desk d;
    d.ui.clear(d.duo);
    d.ui.turn(d.duo);
    d.screen.forget();
    d.duo.root->inner = nullptr;   // no mark
    d.ui.row(d.duo, "CardMiniGameButtonA", "Push");
    CHECK(d.screen.rows().empty());
    CHECK_EQ(d.screen.gameId(), 0);
}

TEST(recorded_round) {   // the messages of a real round of Duo, with the milliseconds between them
    struct Step {
        int after;
        const char *what, *label;   // "clear" is also a change of phase
        bool off;
    };
    const Step round[] = {
        {0, "clear", "", false}, {15, "clear", "", false}, {1, "CardMiniGameButtonB", "Back", false},
        {15, "clear", "", false}, {0, "CardMiniGameButtonAPress", "Start", false}, {1, "CardMiniGameButtonB", "Back", false},
        {2045, "clear", "", false}, {1299, "clear", "", false}, {5084, "clear", "", false},
        {29, "CardMiniGameButtonYPress", "Accuse", false}, {5491, "clear", "", false}, {45, "CardMiniGameButtonYPress", "Accuse", false},
        {5630, "clear", "", false}, {46, "CardMiniGameButtonYPress", "Accuse", false}, {5230, "clear", "", false},
        {44, "CardMiniGameButtonYPress", "Accuse", false}, {2962, "clear", "", false}, {29, "clear", "", false},
        {3132, "clear", "", false}, {4050, "clear", "", false}, {2873, "clear", "", false},
        {2353, "CardMiniGameButtonRB", "Check", true}, {0, "CardMiniGameButtonRT", "All-in", false}, {0, "CardMiniGameButtonX", "Half-Pot", false},
        {0, "CardMiniGameButtonY", "Raise", false}, {1, "CardMiniGameButtonA", "Call", false}, {1, "CardMiniGameButtonB", "Fold", false},
        {2852, "clear", "", false}, {15, "clear", "", false}, {4045, "clear", "", false}, {7445, "clear", "", false}, {15, "clear", "", false},
        {15, "clear", "", false}, {1, "CardMiniGameButtonYPress", "Accuse", false}, {3404, "clear", "", false}, {3547, "clear", "", false},
        {15, "clear", "", false}, {10296, "clear", "", false}, {15, "clear", "", false}, {0, "CardMiniGameButtonB", "Back", false},
        {15, "clear", "", false}, {0, "CardMiniGameButtonAPress", "Start", false}, {1, "CardMiniGameButtonB", "Back", false},
    };
    Desk d;
    uint64_t now = 1'000'000, frame = now;
    size_t expected = 0;
    bool started = false;
    uint64_t removed = 0;
    std::string seen, last;
    for (const Step& step : round) {
        for (now += step.after; frame <= now; frame += 16) {
            d.screen.frame(frame);
            if (!started) continue;
            if (expected == 0 && frame < removed + 120 && d.duo.rows.empty()) continue;   // ours waits for quiet
            const bool start = expected && d.duo.rows[0]->label == "Start";
            if (start && expected == 1) continue;   // Back comes a millisecond later, and ours goes before it
            if (!CHECK_EQ(d.duo.rows.size(), expected + 1)) return;
            for (size_t i = 0; i < d.duo.rows.size(); ++i) CHECK_EQ(d.duo.rows[i]->label == "Autoplay", i == start);
            if (const std::string set = keys(d.screen); set != last) seen += (last = set) + ". ";
        }
        started = true;
        if (std::string_view(step.what) == "clear") {
            d.ui.clear(d.duo);
            expected = 0;
            removed = now;
        } else {
            d.ui.row(d.duo, step.what, step.label, step.off);
            ++expected;
        }
        CHECK_EQ(d.screen.rows().size(), expected);
    }
    CHECK_EQ(see(d.duo), "Start, Autoplay, Back");
    CHECK(seen.find("Check- AllIn Half Raise Call Fold. ") != std::string::npos);
    CHECK(seen.find("Accuse. ") != std::string::npos);
}
