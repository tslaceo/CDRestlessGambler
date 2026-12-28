#include "session.h"

#include "table/codes.h"

#include <algorithm>
#include <functional>
#include <map>
#include <set>

#include "check.h"
#include "fake_table.h"
#include "fake_ui.h"
#include "game/key_map.h"
#include "scratch.h"

using namespace rg;
using fake::FakeTable;

namespace {

constexpr uint16_t kDuo = 0x0009, kFive = 0x0123, kArmWrestling = 0x0002;
constexpr uint32_t kThread = 100;
constexpr uint8_t kMoveCode = 1;   // the codes of the moves are not known, and nobody asks for them

uint32_t idOf(std::string_view action) { return static_cast<uint32_t>(std::hash<std::string_view>()(action)); }

// The game: its interface, its tables and a clock. FakeUi watches what is touched: a dead row or screen fails the test.
struct TheGame : GameSide, ClassNames {
    FakeUi ui;
    TestJournal log{"session"};
    std::vector<const FakeTable*> tables;
    Session session{ui, *this, *this, log.journal};
    uint64_t now = 1'000'000;
    uint32_t thread = kThread;
    std::vector<uint32_t> presses;          // by autoplay
    std::map<void*, FakeTable*> onPress;    // this table then empties its list, as the game does
    std::function<void()> betweenLookAndPress;   // the table changes under the mod's hands
    mutable int lookups = 0;                // class names asked for

    At at() const { return {now, thread}; }

    // The messages, the way the plugin tells them.
    void clear(FakeView& v) { ui.clear(v), session.rowsGone(&v, v.game, at()); }
    void row(FakeView& v, const std::string& action, const std::string& label, bool off = false) {
        session.beforeRow(&v, v.game, action.c_str(), label.c_str(), at());
        ui.row(v, action, label, off);
        session.rowAdded(&v, v.game, action.c_str(), label.c_str(), off, at());
    }
    void ready(FakeView& v) {
        clear(v);
        row(v, "CardMiniGameButtonAPress", "Start");
        row(v, "CardMiniGameButtonB", "Back");
    }
    void turn(FakeView& v) {
        clear(v);
        row(v, "CardMiniGameButtonRB", "Check");
        row(v, "CardMiniGameButtonA", "Call", true);
        row(v, "CardMiniGameButtonB", "Fold");
    }

    // A frame of a table. `shows`: a stick that the game hands to the screen meanwhile.
    struct Show {
        uint16_t game;
        uint32_t order;
        const uint8_t* stick;
    };
    void frame(const FakeTable& t, std::initializer_list<Show> shows = {}) {
        if (std::ranges::find(tables, &t) == tables.end()) tables.push_back(&t);
        void* const table = const_cast<void*>(t.table());
        session.updating(table, at());
        for (const Show& s : shows) session.stickShown(s.game, s.order, 0, s.stick, at());
        session.frame(table, at());
    }
    void frames(const FakeTable& t, uint64_t ms) {
        for (const uint64_t end = now + ms; now < end; now += 16) frame(t);
    }
    void playerPresses(const FakeTable& t, const std::string& action) { session.pressed(const_cast<void*>(t.table()), idOf(action), at()); }
    void toggle(const FakeTable& t) { playerPresses(t, kOwnAction); }
    void close(FakeView& v) { ui.close(v), closed_.insert(&v); }   // nobody is told

    uint32_t actionId(const char* action) override { return idOf(action); }
    void press(void* table, uint32_t action) override {
        presses.push_back(action);
        if (onPress.contains(table)) onPress[table]->actions({});
    }
    void noteRows(void* view) override {
        noted_ = static_cast<FakeView*>(view);
        rows_ = noted_->rows;
        if (betweenLookAndPress) betweenLookAndPress();
    }
    bool rowsAsNoted() override { return noted_ && !closed_.contains(noted_) && noted_->rows == rows_; }
    std::string_view of(const void* object) const override {
        ++lookups;
        for (const FakeTable* t : tables)
            if (const std::string_view name = t->of(object); !name.empty()) return name;
        return {};
    }

private:
    FakeView* noted_ = nullptr;
    std::vector<FakeWidget*> rows_;
    std::set<const void*> closed_;
};

// Kliff at a table with one opponent, between two rounds: Start and Back.
struct AtTable : TheGame {
    FakeView& view;
    FakeTable table;

    explicit AtTable(Game game = Game::Duo, uint16_t id = kDuo, const char* ownAction = kOwnAction) : view(ui.view(id)), table(game) {
        ui.ownAction = ownAction;
        table.sit(2, 1674, 60).gameId(id).template put<uint8_t>(0x10B, 0);
        onPress[const_cast<void*>(table.table())] = &table;
        ready(view);
        takesReady(table);
        frames(table, 200);
    }
    static void takesReady(FakeTable& t) { t.actions({{idOf("CardMiniGameButtonAPress"), kMoveCode}, {idOf("CardMiniGameButtonB"), kMoveCode}}); }
    void deal(int step, bool cheats) {   // seat 2 deals
        clear(view);
        table.actions({}).phase(Phase::Deal).first(2).step(step).mark(cheats).pot(200).bet(0, 100, NoMove).bet(2, 100, NoMove);
    }
    void bets() {
        clear(view);
        table.actions({}).phase(Phase::Bet).step(4).mark(false).turn(2);
    }
    void offer(uint8_t code, const char* label = "Accuse") {
        row(view, "CardMiniGameButtonYPress", label);
        table.actions({{idOf("CardMiniGameButtonYPress"), code}});
    }
};

}  // namespace

