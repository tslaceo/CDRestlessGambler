// Reading the table: against recorded games, against tables built by hand, and against broken memory.
#include "table/reader.h"

#include <algorithm>
#include <map>

#include "check.h"
#include "fake_table.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>   // last: it turns the word near, which check.h uses, into nothing

using namespace fake;

namespace {

const char* const kLogs[] = {"table-20261222-003016", "table-20261222-003021", "table-20261222-003158", "table-20261222-004731",
                             "table-20261222-005418", "table-20261222-005911", "table-20261222-163352", "table-20261222-165443",
                             "table-20261222-172643", "table-20261222-174402"};

const std::map<std::string, Phase> kPhases = {
    {"SeotdaReady", Phase::Ready}, {"SeotdaDeal", Phase::Deal}, {"SeotdaBet", Phase::Bet}, {"SeotdaOpen", Phase::Open},
    {"SeotdaGameEnd", Phase::GameEnd}, {"JitgoTtaengReady", Phase::Ready}, {"JitgoTtaengDeal", Phase::Deal}, {"JitgoTtaengBet", Phase::Bet},
    {"JitgoTtaengOpen", Phase::Open}, {"JitgoTtaengGameEnd", Phase::GameEnd}, {"CommonResult", Phase::Result},
    {"CommonTryCatchFake", Phase::Caught}, {"CeeLoReady", Phase::Ready}, {"CeeLoRollDice", Phase::Roll}, {"CeeLoBet", Phase::Bet},
    {"CommonDiceOpen", Phase::Open}, {"CeeLoResult", Phase::Result}, {"CeeLoRegame", Phase::Regame}, {"CeeLoTryCatchFake", Phase::Caught}};

constexpr Move kMoveOf[] = {Call, Check, Half, Raise, AllIn, Fold, NoMove};   // by the game's number

uint8_t cardOf(Game game, const Bytes& stick) {
    if (game == Game::Duo) return duo(stick[2], stick[0]);
    return game == Game::FiveCard ? five(stick[2], stick[3]) : stick[2];
}

// A hand whose bytes from `secret` on cannot be touched: reading them stops the test program.
class GuardedHand {
public:
    GuardedHand(const std::vector<Bytes>& hand, size_t secret) {
        SYSTEM_INFO system;
        GetSystemInfo(&system);
        pages_ = static_cast<uint8_t*>(VirtualAlloc(nullptr, 2 * system.dwPageSize, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));
        DWORD before;
        VirtualProtect(pages_ + system.dwPageSize, system.dwPageSize, PAGE_NOACCESS, &before);
        hand_ = pages_ + system.dwPageSize - secret;
        for (size_t i = 0; i < secret; ++i) hand_[i] = hand[i / 16][i % 16];
    }
    ~GuardedHand() { VirtualFree(pages_, 0, MEM_RELEASE); }
    GuardedHand(const GuardedHand&) = delete;
    GuardedHand& operator=(const GuardedHand&) = delete;
    const void* hand() const { return hand_; }

private:
    uint8_t *pages_, *hand_;
};

Bytes stick(int red, int open, int number, int which) {
    Bytes bytes(16);
    bytes[0] = static_cast<uint8_t>(red), bytes[1] = static_cast<uint8_t>(open);
    bytes[2] = static_cast<uint8_t>(number), bytes[3] = static_cast<uint8_t>(which);
    return bytes;
}

// Three at a table, in the middle of the bets.
void bets(FakeTable& t) {
    t.sit(1, 1761, 30).sit(3, 1683, 70).phase(Phase::Bet).turn(3).first(1).phaseTime(2.5f).gameId(4711);
    t.bet(0, 300, Raise).bet(1, 100, Fold).bet(3, 300, Call).pot(700).stakes(300, 100).canCheck(false).moves(2);
}

}  // namespace

