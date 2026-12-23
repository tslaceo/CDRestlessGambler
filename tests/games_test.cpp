// Whole games at the model of the table (tools/table_model.h), a few of each kind. tools/match.cpp plays them by the thousand.
#include "../tools/table_model.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <utility>
#include <vector>

#include "check.h"

using namespace rg;

namespace {

constexpr Game kGames[] = {Game::Duo, Game::FiveCard, Game::Dice};
constexpr int kMinds[] = {30, 60, 70};
std::span<const int> minds(int opponents) { return std::span(kMinds).first(opponents); }

std::string describe(const TableView& v) {
    std::string s;
    const auto add = [&](auto... numbers) { ((s += std::to_string(numbers) + ' '), ...); };
    add(int(v.game), v.gameId, int(v.phase), v.phaseTime, v.step, v.me, v.turn, v.first, v.winner, v.canCheck, v.fresh, v.pot, v.ante, v.base);
    s += "mine ";
    for (uint8_t piece : v.mine) add(piece);
    add(v.mineCount);
    for (const Seat& seat : v.seats) {
        s += "/ ";
        add(seat.here, seat.folded, seat.money, seat.bet, int(seat.act), seat.mind, seat.order, seat.openCount, seat.open[0], seat.open[1]);
    }
    return s;
}

// Checks the money in every picture of the table, then hands the picture on to the player.
template <class Player>
struct Watched : Player {
    const TableModel* table = nullptr;
    int64_t all = 0;
    int pictures = 0;

    void see(const TableView& v) {
        int64_t money = table->lost(), bets = 0;
        for (const Seat& seat : v.seats) money += seat.money, bets += seat.bet;
        if (!pictures++) all = money + bets;
        CHECK_EQ(money + bets, all);
        if (v.phase == Phase::Bet) CHECK_EQ(v.pot, bets);
        CHECK(v.seats[0].here);
        Player::see(v);
    }
};

// Plays anything that is possible.
struct Wild {
    Rng rng{1};
    void see(const TableView&) {}
    bool accuse(const TableView& v, const CheatMarks& marks) { return accusable(v, marks) == v.turn && rng.below(2); }
    Move move(const TableView& v) {
        Move move;
        do move = static_cast<Move>(rng.below(kMoves));
        while (move == Check && !v.canCheck);
        return move;
    }
};

template <class Player>
void play(TableModel& table, Watched<Player>& kliff) {
    kliff.table = &table;
    const bool won = playGame(table, kliff);
    CHECK(!table.goesOn());                                                 // the game has ended by itself
    CHECK_EQ(won, table.money(0) + table.lost() == kliff.all);
}

// A table where the sticks and dice that Kliff cannot see can be dealt again.
struct Twin : TableModel {
    using TableModel::TableModel;

    bool plays(int seat) const { return !(bets_.out >> seat & 1); }
    void put(const Bets& bets, int first) { bets_ = bets, first_ = static_cast<int8_t>(first); }
    void dealHiddenAgain(Rng& rng) {
        if (game_ == Game::Dice) {
            for (int seat = 1; seat < kSeats; ++seat) {
                auto& dice = pieces_[seat];
                if (!plays(seat)) continue;
                do dice[2] = static_cast<uint8_t>(1 + rng.below(6));
                while (!diceHand(dice[0], dice[1], dice[2]).rank);
            }
            cheaters_ = static_cast<SeatMask>(rng.below(8) << 1);
        } else {
            std::vector<uint8_t*> hidden;
            std::vector<uint8_t> rest(game_ == Game::Duo ? 20 : 40);
            for (size_t i = 0; i < rest.size(); ++i) rest[i] = static_cast<uint8_t>(i);
            for (int seat = 0; seat < kSeats; ++seat)
                for (int i = 0; i < handSize() && plays(seat); ++i) {
                    if (seat && i != openAt_[seat]) hidden.push_back(&pieces_[seat][i]);
                    else std::erase(rest, pieces_[seat][i]);
                }
            for (uint8_t* stick : hidden) {
                const auto other = rest.begin() + rng.below(static_cast<uint32_t>(rest.size()));
                *stick = *other;
                rest.erase(other);
            }
        }
        lookAtHands();
    }
    std::vector<int> hands() const {
        std::vector<int> all;
        for (int seat = 1; seat < kSeats; ++seat)
            for (int i = 0; i < handSize() && plays(seat); ++i) all.push_back(pieces_[seat][i]);
        return all;
    }
    // How many sticks of this hand are lower than the open one, and which one in the order of the deal it was.
    std::pair<int, int> openStick(int seat) const {
        int lower = 0;
        for (int i = 0; i < handSize(); ++i) lower += pieces_[seat][i] < pieces_[seat][openAt_[seat]];
        return {lower, openAt_[seat]};
    }
};

}  // namespace

