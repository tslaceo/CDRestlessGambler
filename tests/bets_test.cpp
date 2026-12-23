// Bets, the opponents' decisions and the profit against rows computed by the reference model, plus what the table records for a move.
#include "rules/bets.h"

#include <string>

#include "check.h"
#include "rows.h"
#include "rules/hands.h"

using namespace rg;

namespace rg {
static std::string describe(const Shown& s) { return "move " + std::to_string(s.move) + " put " + std::to_string(s.put); }
}  // namespace rg

// Seats after the first n are empty.
static Bets readBets(Row& row, int n) {
    Bets b;
    b.pot = row.next<int64_t>();
    for (int i = 0; i < n; ++i) b.bet[i] = row.next<int64_t>();
    for (int i = 0; i < n; ++i) b.money[i] = row.next<int64_t>();
    for (int i = 0; i < n; ++i) b.act[i] = row.next<Move>();
    b.out = static_cast<SeatMask>(row.next() | (0b1111 << n & 0b1111));
    b.ante = row.next<int64_t>();
    b.base = row.next<int64_t>();
    b.canCheck = row.next<bool>();
    b.done = row.next<bool>();
    b.turn = row.next<int8_t>();
    b.fresh = row.next<bool>();
    return b;
}

static Hands readHands(Row& row, int n) {
    Hands hands{};
    for (int i = 0; i < n; ++i) {
        Hand& h = hands[i];
        h.rank = row.next<uint8_t>();
        h.blind = row.next<uint8_t>();
        h.warden = row.next<uint8_t>();
        h.judge = row.next<bool>();
        h.exec = row.next<bool>();
    }
    return hands;
}

TEST(bets_match_the_model) {
    const auto rows = rowsOf("bets");
    CHECK_EQ(rows.size(), 5000u);
    for (const auto& numbers : rows) {
        Row row{numbers};
        const int n = row.next();
        const Bets before = readBets(row, n);
        const int seat = before.turn;
        const Move move = row.next<Move>();
        CHECK_EQ(need(before, seat), row.next<int64_t>());
        const Bets want = readBets(row, n), got = apply(before, seat, move);
        CHECK(row.finished());
        CHECK_EQ(got.pot, want.pot);
        for (int i = 0; i < kSeats; ++i) {
            CHECK_EQ(got.bet[i], want.bet[i]);
            CHECK_EQ(got.money[i], want.money[i]);
            CHECK_EQ(got.act[i], want.act[i]);
        }
        CHECK_EQ(got.out, want.out);
        CHECK_EQ(got.ante, want.ante);
        CHECK_EQ(got.base, want.base);
        CHECK_EQ(got.canCheck, want.canCheck);
        CHECK_EQ(got.done, want.done);
        CHECK_EQ(got.fresh, want.fresh);
        CHECK_EQ(got.turn, want.turn);
        CHECK(!over(before));
        Bets judged = want;   // the game looks before it counts the move
        judged.fresh = before.fresh;
        CHECK_EQ(over(judged), want.done);
        CHECK_EQ(shown(before, seat, move).put, before.money[seat] - want.money[seat]);
    }
}

TEST(decisions_match_the_model) {
    const auto rows = rowsOf("decisions");
    CHECK_EQ(rows.size(), 5000u);
    for (const auto& numbers : rows) {
        Row row{numbers};
        const Game game = row.next<Game>();
        const int n = row.next();
        const Bets b = readBets(row, n);
        const int mind = row.next();
        const Hands hands = readHands(row, n);
        const Chances chances = decide(game, b, b.turn, hands, mind);
        for (double chance : chances) CHECK_NEAR(chance, row.next<double>(), 1e-9);
        CHECK(row.finished());

        double sum = 0;   // over everything the table can show
        for (int i = 0; i < kMoves; ++i) {
            const Shown seen = shown(b, b.turn, static_cast<Move>(i));
            bool again = false;
            for (int j = 0; j < i; ++j) again |= shown(b, b.turn, static_cast<Move>(j)) == seen;
            if (!again) sum += likelihood(game, b, b.turn, hands, mind, seen);
        }
        CHECK_NEAR(sum, 1.0, 1e-9);
    }
}

TEST(payoffs_match_the_model) {
    const auto rows = rowsOf("payoffs");
    CHECK_EQ(rows.size(), 3000u);
    for (const auto& numbers : rows) {
        Row row{numbers};
        const Game game = row.next<Game>();
        const int n = row.next();
        const Bets b = readBets(row, n);
        const Hands hands = readHands(row, n);
        CHECK(b.done);
        for (int i = 0; i < n; ++i) CHECK_NEAR(payoff(game, b, hands, i), row.next<double>(), 1e-9);
        for (int i = n; i < kSeats; ++i) CHECK(payoff(game, b, hands, i) == 0);
        CHECK(row.finished());
    }
}