TEST(every_recorded_line_reads_as_the_log_says) {
    if (!rounds()) SKIP("RG_ROUNDS is not set");
    int lines = 0;
    for (const char* log : kLogs) {
        for (const Record& r : recorded(log)) {
            ++lines;
            const FakeTable t(r);
            const Reading read = t.read();
            const TableView& v = read.view;
            const int before = check::failures;
            CHECK(read.ok);
            CHECK_EQ(v.game, r.game);
            CHECK_EQ(v.phase, kPhases.at(r.phase));
            CHECK_EQ(v.pot, r.pot);
            CHECK_EQ(v.ante, r.stake);
            CHECK_EQ(v.base, r.base);
            CHECK(v.phaseTime == r.clock);
            CHECK_EQ(v.turn, r.turn);
            CHECK_EQ(v.first, r.first);
            CHECK_EQ(v.winner, r.phase.ends_with("Result") ? r.winner : -1);
            CHECK_EQ(v.fresh, r.dealt == 0);
            CHECK_EQ(v.me, 0);
            CHECK_EQ(v.canCheck, r.xF8[0x105 - 0xF8] == 1);
            CHECK_EQ(v.step, r.game == Game::Duo ? r.x150[1] : r.game == Game::FiveCard ? r.x150[0] : r.dice[0x140 - 0x128]);
            for (int i = 0; i < kSeats; ++i) {
                const RecordedSeat* s = r.at(i);
                const Seat& seat = v.seats[i];
                CHECK_EQ(seat.here, s && !s->left());
                if (!seat.here) continue;
                CHECK_EQ(seat.money, s->money);
                CHECK_EQ(seat.bet, s->bet);
                CHECK_EQ(seat.act, kMoveOf[s->act]);
                CHECK_EQ(seat.mind, s->byte(0x40));
                CHECK_EQ(seat.order, s->order());
                CHECK_EQ(seat.folded, s->byte(0x1E) == 1);
            }
            if (check::failures != before) {
                std::printf("  in %s, line %d: %s\n", log, r.line, describe(v).c_str());
                return;
            }
        }
    }
    CHECK_EQ(lines, 5051);
}

TEST(kliffs_own_hand_in_the_order_it_lies) {
    if (!rounds()) SKIP("RG_ROUNDS is not set");
    int hands[3] = {};
    for (const char* log : kLogs) {
        for (const Record& r : recorded(log)) {
            const TableView v = FakeTable(r).read().view;
            if (!v.seats[0].here) continue;
            const std::vector<Bytes>& hand = r.at(0)->hand;
            const bool rolling = r.phase == "CeeLoRollDice" && r.turn == 0 && r.dice[0x140 - 0x128] < 3;
            const bool seen = !hand.empty() && hand[0][2] && !rolling;       // dice nobody threw yet are zeros
            if (!CHECK_EQ(v.mineCount, seen ? static_cast<int>(hand.size()) : 0)) return;
            for (int j = 0; j < v.mineCount; ++j) CHECK_EQ(v.mine[j], cardOf(r.game, hand[j]));
            if (r.phase.ends_with("Bet")) {
                CHECK_EQ(v.mineCount, r.game == Game::Duo ? 2 : r.game == Game::FiveCard ? 5 : 3);
                ++hands[static_cast<int>(r.game)];
            }
        }
    }
    CHECK(hands[0] > 0 && hands[1] > 0 && hands[2] > 0);
}