// Two rounds of Banker's Dice as the game itself has settled them.
TEST(pot_is_paid_like_in_the_game) {
    Bets b{.pot = 6750, .bet = {1900, 2325, 2325, 200}, .money = {0, 0, 2057, 2517}, .out = 0b1000, .ante = 200, .base = 200};
    payOut(b, 0);
    CHECK(b.money == (std::array<int64_t, kSeats>{5900, 425, 2482, 2517}));
    CHECK_EQ(b.pot, 0);
    b = {.pot = 3225, .bet = {1000, 425, 1000, 800}, .money = {4900, 0, 1482, 1717}, .out = 0b1000, .ante = 200, .base = 200};
    payOut(b, 1);
    CHECK(b.money == (std::array<int64_t, kSeats>{5475, 2075, 2057, 1717}));
    CHECK(b.bet == (std::array<int64_t, kSeats>{}));
}

TEST(money_of_a_cheater_is_split_like_in_the_game) {
    Bets b{.pot = 800, .bet = {200, 200, 200, 200}, .money = {5275, 1875, 1857, 1517}};
    CHECK_EQ(splitMoney(b, 1, 0b1111), 2);                                  // two coppers are left over
    CHECK(b.money == (std::array<int64_t, kSeats>{6166, 0, 2748, 2408}));
    CHECK(b.bet == (std::array<int64_t, kSeats>{}));
}

// The replay in a recorded round of Banker's Dice: seats 0, 1 and 2 have tied, seat 3 had the first turn and has folded.
TEST(a_tie_is_replayed_like_in_the_game) {
    const Bets tied{.pot = 2000, .bet = {600, 600, 600, 200}, .money = {1900, 2325, 2382, 2717}, .act = {Raise, Call, Call, Fold}, .out = 0b1000,
                    .ante = 200, .base = 200, .canCheck = false, .fresh = false};
    Twin table(Game::Dice, minds(3), 1);
    table.put(tied, 3);
    table.replay(0b0111);
    CHECK_EQ(table.view().first, 3);
    for (int seat : {0, 1, 2}) CHECK(table.nextThrow() && table.view().turn == seat);
    CHECK(!table.nextThrow());
    table.beginBets(), table.settle();
    const TableView v = table.view();
    CHECK(v.phase == Phase::Bet && v.canCheck && v.fresh);
    CHECK_EQ(v.pot, 2000);
    CHECK_EQ(v.ante, 600);
    CHECK_EQ(v.base, 200);
    CHECK_EQ(v.turn, 0);
    for (int seat = 0; seat < kSeats; ++seat) {
        CHECK_EQ(v.seats[seat].bet, tied.bet[seat]);
        CHECK_EQ(v.seats[seat].money, tied.money[seat]);
        CHECK_EQ(v.seats[seat].folded, seat == 3);
        CHECK_EQ(v.seats[seat].act, seat == 3 ? Fold : NoMove);
    }

    // Cards: the first of the tied gets the first turn. Who has no money left keeps his All-in.
    Twin cards(Game::Duo, minds(3), 1);
    cards.put({.pot = 4700, .bet = {100, 1500, 1600, 1500}, .money = {1400, 100, 0, 100}, .act = {Fold, Call, AllIn, Call}, .out = 0b0001, .ante = 100, .base = 100}, 3);
    cards.replay(0b0110);
    CHECK_EQ(cards.view().first, 1);
    CHECK_EQ(cards.view().ante, 1600);
    CHECK_EQ(cards.view().seats[1].act, NoMove);
    CHECK_EQ(cards.view().seats[2].act, AllIn);
    CHECK(cards.view().seats[0].folded && cards.view().seats[3].folded);
}