// The start of a round: everybody has put in the ante.
static Bets fresh(int players, int64_t money, int64_t ante) {
    Bets b;
    b.ante = b.base = ante;
    b.pot = ante * players;
    for (int i = 0; i < kSeats; ++i) {
        if (i < players) b.bet[i] = ante, b.money[i] = money;
        else b.out |= 1 << i;
    }
    return b;
}

// Seat 0 has raised, seat 1 must add `need` to stay.
static Bets afterRaise(int64_t pot, int64_t need, int64_t money) {
    Bets b = fresh(2, 5000, 100);
    b.pot = pot;
    b.bet = {100 + need, 100};
    b.money[1] = money;
    b.act[0] = Raise;
    b.canCheck = false;
    b.turn = 1;
    return b;
}

TEST(first_call_is_shown_as_a_raise) {
    CHECK_EQ(shown(fresh(2, 1500, 100), 0, Call), (Shown{Raise, 200}));
    CHECK_EQ(shown(fresh(4, 1500, 100), 2, Call), (Shown{Raise, 200}));
    CHECK_EQ(shown(fresh(2, 1500, 100), 0, Raise), (Shown{Raise, 200}));
    CHECK_EQ(shown(afterRaise(400, 200, 1200), 1, Call), (Shown{Call, 200}));
}

TEST(half_that_equals_the_need_is_shown_as_a_call) {
    CHECK_EQ(shown(afterRaise(400, 200, 1200), 1, Half), (Shown{Call, 200}));
    CHECK_EQ(shown(afterRaise(500, 300, 1200), 1, Half), (Shown{Call, 300}));   // half of the pot is less than needed
    CHECK_EQ(shown(afterRaise(600, 200, 1200), 1, Half), (Shown{Half, 300}));
}

// The table renames such a bet only when it differs from the round's original ante.
TEST(half_of_two_antes_stays_a_half) {
    Bets b = fresh(2, 1500, 100);
    CHECK_EQ(shown(b, 0, Half), (Shown{Half, 100}));
    b.pot = 600;   // a replay: the ante has grown, the original one has not
    b.ante = 300;
    b.bet = {300, 300};
    CHECK_EQ(shown(b, 0, Half), (Shown{Call, 300}));
    CHECK_EQ(shown(b, 0, Call), (Shown{Raise, 600}));
}

TEST(short_money_is_shown_as_all_in) {
    const Bets b = afterRaise(400, 200, 150);
    for (Move move : {Call, Raise, Half, AllIn}) CHECK_EQ(shown(b, 1, move), (Shown{AllIn, 150}));
    CHECK_EQ(shown(afterRaise(400, 200, 200), 1, Call), (Shown{AllIn, 200}));
    CHECK_EQ(shown(b, 1, Fold), (Shown{Fold, 0}));
    CHECK_EQ(shown(fresh(2, 150, 100), 0, Check), (Shown{Check, 0}));
}

TEST(likelihood_adds_up_the_decisions_that_look_the_same) {
    const Bets b = fresh(2, 1500, 100);
    const Hands hands{duoHand(18, 19), duoHand(6, 16)};   // a pair of tens against a Warden, who mostly decides to call
    const Chances chances = decide(Game::Duo, b, 1, hands, 60);
    CHECK(chances[Call] > 0.1);
    CHECK(chances[Raise] > 0.1);
    CHECK_NEAR(likelihood(Game::Duo, b, 1, hands, 60, {Raise, 200}), chances[Call] + chances[Raise], 1e-12);
    CHECK_NEAR(likelihood(Game::Duo, b, 1, hands, 60, {Fold, 0}), chances[Fold], 1e-12);
    CHECK(likelihood(Game::Duo, b, 1, hands, 60, {Call, 100}) == 0);
    CHECK(likelihood(Game::Duo, b, 1, hands, 60, {Raise, 300}) == 0);
}

// Seats 0 and 1 replay for the pot of two bets of three antes.
static Bets replay(int64_t ante, int64_t money0, int64_t money1) {
    Bets b = fresh(2, 0, ante);
    b.pot = 6 * ante;
    b.ante = 3 * ante;
    b.bet = {3 * ante, 3 * ante};
    b.money = {money0, money1};
    return b;
}

static constexpr int64_t kAntes[] = {100, 400, 200};   // Duo, Five-Card, dice

// The table ends the betting when only one player can still bet, if nobody had moved before and no bet is just the first ante.
TEST(all_in_as_the_first_move_of_a_replay_ends_the_betting) {
    for (const int64_t ante : kAntes) {
        const Bets b = replay(ante, 12 * ante, 12 * ante);
        CHECK(!over(b));
        CHECK(apply(b, 0, AllIn).done);
        CHECK(apply(replay(ante, 5 * ante, 12 * ante), 0, Raise).done);   // a raise that takes all the money

        const Bets raised = apply(b, 0, Raise);
        CHECK(!raised.done);
        CHECK_EQ(raised.turn, 1);
        CHECK(!raised.fresh);

        const Bets checked = apply(b, 0, Check), answered = apply(checked, 1, AllIn);   // not the first move: seat 0 is asked
        CHECK(!checked.fresh);
        CHECK(!answered.done);
        CHECK_EQ(answered.turn, 0);

        const Bets first = apply(fresh(2, 12 * ante, ante), 0, AllIn);   // not a replay: seat 1 is asked
        CHECK(!first.done);
        CHECK_EQ(first.turn, 1);
    }
}