TEST(opponents_show_only_what_everybody_sees) {
    if (!rounds()) SKIP("RG_ROUNDS is not set");
    int one = 0, two = 0;
    for (const char* log : kLogs) {
        for (const Record& r : recorded(log)) {
            const TableView v = FakeTable(r).read().view;
            for (int i = 1; i < kSeats; ++i) {
                const Seat& seat = v.seats[i];
                if (!seat.here) { CHECK_EQ(seat.openCount, 0); continue; }
                const std::vector<Bytes>& hand = r.at(i)->hand;
                if (r.game == Game::FiveCard) CHECK_EQ(seat.openCount, 0);       // the record does not tell which one is on the screen
                if (r.game == Game::Duo) {                                       // never both; the first seconds of the bets not even one
                    CHECK_EQ(seat.openCount, !hand.empty() && hand[0][1] ? 1 : 0);
                    if (seat.openCount) CHECK_EQ(seat.open[0], cardOf(r.game, hand[0]));
                    one += seat.openCount;
                }
                if (r.game == Game::Dice && r.phase == "CeeLoBet" && !seat.folded) {
                    CHECK_EQ(seat.openCount, 2);
                    CHECK_EQ(seat.open[0], hand[0][2]);
                    CHECK_EQ(seat.open[1], hand[1][2]);
                    ++two;
                }
            }
        }
    }
    CHECK(one > 1000 && two > 1000);
}

TEST(a_table_built_by_hand) {
    FakeTable t(Game::Duo);
    bets(t);
    t.hand(0, {duo(3, 1), duo(8, 1)}).hand(1, {duo(4), duo(9, 1)}).hand(3, {duo(10), duo(1, 1)});
    const Reading r = t.read();
    CHECK(r.ok);
    CHECK_EQ(describe(r.view), "game 0 id 4711 phase 4 time 2.500000 step 0 me 0 turn 3 first 1 winner -1 check 0 fresh 0 pot 700 ante 300 base 100 mine 5 15"
                               "\n    seat money 1500 bet 300 act 3 folded 0 mind 0 order 0 open 5"
                               "\n    seat money 1761 bet 100 act 0 folded 1 mind 30 order 1 open 6"
                               "\n    empty money 0 bet 0 act 6 folded 0 mind 0 order 0 open"
                               "\n    seat money 1683 bet 300 act 2 folded 0 mind 70 order 2 open 18");
}

TEST(every_phase_of_every_game) {
    for (Game game : {Game::Duo, Game::FiveCard, Game::Dice}) {
        for (Phase phase : {Phase::Ready, Phase::Deal, Phase::Roll, Phase::Bet, Phase::Open, Phase::Caught, Phase::Result, Phase::Regame, Phase::GameEnd}) {
            const Reading r = FakeTable(game).phase(phase).read();
            CHECK(r.ok);
            CHECK_EQ(r.view.phase, phase);
        }
        CHECK_EQ(FakeTable(game).phase("CommonReady").read().view.phase, Phase::Ready);
        CHECK_EQ(FakeTable(game).phase("SixLoBet").read().view.phase, Phase::Other);
        CHECK_EQ(FakeTable(game).phase("SlotMachineReady").read().view.phase, Phase::Other);
        CHECK_EQ(FakeTable(game).phase("Bet").read().view.phase, Phase::Other);
        CHECK_EQ(FakeTable(game).phase("").read().view.phase, Phase::Other);
    }
}

TEST(other_tables_are_not_ours) {
    for (const char* name : {".?AVIScriptFunctions_MiniGameData_DiceSixLo@gameClientScript@pa@@", ".?AVScriptFunctions_MiniGameData_Pinball@gameClientScript@pa@@",
                             ".?AVIScriptFunctions_MiniGameData_CardSeotda2@gameClientScript@pa@@", ".?AVSomethingElse@pa@@", "CardSeotda", ""}) {
        FakeTable t(Game::Duo);
        bets(t);
        t.opens(3, true);
        t.renameTable(name);
        const Reading r = t.read();
        CHECK(!r.ok);
        CHECK(!r.marks.table && !r.marks.seat[3]);
        CHECK_EQ(r.view.phase, Phase::Other);
    }
}

TEST(an_empty_seat_and_one_who_left) {
    FakeTable t(Game::FiveCard);
    t.sit(2, 16261, 70).sit(3, 17766, 70);
    CHECK_EQ(t.read().view.seats[3].order, 2u);
    CHECK(!t.read().view.seats[1].here);
    t.leave(2);                                        // the game keeps his character id, but empties seat+0x18
    const TableView v = t.read().view;
    CHECK(!v.seats[2].here);
    CHECK(v.seats[3].here);
    CHECK_EQ(v.seats[3].order, 1u);
    CHECK(v.seats[0].here);
}