TEST(money_is_conserved_and_every_game_ends) {
    int games = 0;
    for (Game game : kGames)
        for (int opponents = 1; opponents <= 3; ++opponents)
            for (uint64_t seed = 0; seed < 300; ++seed) {
                TableModel table(game, minds(opponents), seed);
                Watched<Wild> kliff;
                kliff.rng = Rng{seed};
                play(table, kliff);
                games += table.rounds() > 0;
            }
    CHECK_EQ(games, 2700);
}

// The mod itself plays: its advice is always possible, and in Duo and dice no move of an opponent surprises it.
TEST(the_mod_plays_whole_games) {
    int won = 0, games = 0;
    for (Game game : kGames)
        for (int opponents = 1; opponents <= 3; ++opponents)
            for (uint64_t seed = 0; seed < 20; ++seed) {
                TableModel table(game, minds(opponents), seed);
                Watched<Follower> kliff;
                kliff.accuses = seed % 2;
                play(table, kliff);
                ++games;
                won += table.money(0) + table.lost() == kliff.all;
                CHECK_EQ(kliff.refused, 0);
                if (game != Game::FiveCard) CHECK_EQ(kliff.impossible, 0);
                CHECK_EQ(kliff.dealt, table.bettings());
                CHECK_EQ(kliff.replays, table.replays());
            }
    CHECK(won > games * 3 / 4);
}

// Two tables that differ only in what Kliff cannot see show him the same, whatever is played.
TEST(hidden_hands_never_get_into_the_view) {
    Rng rng{11};
    int different = 0, pictures = 0;
    for (int round = 0; round < 3000; ++round) {
        Twin one(kGames[round % 3], minds(1 + round / 3 % 3), rng.below(UINT32_MAX));
        one.ante();
        one.deal();
        Twin other = one;
        other.dealHiddenAgain(rng);
        different += one.hands() != other.hands();
        const auto same = [&] { return ++pictures, CHECK_EQ(describe(one.view()), describe(other.view())); };
        if (!same()) return;
        while (one.nextThrow() && other.nextThrow())
            if (!same()) return;
        one.beginBets(), other.beginBets();
        if (!same()) return;
        one.settle(), other.settle();
        while (same() && !one.bets().done) {
            Wild wild{Rng{rng.below(UINT32_MAX)}};
            const Move move = wild.move(one.view());
            one.act(move), other.act(move);
        }
        if (describe(one.view()) != describe(other.view())) return;
    }
    CHECK(different > 2500);
    CHECK(pictures > 15000);
}

// The open stick is any of the hand: neither its place nor its rank among the others tells anything.
TEST(any_stick_can_be_the_open_one) {
    for (Game game : {Game::Duo, Game::FiveCard}) {
        constexpr int kDeals = 20000;
        const int size = game == Game::Duo ? 2 : 5;
        std::array<int, 5> lower{}, place{};
        Twin table(game, minds(1), 5);
        table.ante();
        for (int i = 0; i < kDeals; ++i) {
            table.deal();
            const auto [below, at] = table.openStick(2);
            ++lower[below], ++place[at];
        }
        const double each = static_cast<double>(kDeals) / size, off = 5 * std::sqrt(each);
        for (int i = 0; i < size; ++i) {
            CHECK_NEAR(lower[i], each, off);
            if (game == Game::FiveCard) CHECK_NEAR(place[i], each, off);
        }
    }
}