// ---- Which table

TEST(kliffs_table_is_found) {
    TheGame w;
    FakeTable table(Game::Duo);
    table.sit(2, 1674, 60).gameId(kDuo);
    w.frames(table, 100);
    CHECK_EQ(w.lookups, 0);   // no screen has shown a row: tables cost nothing
    CHECK(w.log.lines().empty());

    FakeView& view = w.ui.view(kDuo);
    w.ready(view);
    w.frames(table, 100);
    CHECK_EQ(w.log.count("Table: Duo, game 0009"), 1);
    CHECK_EQ(w.log.count("Keys: Start, Back"), 1);
    CHECK_EQ(see(view), "Start, Autoplay, Back");
}

TEST(other_tables_cost_nothing) {
    AtTable w;
    FakeTable sameGame(Game::Duo), other(Game::FiveCard);
    sameGame.sit(1, 1000, 30).gameId(kDuo);
    other.sit(1, 1000, 30).gameId(kFive);
    int own = w.lookups;
    w.frame(w.table);
    own = w.lookups - own;
    const int before = w.lookups;
    for (int i = 0; i < 300; ++i, w.now += 16) {
        w.frame(sameGame);
        w.frame(other);
        w.frame(w.table);
    }
    CHECK_EQ(w.lookups - before, 300 * own);
    CHECK_EQ(w.log.count("Table: "), 1);
}

TEST(a_table_without_kliff_is_not_his) {
    TheGame w;
    FakeView& view = w.ui.view(kDuo);
    FakeTable table(Game::Duo);
    table.sit(2, 1674, 60).gameId(kDuo).leave(0);
    w.ready(view);
    w.frames(table, 100);
    CHECK_EQ(w.log.count("Table: "), 0);
}

TEST(other_minigames_get_nothing) {
    TheGame w;
    FakeView& view = w.ui.view(kArmWrestling, false);
    FakeTable table(Game::Duo);
    table.sit(2, 1674, 60).gameId(kArmWrestling).renameTable(".?AVIScriptFunctions_MiniGameData_ArmWrestling@gameClientScript@pa@@");
    w.ready(view);
    w.frames(table, 3000);
    CHECK_EQ(see(view), "Start, Back");
    CHECK(w.log.lines().empty());
}

TEST(a_message_for_another_screen_changes_nothing) {   // all 16 screens get every message, and three of them carry our mark
    AtTable w;
    FakeView& five = w.ui.view(kFive);
    w.session.rowsGone(&five, kDuo, w.at());
    w.session.beforeRow(&five, kDuo, "CardMiniGameButtonRB", "Check", w.at());
    w.session.rowAdded(&five, kDuo, "CardMiniGameButtonRB", "Check", false, w.at());
    CHECK_EQ(see(five), "");
    w.toggle(w.table);
    w.frames(w.table, 1600);
    CHECK_EQ(w.presses.size(), 1);   // the rows of Duo are still known
}

TEST(a_table_on_another_thread_is_not_touched) {
    AtTable w;
    w.toggle(w.table);
    w.thread = 200;
    const size_t calls = w.ui.calls.size();
    const int lookups = w.lookups;
    const uint8_t stick[16] = {1, 0, 4, 2};
    for (int i = 0; i < 200; ++i, w.now += 16) w.frame(w.table, {{kDuo, 1, stick}});
    w.playerPresses(w.table, "CardMiniGameButtonB");
    CHECK_EQ(w.ui.calls.size(), calls);
    CHECK_EQ(w.lookups, lookups);
    CHECK(w.presses.empty());
    CHECK_EQ(w.log.count("thread"), 1);
}

// ---- When the table is gone

TEST(the_end_of_the_game) {
    AtTable w;
    w.toggle(w.table);
    w.frames(w.table, 100);
    CHECK_EQ(see(w.view), "Start, Stop Autoplay, Back");
    w.clear(w.view);
    w.table.phase(Phase::GameEnd);
    w.frame(w.table);
    CHECK_EQ(w.log.count("Left the table: the game is over"), 1);
    CHECK_EQ(w.log.last(), "Autoplay is off: the table is gone");
    w.clear(w.view);   // the last messages of the screen
    w.close(w.view);
    w.frames(w.table, 3000);   // the table lives on for a while
    CHECK_EQ(w.log.count("Left the table"), 1);
    CHECK_EQ(w.log.count("Table: "), 1);
    CHECK(w.presses.empty());
}

TEST(kliff_is_thrown_out) {
    AtTable w;
    w.toggle(w.table);
    w.frames(w.table, 100);
    w.table.leave(0);
    w.close(w.view);
    w.frames(w.table, 100);
    CHECK_EQ(w.log.count("Left the table: Kliff has left"), 1);
    CHECK_EQ(w.log.last(), "Autoplay is off: the table is gone");
}