TEST(broken_memory_gives_false) {
    const auto fails = [](auto breakIt) {
        FakeTable t(Game::Duo);
        bets(t);
        t.hand(0, {duo(3), duo(8)}).hand(1, {duo(4), duo(9)}).hand(3, {duo(10), duo(1)});
        t.opens(3, true);
        CHECK(t.read().ok);
        breakIt(t);
        const Reading r = t.read();
        return !r.ok && !r.marks.table && !r.marks.seat[3] && r.marks.dice == -1 && r.view.phase == Phase::Other;
    };
    TableView v{};
    CheatMarks marks{.table = true, .seat = {true, true, true, true}, .dice = 1};
    CHECK(!readTable(nullptr, FakeTable(Game::Duo), v, marks));
    CHECK(!marks.table && !marks.seat[0] && marks.dice == -1);
    CHECK(fails([](FakeTable& t) { t.put<const void*>(0x38, nullptr); }));      // the array of seats
    CHECK(fails([](FakeTable& t) { t.put<uint32_t>(0x40, 5); }));               // how many seats
    CHECK(fails([](FakeTable& t) { t.put<uint32_t>(0x40, 0); }));
    CHECK(fails([](FakeTable& t) { t.put<int32_t>(0x40, -1); }));
    CHECK(fails([](FakeTable& t) { t.put<uint32_t>(0x40, 0xCDCDCDCD); }));
    CHECK(fails([](FakeTable& t) { t.me(-1); }));
    CHECK(fails([](FakeTable& t) { t.me(4); }));
    CHECK(fails([](FakeTable& t) { t.putSeat<uint32_t>(0, 0x10, 3); }));        // more sticks than the game deals
    CHECK(fails([](FakeTable& t) { t.putSeat<uint32_t>(3, 0x10, 0x7FFFFFFF); }));
    CHECK(fails([](FakeTable& t) { t.putSeat<const void*>(0, 0x08, nullptr); }));
    CHECK(fails([](FakeTable& t) { t.putSeat<const void*>(3, 0x08, nullptr); }));
    CHECK(fails([](FakeTable& t) { t.put<const void*>(0x90, nullptr); }));      // no phase
    CHECK(fails([](FakeTable& t) { t.put<const void*>(0x88, nullptr); }));      // no game to take the id from
}

TEST(a_missing_seat_is_an_empty_one) {
    FakeTable t(Game::Duo);
    bets(t);
    t.noSeat(1).put<uint32_t>(0x40, 2);                // an empty place in a list of two
    const Reading r = t.read();
    CHECK(r.ok);
    CHECK(r.view.seats[0].here);
    CHECK(!r.view.seats[1].here && !r.view.seats[2].here && !r.view.seats[3].here);
}

TEST(numbers_out_of_range) {
    FakeTable t(Game::Duo);
    bets(t);
    t.hand(0, {duo(3), duo(8)}).hand(1, {duo(4), duo(9)});
    t.turn(4).first(-7).winner(1000).putSeat<uint8_t>(1, 0x48, 200);
    const Reading r = t.read();
    CHECK(r.ok);
    CHECK_EQ(r.view.turn, -1);
    CHECK_EQ(r.view.first, -1);
    CHECK_EQ(r.view.seats[1].act, NoMove);
    CHECK_EQ(t.phase(Phase::Result).read().view.winner, -1);

    FakeTable odd(Game::Duo);                          // sticks that do not exist are not passed on
    odd.sit(2, 1500, 60).hand(0, {duo(3), duo(8)}).hand(2, {duo(11), duo(1)});
    CHECK_EQ(odd.read().view.seats[2].openCount, 0);
    CHECK_EQ(odd.read().view.mineCount, 2);
    CHECK_EQ(odd.hand(0, {duo(3), duo(11)}).read().view.mineCount, 0);
    FakeTable dice(Game::Dice);
    dice.sit(2, 2900, 30).phase(Phase::Bet).hand(0, {1, 2, 7}).hand(2, {0, 0, 0});
    CHECK_EQ(dice.read().view.mineCount, 0);
    CHECK_EQ(dice.read().view.seats[2].openCount, 0);
}