TEST(replay_with_one_player_able_to_bet_has_no_betting) {
    for (const int64_t ante : kAntes) {
        CHECK(over(replay(ante, 0, 12 * ante)));
        CHECK(over(replay(ante, 12 * ante, 0)));

        Bets b = replay(ante, 0, 12 * ante);
        b.fresh = false;
        CHECK(!over(b));

        b = replay(ante, 0, 12 * ante);   // a third player, all in with the first ante, keeps the betting open
        b.pot += ante;
        b.bet[2] = ante;
        b.out = 0b1000;
        CHECK(!over(b));
        b.out = 0b1100;   // unless he is out
        CHECK(over(b));
    }
}

static constexpr Game kGames[] = {Game::Duo, Game::FiveCard, Game::Dice};

static Hands tied(Game game, int players) {
    const Hand best = game == Game::Duo ? duoHand(4, 9) : game == Game::FiveCard ? fiveHand({0, 4, 24, 12, 16}) : diceHand(5, 5, 5);
    const Hand worse = game == Game::Duo ? duoHand(0, 5) : game == Game::FiveCard ? fiveHand({0, 4, 24, 0, 4}) : diceHand(1, 2, 3);
    Hands hands;
    for (int i = 0; i < kSeats; ++i) hands[i] = i < players ? best : worse;
    return hands;
}

TEST(profit_when_one_player_takes_the_pot) {
    Bets b = fresh(4, 0, 500);
    b.pot = 3300;
    b.bet = {1000, 500, 1500, 300};
    b.out = 0b1000;
    CHECK_EQ(profit(b, 0, 0), 500 + 1000 + 300);   // of the bigger bet only as much as his own, of the folded one all
    CHECK_EQ(profit(b, 1, 0), -500);               // the winner cannot take more than he has put in
    CHECK_EQ(profit(b, 2, 0), -1000);
    CHECK_EQ(profit(b, 0, 2), -1000);
    CHECK_EQ(profit(b, 0, 3), -300);
    for (int winner = 0; winner < 3; ++winner) CHECK_EQ(profit(b, winner, 0) + profit(b, winner, 1) + profit(b, winner, 2) + profit(b, winner, 3), 0);
}

// A tie is replayed for the same pot, and whoever wins gives back what he could not match.
TEST(tie_with_different_bets) {
    for (const Game game : kGames) {
        Bets b = fresh(2, 0, 500);
        b.pot = 2000;
        b.bet = {1500, 500};
        CHECK_EQ(winners(game, tied(game, 2), 0b0011), 0b0011);
        CHECK_NEAR(payoff(game, b, tied(game, 2), 0), 0, 1e-9);
        CHECK_NEAR(payoff(game, b, tied(game, 2), 1), 0, 1e-9);
    }
}

TEST(loser_and_folded_bets_with_two_tied_winners) {
    for (const Game game : kGames) {
        const Hands hands = tied(game, 2);
        Bets b = fresh(3, 0, 500);
        b.pot = 2500;
        b.bet = {500, 1000, 1000};
        CHECK_EQ(winners(game, hands, 0b0111), 0b0011);
        CHECK_NEAR(payoff(game, b, hands, 0), (1000 - 500) / 2.0, 1e-9);
        CHECK_NEAR(payoff(game, b, hands, 1), (-500 + 1500) / 2.0, 1e-9);
        CHECK_NEAR(payoff(game, b, hands, 2), (-500 - 1000) / 2.0, 1e-9);

        b.out |= 1 << 2;   // who folds gets nothing back
        CHECK_NEAR(payoff(game, b, hands, 0), (1500 - 500) / 2.0, 1e-9);
        CHECK_NEAR(payoff(game, b, hands, 1), (-500 + 1500) / 2.0, 1e-9);
        CHECK_NEAR(payoff(game, b, hands, 2), -1000, 1e-9);
    }
}

TEST(tie_with_equal_bets_is_an_equal_split) {
    for (const Game game : kGames) {
        Bets b = fresh(4, 0, 700);
        const Hands hands = tied(game, 3);
        for (int i = 0; i < 3; ++i) CHECK_NEAR(payoff(game, b, hands, i), 2800 / 3.0 - 700, 1e-9);
        CHECK_NEAR(payoff(game, b, hands, 3), -700, 1e-9);
    }
}
