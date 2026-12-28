// The table and the rows go in; the light, the presses and the journal come out. Tables built by hand first, then the recorded games.
#include "player.h"

#include <algorithm>
#include <memory>

#include "../tools/thread_time.h"
#include "advice/round.h"
#include "autoplay.h"
#include "check.h"
#include "fake_table.h"
#include "fake_ui.h"
#include "game/key_map.h"
#include "scratch.h"
#include "session.h"
#include "table/codes.h"
#include "words.h"

using namespace fake;

namespace {

constexpr uint8_t kMoveCode = 1;   // the codes of the moves are not known, and nobody asks for them
constexpr uint8_t bit(Move move) { return static_cast<uint8_t>(1 << move); }

// The rows that are lit now: "Raise 45%", "Accuse"; "" if none is. More than one, or a grey one, fails the test.
std::string lit(const FakeView& view) {
    std::string all;
    for (const FakeWidget* w : view.rows) {
        if (!w->root->classes.contains("rg-lit")) continue;
        CHECK(!w->off);
        CHECK(all.empty());
        const FakeElement* percent = w->root->inner;
        all += w->label + (percent->classes.contains("!cpp-none") ? "" : " " + percent->text);
    }
    return all;
}
std::string text(const Advice& advice) { return std::string(nameOf(advice.move)) + " " + std::to_string(advice.percent) + "%"; }

uint8_t offered(const FakeView& view) {   // a bit for each move whose row is not grey
    uint8_t moves = 0;
    for (const FakeWidget* w : view.rows)
        if (const Move move = moveOf(keyOf(w->action, true)); move != NoMove && !w->off) moves |= bit(move);
    return moves;
}

// The interface, the mod and a clock with a frame every 16 ms.
struct Mod {
    FakeUi ui;
    FakeView& view = ui.view(0x0009);
    Screen screen{ui};
    Autoplay bot;
    TestJournal log{"player-" + std::to_string(++made)};
    Player player{screen, bot, log.journal};
    Round twin;   // sees the same tables: what the advice has to be
    std::vector<ListedAction> actions;
    uint64_t now = 100'000;
    static inline int made = 0;   // each has a journal of its own

    Mod() { ui.screen = &screen, ui.clear(view); }

    Key frame(const TableView& table, const CheatMarks& marks) {
        now += 16;
        twin.see(table);
        return player.frame(table, marks, actions, now);
    }
    // The rows of Kliff's turn, and the table's list with them.
    void turn(bool check, bool call) {
        ui.clear(view);
        ui.turn(view, check, call);
        actions.assign(6, {7, kMoveCode});
    }
    void noRows() { ui.clear(view), actions.clear(); }
    std::string expected() { return text(twin.advise(offered(view))); }
    std::vector<std::string> lines(const std::string& start) const {
        std::vector<std::string> found;
        for (const std::string& line : log.lines())
            if (line.starts_with(start)) found.push_back(line);
        return found;
    }
};

// Kliff in seat 0 and one opponent in seat 2 at a table of Duo. The table answers to the moves as the game does.
struct Play : Mod {
    FakeTable t{Game::Duo};
    std::vector<std::string> presses;

    Play() {
        t.sit(2, 1500, 60).phase(Phase::Deal).hand(0, {duo(2), duo(5)}).hand(2, {duo(4), duo(9, 1)}, -1);
        run(100);
    }
    void run(uint64_t ms) {
        for (const uint64_t end = now + ms; now < end;) step();
    }
    void step() {
        const Reading r = t.read();
        const std::string was = lit(view);
        const Key key = frame(r.view, r.marks);
        if (key == Key::None) return;
        presses.push_back(nameOf(key));
        CHECK(!lit(view).empty() && lit(view) == was);   // it was there to be seen before
        CHECK(lit(view).starts_with(nameOf(key)));
        press(key);
    }
    void press(Key key) {   // Session puts the light out, the game takes the rows away and makes the move
        screen.dark();
        noRows();
        if (moveOf(key) != NoMove) act(moveOf(key));
    }
    void bets(int first, int64_t ante = 100) {   // the bets begin; the sticks are turned over at once
        int64_t pot = 0;
        for (int i = 0; i < kSeats; ++i)
            if (t.read().view.seats[i].here) t.bet(i, ante, NoMove), pot += ante;
        t.pot(pot).stakes(ante, 100).canCheck(true).first(first).turn(first).moves(made_ = 0).phaseTime(0.5f).phase(Phase::Bet);
        t.hand(2, {duo(4), duo(9, 1)}, 0);
        noRows();
        run(100);
    }
    void act(Move decision) {   // the one on turn makes his move; nobody has looked yet
        const Bets before = betsOf(t.read().view);
        const int seat = before.turn;
        const Bets after = apply(before, seat, decision);
        t.bet(seat, after.bet[seat], shown(before, seat, decision).move).money(seat, after.money[seat]).pot(after.pot).canCheck(after.canCheck);
        if (!after.done) t.turn(after.turn).moves(++made_);
    }
    void rows() {   // Kliff's turn: Check and Call as the game offers them
        const TableView table = t.read().view;
        turn(table.canCheck, table.pot != 2 * table.ante);
    }
    std::string look() {   // the light after one more frame
        step();
        return lit(view);
    }

private:
    int made_ = 0;
};

}  // namespace