TEST(hidden_sticks_and_dice_are_not_even_read) {
    const Bytes open = stick(1, 1, 8, 0), closed = stick(0, 0, 4, 1);
    FakeTable two(Game::Duo);
    bets(two);
    two.hand(0, {duo(3), duo(8)}).hand(1, {duo(4), duo(9)}).hand(3, {duo(8, 1), duo(4)});
    const GuardedHand duoHand({open, closed}, 16 + 2);                 // up to the closed stick's number; its "open" byte is at +1
    two.putSeat<const void*>(3, 0x08, duoHand.hand());
    CHECK(two.read().ok);
    CHECK_EQ(two.read().view.seats[3].openCount, 1);
    CHECK_EQ(two.read().view.seats[3].open[0], duo(8, 1));

    FakeTable dice(Game::Dice);
    dice.sit(2, 2900, 30).phase(Phase::Bet).hand(0, {4, 5, 6}).hand(2, {3, 2, 3});
    const GuardedHand thrown({stick(0, 0, 3, 0), stick(0, 0, 2, 0)}, 32);        // the third die is out of reach
    dice.putSeat<const void*>(2, 0x08, thrown.hand());
    CHECK(dice.read().ok);
    CHECK_EQ(dice.read().view.seats[2].openCount, 2);
    CHECK_EQ(dice.read().view.seats[2].open[1], 2);

    FakeTable cards(Game::FiveCard);
    cards.sit(2, 16261, 70).phase(Phase::Bet).hand(0, {1, 2, 3, 4, 5}).hand(2, {6, 7, 8, 9, 10});
    const GuardedHand nothing({}, 0);
    cards.putSeat<const void*>(2, 0x08, nothing.hand());
    CHECK(cards.read().ok);
    CHECK_EQ(cards.read().view.seats[2].openCount, 0);
    CHECK_EQ(cards.read().view.mineCount, 5);
    CHECK_EQ(cards.read().view.mine[4], 5);
}

TEST(other_hidden_cards_same_view) {
    for (Phase phase : {Phase::Ready, Phase::Deal, Phase::Bet, Phase::Open, Phase::Caught, Phase::Regame, Phase::GameEnd}) {
        const auto view = [phase](Game game, std::initializer_list<uint8_t> hidden, uint32_t stash, int winner) {
            FakeTable t(game);
            t.sit(2, 1500, 60).phase(phase).turn(2).hand(2, hidden).putSeat<uint32_t>(2, 0x60, stash).putSeat<uint32_t>(2, 0x58, stash).winner(winner);
            return describe(t.read().view);
        };
        CHECK_EQ(view(Game::Duo, {duo(8, 1), duo(4)}, 0, 0), view(Game::Duo, {duo(8, 1), duo(10, 1)}, 0x00080001, 2));
        CHECK_EQ(view(Game::FiveCard, {1, 2, 3, 4, 5}, 0, 0), view(Game::FiveCard, {30, 31, 32, 33, 34}, 0x00080001, 2));
        CHECK_EQ(view(Game::Dice, {3, 2, 2}, 0, 0), view(Game::Dice, {3, 2, 3}, 0, 2));
    }
}