TEST(a_new_table_after_the_old_one_vanished) {   // a save is loaded: table and screen are gone at once, without a message
    AtTable w;
    w.toggle(w.table);
    w.frames(w.table, 100);
    w.close(w.view);
    w.now += 20'000;
    FakeView& view = w.ui.view(kDuo);
    FakeTable table(Game::Duo);
    table.sit(1, 900, 30).gameId(kDuo);
    AtTable::takesReady(table);
    w.ready(view);
    CHECK_EQ(see(view), "Start, Autoplay, Back");   // off again, from the first moment on
    w.frames(table, 5000);
    CHECK_EQ(see(view), "Start, Autoplay, Back");   // and only one row of ours
    CHECK_EQ(w.log.count("Left the table: it has stopped"), 1);
    CHECK_EQ(w.log.count("Autoplay is off: the table is gone"), 1);
    CHECK_EQ(w.log.count("Table: "), 2);
    CHECK(w.presses.empty());
}

TEST(a_save_loaded_at_the_table_brings_another_thread) {   // the interface runs on it from now on, and nobody has said so
    for (const uint64_t silence : {3000, 20'000}) {
        AtTable w;
        w.toggle(w.table);
        w.frames(w.table, 100);
        w.close(w.view);
        w.now += silence;
        w.thread = 200;
        FakeView& view = w.ui.view(kDuo);
        FakeTable table(Game::Duo);
        table.sit(1, 900, 30).gameId(kDuo);
        AtTable::takesReady(table);
        w.ready(view);
        w.frames(table, 5000);
        CHECK_EQ(see(view), "Start, Autoplay, Back");
        CHECK(w.presses.empty());
        CHECK_EQ(w.log.count("Table: "), 2);
        CHECK_EQ(w.log.count("Autoplay is off: the table is gone"), 1);
        w.toggle(table);
        w.frames(table, 1600);
        CHECK_EQ(w.presses.size(), 1);
        CHECK_EQ(w.log.count("thread"), 0);
    }
}

TEST(a_message_on_another_thread_is_not_heard_while_the_table_lives) {
    AtTable w;
    w.toggle(w.table);
    w.thread = 200;
    w.session.rowsGone(&w.view, kDuo, w.at());
    w.session.rowsGone(&w.view, kDuo, {w.now - 500, 200});   // the clock of the other thread was read a moment ago
    CHECK_EQ(w.log.count("thread"), 1);
    w.thread = kThread;
    w.frames(w.table, 1600);
    CHECK_EQ(w.presses.size(), 1);
}

TEST(the_same_screen_serves_the_next_table) {
    AtTable w;
    w.toggle(w.table);
    w.frames(w.table, 100);
    w.now += 20'000;
    w.ready(w.view);
    CHECK_EQ(see(w.view), "Start, Autoplay, Back");
}

TEST(our_row_speaks_the_games_language) {
    TheGame w;
    FakeView& view = w.ui.view(kDuo);
    FakeTable table(Game::Duo);
    table.sit(2, 1674, 60).gameId(kDuo);
    AtTable::takesReady(table);
    w.clear(view);
    w.row(view, "CardMiniGameButtonB", "Назад");
    CHECK_EQ(see(view), "Автоплей, Назад");   // from the first moment on
    w.frames(table, 100);
    w.toggle(table);
    w.frames(table, 100);
    CHECK_EQ(see(view), "Выключить автоплей, Назад");
    CHECK_EQ(w.log.count("Autoplay is on"), 1);   // the journal stays English

    table.phase(Phase::GameEnd);   // the player changes the language in the settings and sits down again
    w.frame(table);
    w.now += 60'000;
    table.phase(Phase::Ready);
    w.ready(view);
    w.frames(table, 100);
    CHECK_EQ(see(view), "Start, Autoplay, Back");
}

TEST(a_new_table_at_the_old_address) {   // and it moves before its first message
    AtTable w;
    w.toggle(w.table);
    w.frames(w.table, 100);
    w.close(w.view);
    w.now += 20'000;
    w.frames(w.table, 100);
    CHECK_EQ(w.log.count("Autoplay is off: the table is gone"), 1);
    FakeView& view = w.ui.view(kDuo);
    w.ready(view);
    w.frames(w.table, 5000);
    CHECK_EQ(see(view), "Start, Autoplay, Back");
    CHECK(w.presses.empty());
}

TEST(the_rows_of_a_new_table_come_before_its_first_frame) {
    AtTable w;
    w.toggle(w.table);
    w.frames(w.table, 100);
    w.table.phase(Phase::GameEnd);
    w.frame(w.table);
    w.now += 500;   // quick
    FakeTable table(Game::Duo);
    table.sit(1, 900, 30).gameId(kDuo);
    AtTable::takesReady(table);
    w.ready(w.view);
    CHECK_EQ(see(w.view), "Start, Autoplay, Back");
    w.frames(table, 100);
    CHECK_EQ(w.log.last(), "Keys: Start, Back");
    w.toggle(table);
    w.frames(table, 1600);
    CHECK_EQ(w.presses.size(), 1);
}

TEST(a_pause_keeps_the_rows) {
    AtTable w;
    w.toggle(w.table);
    w.frames(w.table, 100);
    w.now += 30'000;
    w.frames(w.table, 100);
    CHECK_EQ(see(w.view), "Start, Autoplay, Back");
    CHECK_EQ(w.log.count("Autoplay is off: the table is gone"), 1);   // it could be another table at the same address
    w.toggle(w.table);
    w.frames(w.table, 1600);
    CHECK_EQ(w.presses.size(), 1);
}

// A new sitting at the same address, with the same game and seat. All that tells it from the old one is on the table.
TEST(a_new_sitting_after_a_short_silence) {
    enum { BetweenRounds, InTheRound, OtherMoney, OtherOpponent, Forgotten };
    for (int what : {BetweenRounds, InTheRound, OtherMoney, OtherOpponent, Forgotten}) {
        AtTable w;
        w.toggle(w.table);
        if (what != BetweenRounds) {
            w.deal(2, false);
            w.table.money(0, 1400).money(2, 1574);
            w.frames(w.table, 300);
        }
        w.close(w.view);
        w.now += 5000;
        FakeView& view = w.ui.view(kDuo);
        if (what == OtherMoney) w.table.money(2, 1600);
        else if (what == OtherOpponent) w.table.leave(2).sit(3, 1574, 60).bet(3, 100, NoMove);
        else if (what == Forgotten) w.table.bet(2, 50, NoMove).money(2, 1624);
        else w.table.phase(Phase::Ready).pot(0).bet(0, 0, NoMove).bet(2, 0, NoMove).money(0, 1500).money(2, 1674);
        w.ready(view);
        AtTable::takesReady(w.table);
        w.frames(w.table, 5000);
        CHECK(w.presses.empty());
        CHECK_EQ(see(view), "Start, Autoplay, Back");
        CHECK_EQ(w.log.count("Left the table: it has stopped"), 1);
        CHECK_EQ(w.log.count("Autoplay is off: the table is gone"), 1);
        CHECK_EQ(w.log.count("Table: "), 2);
        w.toggle(w.table);
        w.frames(w.table, 1600);
        CHECK_EQ(w.presses.size(), 1);
    }
}

TEST(every_long_pause_turns_autoplay_off) {
    AtTable w;
    w.deal(2, false);
    w.table.money(0, 1400).money(2, 1574);
    for (int n = 1; n <= 3; ++n) {
        w.toggle(w.table);
        w.frames(w.table, 200);
        w.now += 30'000;
        if (n == 2) w.row(w.view, "CardMiniGameButtonB", "Back");   // the first to come is a message
        w.frames(w.table, 200);
        CHECK_EQ(w.log.count("Autoplay is off: the table is gone"), n);
        CHECK(!see(w.view).starts_with("Stop"));
    }
    CHECK_EQ(w.log.count("Left the table"), 0);
}

TEST(a_message_after_a_long_pause_keeps_the_rows_and_the_light) {
    AtTable w;
    w.bets();
    w.table.money(0, 1400).money(2, 1574).bet(0, 100, NoMove).bet(2, 100, NoMove).pot(200).turn(0).phaseTime(1).canCheck(true);
    w.table.hand(0, {fake::duo(3, 1), fake::duo(8, 1)}).hand(2, {fake::duo(4), fake::duo(9, 1)});
    w.turn(w.view);
    w.table.actions({{idOf("CardMiniGameButtonRB"), kMoveCode}, {idOf("CardMiniGameButtonA"), kMoveCode}, {idOf("CardMiniGameButtonB"), kMoveCode}});
    w.toggle(w.table);
    w.frames(w.table, 200);
    const std::string before = see(w.view);
    CHECK(before.starts_with("Stop Autoplay, Check [rg-check rg-lit 100%]"));
    w.now += 30'000;
    w.row(w.view, "CardMiniGameButtonLB", "View Hands");
    CHECK_EQ(see(w.view), before.substr(5) + ", View Hands");
    w.frames(w.table, 100);
    CHECK_EQ(see(w.view), before.substr(5) + ", View Hands");
    CHECK_EQ(w.log.count("Advice: "), 1);
    w.toggle(w.table);
    w.frames(w.table, 1600);
    CHECK_EQ(w.presses.size(), 1);
}

TEST(rows_that_vanish_are_never_touched) {   // a screen that closes takes them away without a message
    AtTable w;
    w.deal(2, true);
    w.offer(kAccuseCode);
    w.frames(w.table, 100);
    CHECK_EQ(see(w.view), "Autoplay, Accuse [rg-accuse rg-lit]");
    w.toggle(w.table);
    w.ui.clear(w.view);
    w.table.mark(false);
    w.frames(w.table, 1000);   // the light would go out and the label change: both would write to a dead row
    w.playerPresses(w.table, "CardMiniGameButtonYPress");
    CHECK_EQ(see(w.view), "");
    w.row(w.view, "CardMiniGameButtonB", "Back");
    w.frames(w.table, 100);
    CHECK_EQ(see(w.view), "Back");
}

// ---- Who presses what

TEST(the_autoplay_key) {
    AtTable w;
    w.toggle(w.table);
    w.frames(w.table, 32);
    CHECK_EQ(w.log.last(), "Autoplay is on");
    CHECK_EQ(see(w.view), "Start, Stop Autoplay, Back");
    w.now += 500;
    w.toggle(w.table);
    w.toggle(w.table);   // reported twice
    w.frames(w.table, 32);
    CHECK_EQ(w.log.last(), "Autoplay is off: the player turned it off");
    CHECK_EQ(see(w.view), "Start, Autoplay, Back");
    const FakeTable other(Game::Duo);
    w.now += 500;
    w.toggle(other);
    w.frames(w.table, 32);
    CHECK_EQ(w.log.last(), "Autoplay is off: the player turned it off");
}

TEST(the_autoplay_key_is_the_one_in_the_row) {
    for (const auto& [ours, other] : {std::pair{kOwnAction, kHatAction}, std::pair{kHatAction, kOwnAction}}) {
        AtTable w(Game::Duo, kDuo, ours);
        const auto check = [&] {
            w.ready(w.view);
            AtTable::takesReady(w.table);
            w.frames(w.table, 200);
            CHECK_EQ(see(w.view), "Start, Autoplay, Back");
            CHECK_EQ(w.view.rows[1]->action, ours);
            const int on = w.log.count("Autoplay is on");
            w.now += 500;
            w.playerPresses(w.table, other);
            CHECK_EQ(w.log.count("Autoplay is on"), on);
            w.playerPresses(w.table, ours);
            CHECK_EQ(w.log.count("Autoplay is on"), on + 1);
            w.now += 500;
            w.playerPresses(w.table, ours);
            w.frames(w.table, 32);
        };
        check();
        w.ui.ownAction = other;   // the game reads its key map while the table is there: nothing changes at it
        check();
        w.deal(2, false);
        w.frames(w.table, 200);
        check();

        w.table.phase(Phase::GameEnd);
        w.clear(w.view);
        w.frames(w.table, 200);
        CHECK_EQ(w.log.last(), "Left the table: the game is over");
        w.table.phase(Phase::Ready);
        w.ready(w.view);
        w.frames(w.table, 200);
        CHECK_EQ(see(w.view), "Start, Autoplay, Back");
        CHECK_EQ(w.view.rows[1]->action, other);
        w.now += 500;
        w.playerPresses(w.table, ours);
        CHECK(!see(w.view).starts_with("Start, Stop"));
        CHECK_EQ(w.log.last().find("Autoplay is on"), std::string::npos);
        w.playerPresses(w.table, other);
        CHECK_EQ(w.log.last(), "Autoplay is on");
    }
}

TEST(autoplay_removed_never_starts) {
    AtTable w(Game::Duo, kDuo, nullptr);
    const auto pressAll = [&] {
        for (int n = 0; n < 3; ++n) {
            for (const char* action : {kOwnAction, kHatAction, "", "CardMiniGamePressLB", "CardCombinationPress2"}) w.playerPresses(w.table, action);
            w.session.pressed(const_cast<void*>(w.table.table()), 0, w.at());
            w.frames(w.table, 2000);
        }
        CHECK(w.presses.empty());
        CHECK_EQ(w.log.count("Autoplay"), 0);
    };
    CHECK_EQ(see(w.view), "Start, Back");
    pressAll();
    w.deal(2, true);
    w.offer(kAccuseCode);
    w.frames(w.table, 200);
    CHECK_EQ(see(w.view), "Accuse [rg-accuse rg-lit]");
    pressAll();
    w.bets();
    w.table.money(0, 1400).money(2, 1574).bet(0, 100, NoMove).bet(2, 100, NoMove).pot(200).turn(0).phaseTime(1).canCheck(true);
    w.table.hand(0, {fake::duo(3, 1), fake::duo(8, 1)}).hand(2, {fake::duo(4), fake::duo(9, 1)});
    w.turn(w.view);
    w.table.actions({{idOf("CardMiniGameButtonRB"), kMoveCode}, {idOf("CardMiniGameButtonA"), kMoveCode}, {idOf("CardMiniGameButtonB"), kMoveCode}});
    w.frames(w.table, 200);
    CHECK_EQ(see(w.view), "Check [rg-check rg-lit 100%], Call (off), Fold");
    pressAll();
    w.playerPresses(w.table, "CardMiniGameButtonRB");   // his own keys are his
    CHECK_EQ(w.log.last(), "The player presses Check");
    CHECK_EQ(see(w.view), "Check, Call (off), Fold");
    CHECK_EQ(w.ui.count("addRow"), 0);
}

TEST(autoplay_presses_start) {
    AtTable w;
    w.toggle(w.table);
    w.frames(w.table, 5000);
    CHECK(w.presses == std::vector{idOf("CardMiniGameButtonAPress")});
    CHECK_EQ(w.log.count("Autoplay presses Start"), 1);
    CHECK_EQ(w.log.count("Autoplay is off: the table did not change after the press"), 1);
}

TEST(the_player_takes_over) {
    AtTable w;
    w.toggle(w.table);
    w.playerPresses(w.table, "CardMiniGamePressLB");   // looks at his hand: not in the table's list
    CHECK_EQ(w.log.last(), "Autoplay is on");
    w.playerPresses(w.table, "CardMiniGameButtonAPress");
    const auto lines = w.log.lines();
    CHECK_EQ(lines[lines.size() - 2], "The player presses Start");
    CHECK_EQ(lines.back(), "Autoplay is off: the player pressed a key");
    w.playerPresses(w.table, "CardMiniGameButtonB");
    CHECK_EQ(w.log.last(), "The player presses Back");
    w.bets();
    w.table.actions({{idOf("CardMiniGameButtonB"), kMoveCode}});
    w.frame(w.table);
    w.playerPresses(w.table, "CardMiniGameButtonB");
    CHECK_EQ(w.log.last(), "The player presses Fold");
    w.playerPresses(w.table, "CardMiniGameButtonA");   // not in the list: the game does nothing either
    CHECK_EQ(w.log.last(), "The player presses Fold");
}

TEST(a_cheat_is_accused) {
    AtTable w;
    w.toggle(w.table);
    w.deal(2, true);
    w.offer(kAccuseCode);
    w.frames(w.table, 400);
    CHECK_EQ(see(w.view), "Stop Autoplay, Accuse [rg-accuse rg-lit]");
    CHECK_EQ(w.log.count("Seat 2 cheats, Accuse is lit"), 1);
    CHECK(w.presses.empty());
    w.frames(w.table, 200);
    CHECK(w.presses == std::vector{idOf("CardMiniGameButtonYPress")});
    CHECK_EQ(see(w.view), "Stop Autoplay, Accuse");
    w.frames(w.table, 5000);   // the mark stays until the game judges, but its list is empty
    CHECK_EQ(w.presses.size(), 1);
    CHECK_EQ(see(w.view), "Stop Autoplay, Accuse");
    CHECK_EQ(w.log.count("Autoplay is off"), 0);
}

// The scene after an accusation: the game judges for about 14 seconds and shows no keys. The times are those of a real one.
TEST(the_scene_after_an_accusation) {
    for (const Game game : {Game::Duo, Game::FiveCard, Game::Dice}) {
        AtTable w(game, 0x0030);
        w.table.sit(3, 5000, 60);
        w.toggle(w.table);
        w.frames(w.table, 100);
        w.deal(2, true);
        if (game == Game::Dice) w.table.phase(Phase::Roll).step(4).turn(2).swapped(2);
        w.table.put<int32_t>(0xDC, -1);
        w.offer(kAccuseCode);
        w.frames(w.table, 700);
        CHECK(w.presses == std::vector{idOf("CardMiniGameButtonYPress")});
        w.clear(w.view);   // the press takes the row away
        w.frames(w.table, 3900);
        CHECK_EQ(see(w.view), "Stop Autoplay");

        w.clear(w.view);
        w.view.players = 0;
        w.table.phase(Phase::Caught).mark(false).swapped(-1).put<int32_t>(0xDC, 0);
        const size_t lines = w.log.lines().size();
        for (int n = 0; n < 14; ++n) {
            w.frames(w.table, 1000);
            CHECK_EQ(see(w.view), "");
            w.toggle(w.table);   // the player sees no such key: nothing happens
        }
        CHECK_EQ(w.log.count("Autoplay is off"), 0);
        CHECK_EQ(w.log.count("Autoplay is on"), 1);
        CHECK(w.log.lines().size() <= lines + 2);   // the scene itself

        w.table.leave(2).phase(Phase::Ready);
        w.view.players = 2;
        w.ready(w.view);
        w.frames(w.table, 400);
        CHECK_EQ(see(w.view), "Start, Stop Autoplay, Back");
        w.toggle(w.table);
        w.frames(w.table, 32);
        CHECK_EQ(see(w.view), "Start, Autoplay, Back");
        CHECK_EQ(w.log.last(), "Autoplay is off: the player turned it off");
    }
}

TEST(our_row_is_back_before_the_scene_begins) {   // the players go without a message, and our row is alone on the screen
    for (const bool on : {false, true}) {
        const std::string ours = on ? "Stop Autoplay" : "Autoplay";
        AtTable w;
        w.table.sit(3, 5000, 60);
        if (on) w.toggle(w.table);
        w.deal(2, true);
        w.offer(kAccuseCode);
        w.frames(w.table, on ? 700 : 200);
        if (!on) {
            w.playerPresses(w.table, "CardMiniGameButtonYPress");
            w.table.actions({});
        }
        w.clear(w.view);   // the press takes the row away
        w.frames(w.table, 1000);
        CHECK_EQ(see(w.view), ours);

        w.view.players = 0;
        w.table.phase(Phase::Caught).mark(false);
        w.frame(w.table);
        CHECK_EQ(see(w.view), "");
        w.frames(w.table, 14'000);
        CHECK_EQ(see(w.view), "");

        const int added = w.ui.count("addRow");
        w.table.leave(2).phase(Phase::Ready);
        w.view.players = 2;
        w.frames(w.table, 1000);
        CHECK_EQ(see(w.view), ours);
        CHECK_EQ(w.ui.count("addRow"), added + 1);
        w.ready(w.view);
        AtTable::takesReady(w.table);
        w.frames(w.table, 1600);
        CHECK_EQ(see(w.view), "Start, " + ours + ", Back");
        CHECK_EQ(w.log.count("Autoplay presses Start"), on ? 1 : 0);   // it is still on
        CHECK_EQ(w.log.count("Autoplay is off"), 0);
    }
}

TEST(the_autoplay_key_after_the_scene_vanished) {   // the screen is gone without a message: it is not looked at any more
    AtTable w;
    w.clear(w.view);
    w.view.players = 0;
    w.frames(w.table, 200);
    w.close(w.view);
    w.toggle(w.table);
    CHECK_EQ(w.log.last(), "Autoplay is on");
}

// The row goes at once when Accuse is pressed, the sign stays until the game judges.
TEST(no_word_about_a_missing_accuse_after_the_press) {
    const char* const missing = "Seat 2 cheats, but the game does not offer Accuse now";
    for (const bool byHand : {false, true}) {
        AtTable w;
        if (!byHand) w.toggle(w.table);
        w.deal(2, true);
        w.offer(kAccuseCode);
        w.frames(w.table, byHand ? 200 : 700);
        if (byHand) {
            w.playerPresses(w.table, "CardMiniGameButtonYPress");
            w.table.actions({});
        }
        w.clear(w.view);
        w.frames(w.table, 3900);
        CHECK_EQ(w.log.count(byHand ? "The player presses Accuse" : "Autoplay presses Accuse"), 1);
        CHECK_EQ(w.log.count(missing), 0);
        w.table.mark(false);
        w.frames(w.table, 100);
        CHECK_EQ(w.log.count("The sign of cheating is gone"), 1);

        w.table.mark(true);   // the next one is told as before
        w.frames(w.table, 100);
        CHECK_EQ(w.log.count(missing), 1);
    }
    AtTable w;   // another key does not count
    w.deal(2, true);
    w.offer(kAccuseCode);
    w.frames(w.table, 200);
    w.toggle(w.table);
    w.table.actions({{idOf("CardMiniGameButtonB"), kMoveCode}});
    w.playerPresses(w.table, "CardMiniGameButtonB");
    w.clear(w.view);
    w.table.actions({});
    w.frames(w.table, 200);
    CHECK_EQ(w.log.count(missing), 1);
    w.table.mark(false);   // nobody was accused
    w.frames(w.table, 100);
    CHECK_EQ(w.log.last(), "The sign of cheating is gone");
}

// Between the look at the table and the press everything can change. The game does not check anything: a false accusation costs all the money.
TEST(the_last_look_before_accuse) {
    const uint32_t accuse = idOf("CardMiniGameButtonYPress");
    const std::vector<std::function<void(FakeTable&)>> changes = {
        [](FakeTable&) {},
        [](FakeTable& t) { t.mark(false); },
        [&](FakeTable& t) { t.actions({{accuse, kOwnCheatCode}}); },
        [&](FakeTable& t) { t.actions({{accuse, kMoveCode}}); },
        [](FakeTable& t) { t.actions({}); },
    };
    for (size_t i = 0; i < changes.size(); ++i) {
        AtTable w;
        w.toggle(w.table);
        w.deal(2, true);
        w.offer(kAccuseCode);
        w.betweenLookAndPress = [&] { changes[i](w.table); };
        for (int n = 0; n < 60; ++n, w.now += 16) {
            if (w.presses.empty()) w.table.mark(true).actions({{accuse, kAccuseCode}});
            w.frame(w.table);
        }
        CHECK_EQ(w.presses.size(), i == 0 ? 1 : 0);
        CHECK_EQ(w.log.count("Autoplay wanted Accuse, but it is too late"), i == 0 ? 0 : 1);
    }
}

TEST(kliff_never_cheats) {   // the same key at the same place
    AtTable w;
    w.toggle(w.table);
    w.deal(2, true);
    w.offer(kOwnCheatCode, "Change Dice");
    w.frames(w.table, 3000);
    CHECK_EQ(see(w.view), "Stop Autoplay, Change Dice");
    CHECK(w.presses.empty());
    const uint32_t id = idOf("CardMiniGameButtonYPress");
    w.table.actions({{id, kOwnCheatCode}, {id, kAccuseCode}});   // the game takes the first one with this number
    w.frames(w.table, 3000);
    CHECK_EQ(see(w.view), "Stop Autoplay, Change Dice");
    CHECK(w.presses.empty());
    w.playerPresses(w.table, "CardMiniGameButtonYPress");
    CHECK_EQ(w.log.count("The player presses Change Dice"), 1);
    CHECK_EQ(w.log.last(), "Autoplay is off: the player pressed a key");
}

TEST(no_sign_no_accusation) {
    AtTable w;
    w.toggle(w.table);
    w.deal(2, false);
    w.offer(kAccuseCode);
    w.frames(w.table, 3000);
    CHECK(w.presses.empty());
    CHECK_EQ(see(w.view), "Stop Autoplay, Accuse");
    w.table.mark(true);
    w.frames(w.table, 400);
    w.table.mark(false);
    w.frames(w.table, 3000);
    CHECK(w.presses.empty());
    CHECK_EQ(see(w.view), "Stop Autoplay, Accuse");
    CHECK_EQ(w.log.count("The sign of cheating is gone"), 1);
}

TEST(autoplay_waits_for_the_tables_list) {
    AtTable w;
    w.toggle(w.table);
    w.table.actions({{idOf("CardMiniGameButtonB"), kMoveCode}});
    w.frames(w.table, 5000);
    CHECK(w.presses.empty());
    CHECK_EQ(w.log.count("Autoplay is off"), 0);
    CHECK_EQ(w.log.count("The table does not take Start"), 1);
    AtTable::takesReady(w.table);
    w.frame(w.table);
    CHECK_EQ(w.presses.size(), 1);
}

TEST(a_grey_row_may_be_missing_from_the_list) {
    AtTable w;
    w.clear(w.view);
    w.row(w.view, "CardMiniGameButtonAPress", "Start");
    w.row(w.view, "CardMiniGameButtonB", "Back", true);
    w.table.actions({{idOf("CardMiniGameButtonAPress"), kMoveCode}});
    w.toggle(w.table);
    w.frames(w.table, 1600);
    CHECK_EQ(w.presses.size(), 1);
    CHECK_EQ(w.log.count("The table does not take"), 0);
}

// ---- What is seen

TEST(five_card_sticks_on_the_screen) {
    AtTable w(Game::FiveCard, kFive);
    const uint8_t first[16] = {1, 0, 4, 2}, second[16] = {0, 0, 9, 1}, kliffs[16] = {0, 0, 5, 3};
    w.deal(4, false);
    w.frame(w.table, {{kFive, 1, second}});   // not in the bets
    w.bets();
    w.frames(w.table, 100);
    w.session.stickShown(kFive, 1, 0, second, w.at());   // nobody is updating the table
    w.table.put<uint8_t>(0x10B, 1);
    w.frame(w.table, {{kFive, 1, second}});   // the hands are laid down
    w.table.put<uint8_t>(0x10B, 0);
    w.frames(w.table, 100);
    CHECK_EQ(w.log.count(" shows "), 0);
    w.frame(w.table, {{kFive, 0, kliffs}, {kDuo, 1, second}, {kFive, 1, first}, {kFive, 1, second}});
    CHECK_EQ(w.log.count("seat 2 shows red 4"), 1);
    CHECK_EQ(w.log.count(" shows "), 1);

    w.table.phase(Phase::Result).pot(0).bet(0, 0, NoMove).bet(2, 0, NoMove);
    w.frames(w.table, 100);
    w.deal(4, false);
    w.frames(w.table, 100);
    w.bets();
    w.frames(w.table, 100);
    CHECK_EQ(w.log.count(" shows "), 1);   // the stick of the last deal is forgotten
    w.frame(w.table, {{kFive, 1, second}});
    CHECK_EQ(w.log.count("seat 2 shows yellow 9"), 1);
}

TEST(a_tie_deals_new_sticks) {   // no tie of a card game has been recorded: it may go on to the bets without the phase Deal
    AtTable w(Game::FiveCard, kFive);
    const uint8_t first[16] = {1, 0, 4, 2}, second[16] = {0, 0, 9, 1};
    w.deal(4, false);
    w.frames(w.table, 100);
    w.bets();
    w.frames(w.table, 100);
    w.frame(w.table, {{kFive, 1, first}});
    CHECK_EQ(w.log.count("seat 2 shows red 4"), 1);
    for (const Phase phase : {Phase::Open, Phase::Result, Phase::Regame}) {
        w.table.phase(phase);
        w.frames(w.table, 100);
    }
    w.bets();
    w.frames(w.table, 100);
    CHECK_EQ(w.log.count("A tie: Kliff, seat 2 play again"), 1);
    CHECK_EQ(w.log.count("seat 2 shows red 4"), 1);
    w.frame(w.table, {{kFive, 1, second}});
    CHECK_EQ(w.log.count("seat 2 shows yellow 9"), 1);
}

TEST(hidden_sticks_leave_no_trace) {
    std::vector<std::string> logs[2];
    for (int i = 0; i < 2; ++i) {
        AtTable w;
        w.deal(4, false);
        w.table.hand(0, {fake::duo(3, 1), fake::duo(8)}).hand(2, {fake::duo(4), i ? fake::duo(9, 1) : fake::duo(1)});
        w.frames(w.table, 100);
        w.bets();
        w.turn(w.view);
        w.frames(w.table, 100);
        w.table.phase(Phase::Open).winner(2);
        w.clear(w.view);
        w.frames(w.table, 100);
        logs[i] = w.log.lines();
    }
    CHECK(logs[0] == logs[1]);
    CHECK(logs[0].size() > 5);
}

TEST(nothing_is_written_every_frame) {
    AtTable w;
    w.deal(2, true);
    w.offer(kAccuseCode);
    w.frames(w.table, 1500);
    w.bets();
    w.turn(w.view);
    w.frames(w.table, 1500);   // the table's list is empty: that is said once
    const size_t lines = w.log.lines().size();
    w.frames(w.table, 10'000);
    CHECK_EQ(w.log.lines().size(), lines);
}