// ---- The light

TEST(advice_lights_the_row_within_300ms) {
    Play p;
    p.bets(2);
    CHECK_EQ(lit(p.view), "");
    p.act(Raise);
    p.run(2000);   // the turn is Kliff's already, but his rows come two seconds later
    CHECK_EQ(lit(p.view), "");
    CHECK(p.lines("Advice").empty());
    p.rows();
    CHECK_EQ(lit(p.view), "");
    p.run(300);
    CHECK_EQ(lit(p.view), p.expected());
    CHECK_EQ(p.lines("Advice").size(), 1);
}

TEST(every_turn_has_its_own_light) {
    Play p;
    p.bets(0);
    p.rows();
    const std::string first = p.look();
    CHECK_EQ(first, p.expected());
    p.press(Key::Check);
    p.run(3000);
    p.act(Raise);
    p.run(2000);
    p.rows();
    CHECK_EQ(lit(p.view), "");   // the old light does not come back with the new rows
    const std::string second = p.look();
    CHECK_EQ(second, p.expected());
    CHECK(first != second);
    CHECK_EQ(p.lines("Advice").size(), 2);
}

TEST(one_computation_per_turn) {
    Play p;
    p.bets(0);
    p.rows();
    const std::string light = p.look();
    const size_t calls = p.ui.calls.size();
    const ThreadTimer timer;
    for (int i = 0; i < 20'000; ++i) p.step();
    CHECK(timer.ms() < 1000);   // one computation takes about half a millisecond
    CHECK_EQ(p.ui.calls.size(), calls);
    CHECK_EQ(lit(p.view), light);
    CHECK_EQ(p.lines("Advice").size(), 1);
}

// Four players of Duo: in one frame the sticks are turned over, all the worlds are built anew, and Kliff's rows come.
TEST(the_dearest_frame) {
    std::vector<double> times;
    for (int i = 0; i < 100; ++i) {
        Mod m;
        FakeTable t(Game::Duo);
        const auto hands = [&](int open) {
            t.hand(0, {duo(2), duo(6)}).hand(1, {duo(4), duo(9)}, open).hand(2, {duo(6, 1), duo(1)}, open).hand(3, {duo(8), duo(1, 1)}, open);
        };
        t.sit(1, 1500, 30).sit(2, 1500, 60).sit(3, 1500, 70).phase(Phase::Deal);
        hands(-1);
        const auto see = [&] {
            const Reading r = t.read();
            const ThreadTimer timer;
            m.player.frame(r.view, r.marks, m.actions, m.now += 16);
            return timer.ms();
        };
        see();
        for (int seat = 0; seat < kSeats; ++seat) t.bet(seat, 100, NoMove);
        t.pot(400).turn(0).phase(Phase::Bet);
        see();
        hands(0);
        m.turn(true, false);
        times.push_back(see());
        CHECK_EQ(m.lines("Advice").size(), 1);
    }
    std::ranges::sort(times);
    std::printf("the dearest frame: %.2f ms, 95 of 100 within %.2f ms\n", times[50], times[94]);
    CHECK(times[94] <= 2.0);
}

TEST(rows_built_again_keep_the_light) {   // the help, or another controller
    Play p;
    p.bets(0);
    p.rows();
    const std::string light = p.look();
    p.rows();
    CHECK_EQ(lit(p.view), light);   // not even a frame without it
    CHECK_EQ(p.look(), light);
    p.noRows();
    p.run(1000);
    CHECK_EQ(lit(p.view), "");
    p.rows();
    CHECK_EQ(lit(p.view), light);
    p.ui.clear(p.view);   // other rows for a while
    p.ui.row(p.view, "SomethingElse", "Close");
    CHECK_EQ(p.look(), "");
    p.rows();
    CHECK_EQ(p.look(), light);
    CHECK_EQ(p.lines("Advice").size(), 1);
}

TEST(grey_rows_are_not_offered) {
    for (const char* only : {"CardMiniGameButtonRB", "CardMiniGameButtonRT", "CardMiniGameButtonX", "CardMiniGameButtonY", "CardMiniGameButtonB"}) {
        Play p;
        p.bets(0);
        p.actions.assign(6, {7, kMoveCode});
        for (const char* action : {"CardMiniGameButtonRB", "CardMiniGameButtonRT", "CardMiniGameButtonX", "CardMiniGameButtonY", "CardMiniGameButtonB"})
            p.ui.row(p.view, action, nameOf(keyOf(action, true)), std::string(action) != only);
        CHECK(p.look().starts_with(nameOf(keyOf(only, true))));
        CHECK_EQ(lit(p.view), p.expected());
    }
}

TEST(a_row_turns_grey_during_the_turn) {
    Play p;
    p.bets(2);
    p.act(Raise);
    p.rows();
    const std::string light = p.look();
    const uint8_t all = offered(p.view);
    const Advice best = p.twin.advise(all);
    p.ui.clear(p.view);
    for (const Move move : {Check, AllIn, Half, Raise, Call, Fold})   // the advised one is grey now
        p.ui.row(p.view, actionOf(keyOf(move)), nameOf(move), !(all >> move & 1) || move == best.move);
    CHECK_EQ(lit(p.view), "");
    const std::string other = p.look();
    CHECK(!other.empty() && other != light);
    CHECK_EQ(other, p.expected());
    CHECK_EQ(p.lines("Advice").size(), 2);
    p.rows();
    CHECK_EQ(p.look(), light);
}

TEST(nothing_is_lit_that_the_table_does_not_take) {   // the rows are there, its list is not
    Play p;
    p.bets(0);
    p.rows();
    const std::string light = p.look();
    p.actions.clear();
    CHECK_EQ(p.look(), "");
    p.actions.assign(6, {7, kMoveCode});
    CHECK_EQ(p.look(), light);
    CHECK_EQ(p.lines("Advice").size(), 1);
}

TEST(same_picture_same_number) {
    const auto play = [](uint64_t wait) {
        Play p;
        p.bets(2);
        p.run(wait);
        p.act(Check);
        p.run(wait);
        p.rows();
        return p.look();
    };
    CHECK_EQ(play(100), play(5000));
}

TEST(a_stick_shown_during_the_turn_changes_the_number) {
    Play p;
    p.bets(0);
    p.t.hand(2, {duo(4), duo(9, 1)}, 1);   // he turns over another one
    p.rows();
    const std::string first = p.look();
    p.t.hand(2, {duo(4), duo(10)}, 1);
    const std::string second = p.look();
    CHECK_EQ(second, p.expected());
    CHECK(first != second);
    CHECK_EQ(p.lines("Advice").size(), 2);
}

TEST(the_stick_with_the_number_0_counts_too) {
    Play p;
    p.bets(0);
    p.t.hand(2, {duo(4), duo(1)}, -1);
    p.rows();
    Mod late;   // comes when it is open already
    const Reading closed = p.t.read();
    late.turn(true, false);
    late.frame(closed.view, closed.marks);
    const std::string before = lit(late.view);
    p.t.hand(2, {duo(4), duo(1)}, 1);
    const Reading open = p.t.read();
    late.frame(open.view, open.marks);
    CHECK_EQ(lit(late.view), late.expected());
    CHECK(before != lit(late.view));
}

TEST(light_gone_after_the_move) {
    Play byHand;
    byHand.bets(0);
    byHand.rows();
    byHand.step();
    byHand.screen.dark();   // Session does it when the key comes, before the game takes the rows away
    byHand.ui.clear(byHand.view);
    byHand.actions.clear();
    byHand.run(300);         // the table has not changed yet
    byHand.act(Check);
    byHand.run(100);
    byHand.rows();           // rows without a turn: nothing may shine there
    CHECK_EQ(lit(byHand.view), "");
    CHECK_EQ(byHand.look(), "");

    Play timeOut;            // the game moves for him, and no key is pressed
    timeOut.bets(0);
    timeOut.rows();
    CHECK(timeOut.look() != "");
    timeOut.act(Check);
    CHECK_EQ(timeOut.look(), "");   // the rows are still there

    Play passed;             // the turn goes on a moment before the move is written down
    passed.bets(0);
    passed.rows();
    passed.step();
    passed.noRows();
    passed.t.turn(2);
    passed.step();
    passed.ui.turn(passed.view);
    CHECK_EQ(lit(passed.view), "");

    Play last;               // his was the last move: the table waits for two seconds, and the turn stays his
    last.bets(2);
    last.act(Raise);
    last.rows();
    last.step();
    last.noRows();
    last.act(Call);
    CHECK_EQ(last.t.read().view.turn, 0);
    last.run(1000);
    last.ui.turn(last.view, false, true);
    CHECK_EQ(lit(last.view), "");
    CHECK_EQ(last.look(), "");
}

TEST(rows_after_a_fold_stay_dark) {
    Play p;
    p.t.sit(1, 1500, 30).hand(1, {duo(6), duo(7)});
    p.bets(0);
    p.rows();
    p.step();
    p.noRows();
    p.act(Fold);
    p.run(100);
    p.t.turn(0);   // whatever the table says
    p.rows();
    CHECK_EQ(p.look(), "");
}

// ---- Accuse

TEST(accuse_beats_advice_light) {
    Play p;
    p.bets(0);
    p.rows();
    CHECK(p.look() != "");
    p.t.phase(Phase::Open).opens(2, true);
    p.ui.row(p.view, "CardMiniGameButtonYPress", "Accuse");   // the rows of the turn are still there
    p.actions.push_back({8, kAccuseCode});
    CHECK_EQ(p.look(), "Accuse");
    p.run(1000);
    CHECK_EQ(lit(p.view), "Accuse");
    p.t.opens(2, false);
    CHECK_EQ(p.look(), "");
}

TEST(accuse_only_with_code_0xb) {
    for (const uint8_t code : {kOwnCheatCode, kAccuseCode}) {
        Play p;
        p.t.first(2).step(2).mark(true);   // seat 2 deals
        p.ui.row(p.view, "CardMiniGameButtonYPress", code == kAccuseCode ? "Accuse" : "Change Dice");
        p.actions = {{8, code}};
        p.bot.toggle(p.now);
        CHECK_EQ(p.look(), code == kAccuseCode ? "Accuse" : "");
        CHECK_EQ(p.lines("Keys").back(), code == kAccuseCode ? "Keys: Accuse" : "Keys: Change Dice or Hide Hand");
        p.run(1000);
        CHECK_EQ(p.presses.size(), code == kAccuseCode ? 1 : 0);
    }
}

// ---- Autoplay

TEST(autoplay_presses_what_is_lit) {
    Play p;
    p.bot.toggle(p.now);
    p.bets(2);
    p.act(Raise);
    p.run(2000);
    p.rows();
    p.step();
    const std::string light = lit(p.view);
    p.run(1400);
    CHECK_EQ(p.presses.size(), 0);
    CHECK_EQ(lit(p.view), light);
    p.run(200);
    if (!CHECK_EQ(p.presses.size(), 1)) return;
    CHECK(light.starts_with(p.presses[0]));
    CHECK_EQ(lit(p.view), "");
    CHECK(p.bot.on());
}

TEST(another_number_is_seen_before_the_press_too) {
    Play p;
    p.bot.toggle(p.now);
    p.bets(0);
    p.rows();
    p.step();
    const std::string first = lit(p.view);
    p.run(1300);
    p.t.hand(2, {duo(1), duo(9, 1)}, 0);   // a stick is turned over
    p.step();
    const std::string second = lit(p.view);
    CHECK(first != second && first.starts_with("Check ") && second.starts_with("Check "));
    p.run(1450);
    CHECK(p.presses.empty());
    p.run(100);
    CHECK_EQ(p.presses.size(), 1);
}

TEST(an_unknown_hand_gives_the_control_back) {
    Play p;
    p.t.hand(0, {duo(2), duo(5)}).put<uint8_t>(0x10B, 0);
    p.bot.toggle(p.now);
    p.t.hand(0, {});
    p.bets(0);
    p.rows();
    p.run(1400);
    CHECK_EQ(lit(p.view), "");
    CHECK(p.bot.on());   // it may still come
    p.run(200);
    CHECK(!p.bot.on());
    CHECK_EQ(p.bot.reason(), "no advice for this turn");
    CHECK(p.presses.empty());
    CHECK(p.lines("No advice") == std::vector<std::string>{"No advice for this turn: Kliff's hand is not known"});
    p.t.hand(0, {duo(2), duo(5)}, -1);   // it does come
    CHECK_EQ(p.look(), p.expected());
}

TEST(half_a_hand_gives_no_advice) {   // the journal does not make up a reason
    Play p;
    p.t.hand(0, {duo(2)});
    p.bets(0);
    p.rows();
    CHECK_EQ(p.look(), "");
    p.run(1000);
    CHECK(p.lines("No advice") == std::vector<std::string>{"No advice for this turn"});
}

TEST(joined_in_the_middle_of_his_turn) {
    Mod m;
    FakeTable t(Game::Duo);
    t.sit(2, 1200, 60).hand(0, {duo(2), duo(5)}).hand(2, {duo(4), duo(9, 1)}).bet(0, 100, NoMove).bet(2, 300, Raise).money(0, 1400);
    t.pot(400).canCheck(false).moves(2).turn(0).phaseTime(3).phase(Phase::Bet);
    m.turn(false, true);
    const Reading r = t.read();
    CHECK(m.frame(r.view, r.marks) == Key::None);
    CHECK_EQ(lit(m.view), m.expected());
    CHECK(lit(m.view) != "");
}

// ---- The journal

TEST(journal_has_the_round) {
    Play p;
    p.t.hand(0, {duo(3, 1), duo(8, 1)});   // the best hand there is
    p.bets(2);
    p.act(Raise);
    p.run(100);
    p.rows();
    p.step();
    const std::string advice = text(p.twin.advise(offered(p.view)));
    CHECK(advice.ends_with(" 100%"));
    p.noRows();
    p.act(Raise);
    p.run(100);
    p.act(Fold);
    p.run(100);
    CHECK_EQ(p.log.count("red 9"), 0);   // his hidden stick
    p.t.phase(Phase::Result).winner(0).pot(0).bet(0, 0, NoMove).bet(2, 0, NoMove).money(0, 1800);
    p.run(100);
    const std::vector<std::string> told{
        "Table: Duo, game 0001, stake 1.00. Kliff sits in seat 0 with 15.00; seat 2: 15.00, skill 60",
        "Round 1, seen from the bets on: pot 2.00, first seat 2. Bets: Kliff 1.00, seat 2 1.00",
        "Kliff's hand: red 3, red 8",
        "seat 2 shows yellow 4",
        "seat 2: Raise, puts 2.00. Pot 4.00",
        "Keys: Check (grey), All-in, Half-Pot, Raise, Call, Fold",
        "Advice: " + advice.substr(0, advice.rfind(' ')) + ", 100%",
        "Kliff: Raise, puts 4.00. Pot 8.00",
        "seat 2: Fold. Pot 8.00",
    };
    std::vector<std::string> lines = p.log.lines();
    CHECK(lines.back().starts_with("Round 1 is over: Kliff wins."));
    lines.pop_back();
    lines[1] = told[1];   // "seen from" is a matter of RoundLog
    CHECK_EQ(lines.size(), told.size());
    for (size_t i = 0; i < std::min(lines.size(), told.size()); ++i) CHECK_EQ(lines[i], told[i]);
}

TEST(an_impossible_move_is_explained) {
    Play p;
    p.bets(2);
    p.act(AllIn);   // nobody does it with money to spare
    p.run(100);
    const auto lines = p.lines("Impossible");
    if (!CHECK_EQ(lines.size(), 1)) return;
    CHECK_EQ(lines[0],
             "Impossible: seat 2 with skill 60: All-in, puts 15.00. It fits none of 17 cases. The bets before: pot 2.00, stake 1.00, "
             "Check is possible, nobody has moved; Kliff: bet 1.00, has 15.00, no move; seat 2: bet 1.00, has 15.00, no move");
    p.rows();
    CHECK_EQ(p.look(), p.expected());   // the advice goes on without this move
}

TEST(an_impossible_first_move_is_explained_by_the_bets_before_it) {
    Play p;
    p.t.money(0, 1400).money(2, 1400).bet(0, 100, NoMove).bet(2, 100, NoMove).pot(200).stakes(100, 100);
    p.run(100);
    p.t.canCheck(true).first(2).turn(2).phaseTime(0.5f).phase(Phase::Bet).hand(2, {duo(4), duo(9, 1)}, 0);
    p.act(AllIn);
    p.run(100);
    const auto lines = p.lines("Impossible");
    if (!CHECK_EQ(lines.size(), 1)) return;
    CHECK_EQ(lines[0],
             "Impossible: seat 2 with skill 60: All-in, puts 14.00. It fits none of 17 cases. The bets before: pot 2.00, stake 1.00, "
             "Check is possible, nobody has moved; Kliff: bet 1.00, has 14.00, no move; seat 2: bet 1.00, has 14.00, no move");
}

TEST(hidden_hands_change_nothing) {
    std::vector<std::string> logs[2], lights[2];
    for (int i = 0; i < 2; ++i) {
        Play p;
        const auto deal = [&] { p.t.hand(2, {duo(4), i ? duo(9, 1) : duo(1)}, 0); };
        p.bot.toggle(p.now);
        p.bets(2);
        deal();
        p.act(Check);
        p.run(500);
        for (const Move his : {Raise, Call}) {
            p.rows();
            p.run(1000);
            lights[i].push_back(lit(p.view));
            p.run(600);
            if (p.t.read().view.turn != 2) break;
            p.act(his);
            p.run(1000);
        }
        logs[i] = p.log.lines();
    }
    CHECK(!lights[0].empty() && lights[0][0] != "");
    CHECK(lights[0] == lights[1]);
    CHECK(logs[0] == logs[1]);
}

// ---- Together with Session: the table's own list, the real way of a press

namespace {

uint32_t idOf(std::string_view action) { return static_cast<uint32_t>(std::hash<std::string_view>()(action)); }

struct Whole : GameSide, ClassNames {
    FakeUi ui;
    TestJournal log{"player-" + std::to_string(++Mod::made)};
    FakeTable t;
    Session session{ui, *this, *this, log.journal};
    FakeView& view = ui.view(0x0009);
    uint64_t now = 100'000;
    std::vector<uint32_t> presses;

    explicit Whole(Game game = Game::Duo) : t(game) { t.gameId(0x0009).put<uint8_t>(0x10B, 0); }

    At at() const { return {now, 1}; }
    void clear() { ui.clear(view), session.rowsGone(&view, view.game, at()); }
    void turn(std::initializer_list<Move> moves) {
        clear();
        for (const Move move : moves) {
            session.beforeRow(&view, view.game, actionOf(keyOf(move)), nameOf(move), at());
            ui.row(view, actionOf(keyOf(move)), nameOf(move));
            session.rowAdded(&view, view.game, actionOf(keyOf(move)), nameOf(move), false, at());
        }
    }
    void run(uint64_t ms) {
        for (const uint64_t end = now + ms; now < end; now += 16) session.frame(const_cast<void*>(t.table()), at());
    }
    void key(const char* action) { session.pressed(const_cast<void*>(t.table()), idOf(action), at()); }
    uint32_t actionId(const char* action) override { return idOf(action); }
    void press(void*, uint32_t action) override { presses.push_back(action), t.actions({}), clear(); }
    void noteRows(void*) override {}
    bool rowsAsNoted() override { return true; }
    std::string_view of(const void* object) const override { return t.of(object); }
};

}  // namespace

TEST(through_the_session) {
    Whole w;
    w.t.sit(2, 1500, 60).hand(0, {duo(3, 1), duo(8, 1)}).hand(2, {duo(4), duo(9, 1)}).phase(Phase::Bet);
    w.t.bet(0, 100, NoMove).bet(2, 100, NoMove).pot(200).turn(0).phaseTime(1);
    const ListedAction check{idOf("CardMiniGameButtonRB"), kMoveCode}, fold{idOf("CardMiniGameButtonB"), kMoveCode};
    w.turn({Check, Fold});
    w.t.actions({fold});   // not yet, or not any more: nothing is advised of what the table does not take
    w.run(500);
    CHECK_EQ(lit(w.view), "");
    w.t.actions({check, fold});
    w.run(32);
    CHECK_EQ(lit(w.view), "Check 100%");
    w.key(kOwnAction);
    w.run(1600);
    CHECK(w.presses == std::vector{check.action});
    CHECK_EQ(lit(w.view), "");
    w.t.bet(0, 100, Check).turn(2).moves(1);
    w.run(500);
    CHECK_EQ(w.log.last(), "Kliff: Check. Pot 2.00");
    CHECK_EQ(w.log.count("Advice: Check, 100%"), 1);

    w.t.bet(2, 300, Raise).pot(400).money(2, 1300).turn(0).canCheck(false).moves(2);
    w.turn({Call, Fold});
    w.t.actions({{idOf("CardMiniGameButtonA"), kMoveCode}, fold});
    w.run(100);
    CHECK_EQ(lit(w.view), "Call 100%");
    w.key("CardMiniGameButtonB");   // he knows better
    CHECK_EQ(lit(w.view), "");
    CHECK_EQ(w.log.last(), "Autoplay is off: the player pressed a key");
}

// The logs do not tell whether the game updates a table while a phase begins: up to 5.1 s at the deal, 3.9 s at the bets.
TEST(a_silence_does_not_cost_the_round) {
    std::vector<std::string> logs[2];
    std::string lights[2];
    for (const bool silent : {false, true}) {
        Whole w(Game::FiveCard);
        const auto begins = [&](uint64_t ms) { silent ? void(w.now += ms) : w.run(ms); };
        w.turn({});
        w.t.sit(2, 15000, 70).sit(3, 15000, 70).money(0, 15000).stakes(400, 400);
        w.run(500);
        w.key(kOwnAction);
        w.t.phase(Phase::Deal).pot(1200).bet(0, 400, NoMove).bet(2, 400, NoMove).bet(3, 400, NoMove).first(2);
        w.t.money(0, 14600).money(2, 14600).money(3, 14600);
        begins(5100);
        w.run(5000);
        w.t.hand(0, {five(7), five(2), five(7, 1), five(3), five(5)}).hand(2, {1, 2, 3, 4, 5}).hand(3, {30, 31, 32, 33, 34});
        w.run(500);
        w.clear();
        w.t.phase(Phase::Bet).turn(2).phaseTime(0);
        begins(3900);
        w.run(500);
        w.t.hand(0, {five(2), five(3), five(5), five(7), five(7, 1)}).phaseTime(1);   // put in order: only who saw the deal knows the old one
        w.t.bet(2, 1200, Raise).money(2, 13800).pot(2000).turn(3).moves(1).canCheck(false);
        w.run(500);
        w.t.bet(3, 400, Fold).turn(0).moves(2);
        w.turn({Call, AllIn, Fold});
        w.t.actions({{idOf("CardMiniGameButtonA"), kMoveCode}, {idOf("CardMiniGameButtonRT"), kMoveCode}, {idOf("CardMiniGameButtonB"), kMoveCode}});
        w.run(500);
        lights[silent] = lit(w.view);
        for (const std::string& line : w.log.lines())
            if (!line.starts_with("The table was silent")) logs[silent].push_back(line);
        CHECK_EQ(w.log.count("The table was silent for 5.1 s"), silent);
        CHECK_EQ(w.log.count("The table was silent for 3.9 s"), silent);
        CHECK_EQ(w.log.count("Autoplay is off"), 0);

        w.now += 30'000;   // the game stood still in the middle of his turn
        w.run(5000);
        CHECK_EQ(lit(w.view), lights[silent]);
        CHECK_EQ(w.log.count("Advice"), 1);
        CHECK_EQ(w.log.count("Autoplay is off: the table is gone"), 1);
        CHECK(w.presses.empty());
        CHECK_EQ(w.log.count("Left the table"), 0);
    }
    CHECK(lights[0] != "");
    CHECK_EQ(lights[0], lights[1]);
    CHECK(logs[0] == logs[1]);
}

TEST(another_table_at_the_old_address_starts_anew) {
    const auto comeBack = [](auto change) {
        auto w = std::make_unique<Whole>();
        w->turn({});
        w->t.sit(2, 1500, 60).phase(Phase::Deal).bet(0, 100, NoMove).bet(2, 100, NoMove).pot(200);
        w->run(500);
        w->now += 30'000;
        change(w->t);
        w->run(500);
        return w;
    };
    const auto same = comeBack([](FakeTable&) {});
    CHECK_EQ(same->log.count("Left the table"), 0);
    CHECK_EQ(same->log.count("Table: "), 1);
    const auto seat = comeBack([](FakeTable& t) { t.leave(0).me(1).sit(1, 1500).bet(1, 100, NoMove); });
    CHECK_EQ(seat->log.count("Left the table: it has stopped"), 1);
    CHECK_EQ(seat->log.count("Table: "), 2);
    const auto game = comeBack([](FakeTable& t) { t.gameId(0x0123); });
    CHECK_EQ(game->log.count("Left the table: it has stopped"), 1);
    CHECK_EQ(game->log.count("Table: "), 1);   // not before its own screen has shown something
    const auto next = comeBack([](FakeTable& t) { t.phase(Phase::Ready).bet(0, 0, NoMove).bet(2, 0, NoMove).pot(0); });
    CHECK_EQ(next->log.count("Left the table: it has stopped"), 1);
    CHECK_EQ(next->log.count("Table: "), 2);
}

// ---- The recorded games

namespace {

// A recorded game once more: the table from the log, and the rows that the game had on the screen then.
struct Replay : Mod {
    Game game;
    ShownSticks sticks;
    TableView table{};
    CheatMarks marks;
    int turns = 0, presses = 0, accusations = 0;

    explicit Replay(Game g) : game(g) {}

    void load(const Record& r) {
        const Reading reading = FakeTable(r).read();
        CHECK(reading.ok);
        table = reading.view;
        marks = reading.marks;
        if (table.phase != Phase::Bet) sticks.clear();
        else if (game == Game::FiveCard)   // the log does not tell which stick was on the screen: the first will do
            for (const RecordedSeat& s : r.seats)
                if (!s.hand.empty() && s.hand[0][1]) sticks.show(s.order(), 0, s.hand[0].data());
        sticks.fill(table);
    }
    void rows(int count) {
        noRows();
        if (count == 6) {
            const auto paid = std::ranges::count_if(table.seats, [](const Seat& seat) { return seat.bet > 0; });
            turn(table.canCheck, table.pot != paid * table.ante);
        } else if (table.phase == Phase::Ready) {
            if (count == 2) ui.row(view, "CardMiniGameButtonAPress", "Start");
            ui.row(view, "CardMiniGameButtonB", "Back");
            actions.assign(static_cast<size_t>(count), {7, kMoveCode});
        } else if (count == 1) {   // the same key accuses an opponent, or cheats for Kliff
            const bool own = table.phase == Phase::Roll ? table.turn == table.me : table.phase == Phase::Deal && table.first == table.me;
            ui.row(view, "CardMiniGameButtonYPress", own ? "Cheat" : "Accuse");
            actions = {{8, own ? kOwnCheatCode : kAccuseCode}};
        }
    }
    bool ends(const Record& a, const Record& b) const { return a.actions != b.actions || a.phase != b.phase; }

    void play(const std::vector<Record>& log) {
        for (size_t i = 0; i < log.size();) {
            const Record& r = log[i];
            const bool newRows = i == 0 || ends(log[i - 1], r);
            load(r);
            if (newRows) rows(r.actions);
            CHECK_EQ(lit(view), newRows ? "" : light_);   // the rows of a new turn come without the light of the last one
            const uint64_t end = i + 1 < log.size() ? start_ + static_cast<uint64_t>(1000 * (log[i + 1].time - log[0].time)) : now + 100;
            size_t next = i + 1;
            do {
                const Key key = frame(table, marks);
                check(r);
                if (key == Key::None) continue;
                ++(key == Key::Accuse ? accusations : presses);
                if (key != Key::Start) CHECK(light_.starts_with(nameOf(key)));
                screen.dark();
                noRows();
                light_.clear();
                while (next < log.size() && !ends(r, log[next])) ++next;   // what the player did then is now the answer
                if (key == Key::Accuse) bot.tableGone(), bot.toggle(now);     // to this one there is none: he did not accuse anybody
                break;
            } while (now < end);
            if (next < log.size()) now = std::max(now, start_ + static_cast<uint64_t>(1000 * (log[next].time - log[0].time)));
            i = next;
        }
    }

private:
    void check(const Record& r) {
        const bool his = table.phase == Phase::Bet && table.turn == table.me && r.actions == 6;
        const bool caught = accusable(table, marks) >= 0 && !actions.empty() && actions[0].code == kAccuseCode;
        if (his && light_.empty()) ++turns, light_ = expected();
        if (!his) light_ = caught ? "Accuse" : "";
        CHECK_EQ(lit(view), light_);
    }

    uint64_t start_ = now;
    std::string light_;   // what has to be lit
};

const char* const kLogs[] = {"table-20261222-003016", "table-20261222-003021", "table-20261222-003158", "table-20261222-004731", "table-20261222-005418",
                             "table-20261222-005911", "table-20261222-163352", "table-20261222-165443", "table-20261222-172643", "table-20261222-174402"};

}  // namespace

TEST(recorded_games) {
    if (!rounds()) SKIP("RG_ROUNDS is not set");
    for (const bool autoplay : {false, true}) {
        int turns = 0, presses = 0, accusations = 0;
        for (const char* name : kLogs) {
            const std::vector<Record> log = recorded(name);
            Replay replay(log[0].game);
            if (autoplay) replay.bot.toggle(replay.now);
            replay.play(log);
            CHECK_EQ(replay.lines("Advice: ").size(), replay.turns);
            CHECK_EQ(replay.log.count("Impossible"), 0);
            CHECK_EQ(replay.log.count("No advice"), 0);
            CHECK(!autoplay || replay.bot.on() || std::string(replay.bot.reason()) == "no opponents left");
            turns += replay.turns, presses += replay.presses, accusations += replay.accusations;
        }
        CHECK_EQ(turns, 32);   // every one of them has its light
        CHECK_EQ(presses > 45, autoplay);
        CHECK_EQ(accusations > 20, autoplay);
    }
}