// The game knows the winner as soon as the opening begins, and does not forget him after a cheat is caught.
TEST(the_winner_only_with_the_result) {
    for (Game game : {Game::Duo, Game::FiveCard, Game::Dice}) {
        FakeTable t(game);
        t.sit(2, 1500, 60).winner(2);
        for (Phase phase : {Phase::Ready, Phase::Deal, Phase::Roll, Phase::Bet, Phase::Open, Phase::Caught, Phase::Regame, Phase::GameEnd})
            CHECK_EQ(t.phase(phase).read().view.winner, -1);
        CHECK_EQ(t.phase(Phase::Result).read().view.winner, 2);
    }
}

TEST(fresh_until_the_first_move) {
    if (!rounds()) SKIP("RG_ROUNDS is not set");
    int before = 0, after = 0;
    for (const char* log : kLogs) {
        const std::vector<Record> lines = recorded(log);
        const Record* first = nullptr;                                 // the first line of this betting
        for (const Record& r : lines) {
            if (!r.phase.ends_with("Bet")) { first = nullptr; continue; }
            if (!first) first = &r;
            // The game's own first frame still has the number of the deal; a move that ends the bets is not counted any more.
            if (r.xF8[0xFC - 0xF8] || r.next != r.phase) continue;
            bool moved = false;
            for (const RecordedSeat& s : r.seats) moved |= s.act != first->at(s.seat)->act || s.bet != first->at(s.seat)->bet;
            const TableView v = FakeTable(r).read().view;
            if (!CHECK_EQ(v.fresh, !moved) || !CHECK_EQ(betsOf(v).fresh, !moved)) {
                std::printf("  in %s, line %d\n", log, r.line);
                return;
            }
            ++(moved ? after : before);
        }
    }
    CHECK(before > 1000 && after > 1000);
}

TEST(rolling_dice_are_not_seen_before_they_stop) {
    FakeTable t(Game::Dice);
    t.sit(1, 2900, 30).sit(2, 2900, 30).phase(Phase::Roll).hand(0, {0, 0, 0}).hand(1, {4, 5, 5}).hand(2, {3, 2, 3}).turn(2);
    for (int step = 0; step <= 6; ++step) {
        const TableView v = t.step(step).read().view;
        CHECK_EQ(v.seats[2].openCount, step >= 3 ? 2 : 0);      // 1 throws, 2 they roll, 3 they lie on the table
        CHECK_EQ(v.seats[1].openCount, 2);                      // threw before
        CHECK_EQ(v.mineCount, 0);
    }
    t.hand(0, {1, 1, 6}).turn(0);
    CHECK_EQ(t.step(2).read().view.mineCount, 0);
    CHECK_EQ(t.step(4).read().view.mineCount, 3);
}

TEST(actions_the_game_lists) {
    FakeTable t(Game::Duo);
    CHECK(listed(t.table()).empty());
    t.actions({{0x1234, 5}, {0xABCDEF01, 0xB}});
    const std::vector<ListedAction> list = listed(t.table());
    if (!CHECK_EQ(list.size(), 2)) return;
    CHECK_EQ(list[0].action, 0x1234u);
    CHECK_EQ(list[0].code, 5);
    CHECK_EQ(list[1].action, 0xABCDEF01u);
    CHECK_EQ(list[1].code, 0xB);
    CHECK(listed(nullptr).empty());
    CHECK(listed(FakeTable(Game::Duo).put<const void*>(0x18, nullptr).put<uint32_t>(0x20, 2).table()).empty());
    CHECK(listed(t.put<uint32_t>(0x20, 0xCDCDCDCD).table()).empty());
}

