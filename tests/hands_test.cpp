// The rules of the three games against rows computed by the reference model, plus the hands with a name of their own.
#include "rules/hands.h"

#include "check.h"
#include "rows.h"

using namespace rg;

static constexpr uint8_t yellow(int number) { return static_cast<uint8_t>((number - 1) * 2); }
static constexpr uint8_t red(int number) { return static_cast<uint8_t>((number - 1) * 2 + 1); }

TEST(duo_hands_match_the_model) {
    const auto rows = rowsOf("duo_hands");
    CHECK_EQ(rows.size(), 380u);
    for (const auto& numbers : rows) {
        Row row{numbers};
        const int a = row.next(), b = row.next();
        const Hand hand = duoHand(static_cast<uint8_t>(a), static_cast<uint8_t>(b));
        CHECK_EQ(hand.rank, row.next());
        CHECK_EQ(hand.warden, row.next());
        CHECK_EQ(int{hand.judge}, row.next());
        CHECK_EQ(int{hand.exec}, row.next());
        CHECK_EQ(hand.blind, hand.rank);
        CHECK(row.finished());
    }
}

TEST(duo_winners_and_counts_match_the_model) {
    const auto rows = rowsOf("duo_winners");
    CHECK_EQ(rows.size(), 5000u);
    for (const auto& numbers : rows) {
        Row row{numbers};
        const int n = row.next(), empty = kSeats - n;
        Hands first{}, last;   // the same hands on the first seats and on the last ones, next to a Prime Pair that is out
        last.fill(duoHand(red(3), red(8)));
        for (int i = 0; i < n; ++i) {
            const uint8_t a = row.next<uint8_t>(), b = row.next<uint8_t>();
            first[i] = last[i + empty] = duoHand(a, b);
        }
        const SeatMask alive = static_cast<SeatMask>((1 << n) - 1);
        const int won = row.next();
        CHECK_EQ(winners(Game::Duo, first, alive), won);
        CHECK_EQ(winners(Game::Duo, last, static_cast<SeatMask>(alive << empty)), won << empty);
        for (int i = 0; i < n; ++i)
            for (int j = 0; j < n; ++j) CHECK_EQ(int{counts(Game::Duo, first[i], first[j])}, row.next());
        CHECK(row.finished());
    }
}

TEST(five_hands_match_the_model) {
    const auto rows = rowsOf("five_hands");
    CHECK_EQ(rows.size(), 5000u);
    for (const auto& numbers : rows) {
        Row row{numbers};
        std::array<uint8_t, 5> dealt;
        for (uint8_t& stick : dealt) stick = row.next<uint8_t>();
        const Hand hand = fiveHand(dealt);
        CHECK_EQ(hand.rank, row.next());
        CHECK_EQ(hand.blind, row.next());
        CHECK(!hand.warden && !hand.judge && !hand.exec);
        CHECK(row.finished());
    }
}

TEST(dice_hands_match_the_model) {
    const auto rows = rowsOf("dice_hands");
    CHECK_EQ(rows.size(), 216u);
    for (const auto& numbers : rows) {
        Row row{numbers};
        const uint8_t a = row.next<uint8_t>(), b = row.next<uint8_t>(), c = row.next<uint8_t>();
        const Hand hand = diceHand(a, b, c);
        CHECK_EQ(hand.rank, row.next());
        CHECK_EQ(hand.blind, hand.rank);
        CHECK(!hand.warden && !hand.judge && !hand.exec);
        CHECK_EQ(bestThirdDie(a, b), row.next());
        CHECK(row.finished());
    }
}

TEST(named_duo_hands) {
    CHECK_EQ(duoHand(red(3), red(8)).rank, 27);
    CHECK_EQ(duoHand(red(1), red(3)).rank, 26);
    CHECK_EQ(duoHand(red(1), red(8)).rank, 26);
    CHECK_EQ(duoHand(yellow(10), red(10)).rank, 25);
    CHECK_EQ(duoHand(yellow(4), red(4)).rank, 19);
    CHECK_EQ(duoHand(yellow(1), red(2)).rank, 15);
    CHECK_EQ(duoHand(yellow(9), red(10)).rank, 9);
    CHECK_EQ(duoHand(red(4), red(9)).warden, 2);
    CHECK_EQ(duoHand(yellow(4), red(9)).warden, 1);
    CHECK(duoHand(yellow(3), red(7)).judge);
    CHECK(duoHand(red(4), red(7)).exec);
    CHECK(!duoHand(yellow(4), red(7)).exec);
}

TEST(named_dice_hands) {
    CHECK_EQ(diceHand(4, 5, 6).rank, 15);
    CHECK_EQ(diceHand(1, 2, 3).rank, 1);
    CHECK_EQ(diceHand(3, 3, 4).rank, 5);
    CHECK_EQ(diceHand(6, 6, 6).rank, 13);
    CHECK_EQ(diceHand(1, 3, 5).rank, 0);
    CHECK_EQ(bestThirdDie(5, 2), 2);
    CHECK_EQ(bestThirdDie(4, 5), 6);
}

TEST(five_card_wins_by_rank_and_believes_by_blind) {
    const Hand strong{.rank = 20, .blind = 0}, weak{.rank = 3, .blind = 3};
    const Hands hands{strong, weak, strong, Hand{.rank = 24}};
    CHECK_EQ(winners(Game::FiveCard, hands, 0b0011), 0b0001);
    CHECK_EQ(winners(Game::FiveCard, hands, 0b0111), 0b0101);
    CHECK(!counts(Game::FiveCard, strong, weak));
    CHECK(counts(Game::FiveCard, weak, strong));
    CHECK(counts(Game::FiveCard, strong, strong));
}

TEST(dice_win_by_rank) {
    const Hands hands{diceHand(1, 2, 3), diceHand(4, 5, 6), diceHand(6, 6, 6), diceHand(5, 6, 4)};
    CHECK_EQ(winners(Game::Dice, hands, 0b1111), 0b1010);
    CHECK_EQ(winners(Game::Dice, hands, 0b0101), 0b0100);
    CHECK_EQ(winners(Game::Dice, hands, 0b0001), 0b0001);
    CHECK(counts(Game::Dice, hands[1], hands[3]));
    CHECK(!counts(Game::Dice, hands[0], hands[2]));
}