TEST(five_card_stick_from_the_screen) {
    FakeTable t(Game::FiveCard);
    t.sit(2, 16261, 70).sit(3, 17766, 70).phase(Phase::Bet).hand(0, {1, 2, 3, 4, 5}).hand(2, {6, 7, 8, 9, 10}).hand(3, {20, 21, 22, 23, 24});
    const auto filled = [&t](const ShownSticks& shown) {
        TableView v = t.read().view;
        shown.fill(v);
        return v;
    };
    ShownSticks shown;
    CHECK_EQ(describe(filled(shown)), describe(t.read().view));
    for (uint32_t i = 0; i < 5; ++i) shown.show(0, i, stick(1, 0, 1 + static_cast<int>(i), 0).data());     // Kliff's own five
    shown.show(2, 0, stick(0, 0, 7, 3).data());
    CHECK_EQ(filled(shown).seats[2].openCount, 0);
    CHECK_EQ(filled(shown).seats[3].openCount, 1);                 // order 2 sits in seat 3
    CHECK_EQ(filled(shown).seats[3].open[0], five(7, 3));
    shown.show(1, 0, stick(1, 1, 10, 2).data());
    for (uint32_t i = 0; i < 5; ++i) shown.show(1, i, stick(1, 1, 1 + static_cast<int>(i), 0).data());     // the opening shows all five
    CHECK_EQ(filled(shown).seats[2].open[0], five(10, 2));
    CHECK_EQ(filled(shown).seats[2].openCount, 1);
    CHECK_EQ(filled(shown).seats[0].openCount, 0);
    shown.clear();
    CHECK_EQ(filled(shown).seats[2].openCount, 0);
    CHECK_EQ(filled(shown).seats[3].openCount, 0);
}

// An animation of the game can show whole hands at any time, one stick after another, and those of players who folded too.
TEST(a_whole_hand_is_not_the_stick_on_the_table) {
    FakeTable t(Game::FiveCard);
    t.sit(1, 16261, 70).sit(2, 17766, 70).phase(Phase::Bet);
    ShownSticks shown;
    const auto open = [&](int seat) {
        TableView v = t.read().view;
        shown.fill(v);
        return v.seats[seat].openCount ? v.seats[seat].open[0] : -1;
    };
    const auto whole = [&shown](uint32_t order) {
        for (uint32_t i = 0; i < 5; ++i) shown.show(order, i, stick(1, 0, 1 + static_cast<int>(i), 0).data());
    };
    whole(1), whole(2);
    CHECK_EQ(open(1), -1);
    CHECK_EQ(open(2), -1);
    shown.show(1, 0, stick(1, 0, 10, 2).data());                   // now the game puts one stick of each on the table
    shown.show(2, 0, stick(0, 0, 7, 3).data());
    CHECK_EQ(open(1), five(10, 2));
    CHECK_EQ(open(2), five(7, 3));
    whole(2), whole(1), whole(0), whole(2);                        // what was known stays
    CHECK_EQ(open(1), five(10, 2));
    CHECK_EQ(open(2), five(7, 3));
    shown.clear();
    shown.show(2, 0, stick(0, 0, 7, 3).data());
    whole(0);                                                      // Kliff's own hand right after it
    CHECK_EQ(open(2), five(7, 3));
}

TEST(five_card_stick_that_makes_no_sense) {
    ShownSticks shown;
    shown.show(1, 0, nullptr);
    shown.show(1, 1, stick(0, 0, 7, 3).data());
    shown.show(1, 0, stick(0, 0, 0, 3).data());
    shown.show(1, 0, stick(0, 0, 11, 3).data());
    shown.show(1, 0, stick(0, 0, 7, 4).data());
    shown.show(4, 0, stick(0, 0, 7, 3).data());
    shown.show(~0u, 0, stick(0, 0, 7, 3).data());
    FakeTable t(Game::FiveCard);
    t.sit(1, 16261, 70);
    TableView v = t.read().view;
    shown.fill(v);
    CHECK_EQ(describe(v), describe(t.read().view));

    shown.show(1, 0, stick(0, 0, 7, 3).data());                    // the good one still counts
    shown.fill(v);
    CHECK_EQ(v.seats[1].open[0], five(7, 3));
    t.leave(1);
    v = t.read().view;
    shown.fill(v);
    CHECK_EQ(v.seats[1].openCount, 0);
    FakeTable other(Game::Duo);
    v = other.sit(1, 1500, 60).read().view;
    shown.fill(v);
    CHECK_EQ(v.seats[1].openCount, 0);
}

TEST(the_same_round_after_a_while) {
    const auto look = [](auto change) {
        FakeTable t(Game::Duo);
        t.sit(1, 1400, 30).sit(2, 1400, 60).money(0, 1400).phase(Phase::Deal).pot(300).gameId(9);
        for (int i : {0, 1, 2}) t.bet(i, 100, NoMove);
        change(t);
        return t.read().view;
    };
    const TableView before = look([](FakeTable&) {});
    const auto same = [&](auto change) { return sameRound(before, look(change)); };
    CHECK(same([](FakeTable&) {}));
    CHECK(same([](FakeTable& t) { t.phase(Phase::Bet).bet(2, 300, Raise).money(2, 1200).pot(500).turn(0); }));
    CHECK(same([](FakeTable& t) { t.phase(Phase::Bet).bet(2, 100, Fold); }));
    CHECK(sameRound(look([](FakeTable& t) { t.phase(Phase::Ready).pot(0); for (int i : {0, 1, 2}) t.bet(i, 0, NoMove).money(i, 1500); }), before));   // Start

    CHECK(!same([](FakeTable& t) { t.phase(Phase::Ready).pot(0); for (int i : {0, 1, 2}) t.bet(i, 0, NoMove).money(i, 1500); }));
    CHECK(!same([](FakeTable& t) { t.money(2, 1500); }));
    CHECK(!same([](FakeTable& t) { t.bet(2, 50, NoMove).money(2, 1450); }));
    CHECK(!same([](FakeTable& t) { t.sit(2, 1400, 30).bet(2, 100, NoMove); }));   // somebody else with as much money
    CHECK(!same([](FakeTable& t) { t.sit(3, 0, 0).bet(3, 0, NoMove); }));
    CHECK(!same([](FakeTable& t) { t.stakes(100, 50); }));
    CHECK(!same([](FakeTable& t) { t.gameId(10); }));
    CHECK(!same([](FakeTable& t) { t.me(1); }));
}

TEST(the_same_round_in_the_recorded_games) {
    if (!rounds()) SKIP("RG_ROUNDS is not set");
    int inside = 0, caught = 0, broken = 0, over = 0;
    for (const char* name : kLogs) {
        TableView last{};
        bool any = false;
        for (const Record& line : recorded(name)) {
            const TableView now = FakeTable(line).read().view;
            const bool bets = std::ranges::any_of(now.seats, [](const Seat& seat) { return seat.bet > 0; });
            if (any && bets) (sameRound(last, now) ? inside : now.phase == Phase::Caught ? caught : broken) += 1;
            if (now.pot == 0) over += CHECK(!any || !sameRound(last, now));
            last = now;
            any = true;
        }
    }
    CHECK(inside > 300);
    CHECK_EQ(caught, 4);   // the cheater loses all he has
    CHECK_EQ(broken, 0);
    CHECK(over > 100);
}

TEST(bets_from_the_view) {
    FakeTable t(Game::Duo);
    bets(t);
    t.bet(3, 1983, AllIn).money(3, 0);
    const Bets b = betsOf(t.read().view);
    CHECK_EQ(b.pot, 700);
    CHECK_EQ(b.ante, 300);
    CHECK_EQ(b.base, 100);
    CHECK_EQ(b.turn, 3);
    CHECK(!b.canCheck);
    CHECK(!b.fresh);
    CHECK(betsOf(t.moves(0).read().view).fresh);
    CHECK(!b.done);
    CHECK_EQ(b.out, 0b0110);                                       // seat 1 folded, nobody sits in seat 2
    CHECK(b.bet == (std::array<int64_t, kSeats>{300, 100, 0, 1983}));
    CHECK(b.money == (std::array<int64_t, kSeats>{1500, 1761, 0, 0}));
    CHECK(b.act == (std::array<Move, kSeats>{Raise, Fold, NoMove, AllIn}));
}
