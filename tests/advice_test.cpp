// Worlds, the percent and the choice of a move: small tables worked out by hand, then 200 positions against the reference model.
#include <algorithm>
#include <cmath>
#include <numeric>
#include <utility>

#include "../tools/thread_time.h"
#include "advice/master.h"
#include "advice/worlds.h"
#include "check.h"
#include "rows.h"

using namespace rg;

static constexpr uint8_t yellow(int number) { return static_cast<uint8_t>((number - 1) * 2); }
static constexpr uint8_t red(int number) { return static_cast<uint8_t>((number - 1) * 2 + 1); }
static constexpr uint8_t five(int number, int which = 0) { return static_cast<uint8_t>((number - 1) * 4 + which); }
static constexpr uint8_t bit(Move move) { return static_cast<uint8_t>(1 << move); }
static constexpr uint8_t kAllMoves = (1 << kMoves) - 1;
static constexpr std::array<int, kSeats> kMinds{0, 60, 60, 60};

// Kliff sits on seat 0, every opponent shows the same number of sticks or dice.
static Seen table(Game game, std::vector<uint8_t> mine, std::vector<std::vector<uint8_t>> open) {
    Seen seen{};
    seen.game = game;
    seen.dealtOrder = true;
    seen.mineCount = static_cast<uint8_t>(mine.size());
    std::copy(mine.begin(), mine.end(), seen.mine.begin());
    seen.alive = static_cast<SeatMask>((2 << open.size()) - 1);
    for (size_t i = 0; i < open.size(); ++i) {
        seen.openCount[i + 1] = static_cast<uint8_t>(open[i].size());
        std::copy(open[i].begin(), open[i].end(), seen.open[i + 1].begin());
    }
    return seen;
}

// The start of a round: everybody has put in the ante, Kliff moves first.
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

static double totalWeight(std::span<const World> worlds) {
    return std::accumulate(worlds.begin(), worlds.end(), 0.0, [](double sum, const World& w) { return sum + w.weight; });
}

static Advice advise(const Seen& seen, const Bets& bets, uint8_t moves = kAllMoves, uint64_t seed = 1) {
    Rng rng{seed};
    return choose(seen.game, bets, buildWorlds(seen, rng), kMinds, moves, 0, rng);
}

TEST(duo_two_players_has_17_worlds) {
    Rng rng{1};
    const auto worlds = buildWorlds(table(Game::Duo, {yellow(1), red(3)}, {{red(8)}}), rng);
    CHECK_EQ(worlds.size(), 17u);
    std::vector<int> got, want;
    for (const World& w : worlds) {
        CHECK(w.weight == 1);
        CHECK_EQ(w.hands[0].rank, duoHand(yellow(1), red(3)).rank);
        got.push_back(w.hands[1].rank);
    }
    for (uint8_t stick = 0; stick < 20; ++stick)
        if (stick != yellow(1) && stick != red(3) && stick != red(8)) want.push_back(duoHand(red(8), stick).rank);
    std::sort(got.begin(), got.end());
    std::sort(want.begin(), want.end());
    CHECK(got == want);
}

TEST(duo_worlds_are_counted_up_to_3000_and_sampled_beyond) {
    Rng rng{1};
    const std::vector<uint8_t> mine{yellow(1), red(3)};
    CHECK_EQ(buildWorlds(table(Game::Duo, mine, {{red(8)}, {red(9)}}), rng).size(), 16u * 15);
    CHECK_EQ(buildWorlds(table(Game::Duo, mine, {{red(8)}, {red(9)}, {red(10)}}), rng).size(), 15u * 14 * 13);
    CHECK_EQ(buildWorlds(table(Game::Duo, mine, {{}}), rng).size(), 18u * 17 / 2);
    CHECK_EQ(buildWorlds(table(Game::Duo, mine, {{red(8), red(2)}}), rng).size(), 1u);
    CHECK_EQ(buildWorlds(table(Game::Duo, mine, {{red(8), red(2)}, {red(9)}}), rng).size(), 15u);
    const auto sampled = buildWorlds(table(Game::Duo, mine, {{}, {red(9)}, {red(10)}}), rng);
    CHECK(sampled.size() >= 400 && sampled.size() <= 3000);
}

// Kliff has the red 1 and the red 3, so nobody else can hold the ranks 26 and 27, and there is only one pair of tens in the deck.
TEST(duo_sampled_worlds_use_every_stick_once) {
    Rng rng{1};
    for (const World& w : buildWorlds(table(Game::Duo, {red(3), red(1)}, {{}, {}, {yellow(4)}}), rng)) {
        for (int i = 1; i < kSeats; ++i) CHECK(w.hands[i].rank < 26);
        int tens = 0;
        for (int i = 1; i < kSeats; ++i) tens += w.hands[i].rank == 25;
        CHECK(tens <= 1);
    }
}

TEST(seats_that_do_not_play_have_no_hand) {
    Rng rng{1};
    Seen seen = table(Game::Duo, {yellow(1), red(3)}, {{red(8)}, {red(9)}, {red(10)}});
    seen.alive = 0b0101;
    const auto worlds = buildWorlds(seen, rng);
    CHECK_EQ(worlds.size(), 17u);   // what the table shows at their seats is from an earlier deal and may be anywhere now
    for (const World& w : worlds) CHECK(w.hands[1].rank == 0 && w.hands[3].rank == 0);
}

// Who has folded still holds his sticks. Only the red 4 and 7 together beat this hand of Kliff: seat 1 shows the 4, the folded seat 2 the 7.
TEST(sticks_of_a_folded_seat_stay_with_him) {
    Seen seen = table(Game::Duo, {red(1), red(8)}, {{red(4)}, {red(7)}});
    Rng rng{1};
    const auto worlds = buildWorlds(seen, rng);
    CHECK_EQ(worlds.size(), 16u * 15);
    CHECK_EQ(percent(Game::Duo, worlds, 0b0011, 0), 100);
    Bets bets = fresh(3, 1500, 100);
    bets.out |= 1 << 2;
    CHECK_EQ(choose(Game::Duo, bets, worlds, kMinds, kAllMoves, 0, rng).percent, 100);
    seen.alive = 0b0011;   // without the folded seat his 7 would be back in the deck
    CHECK(percent(Game::Duo, buildWorlds(seen, rng), 0b0011, 0) < 100);
}

TEST(input_that_makes_no_sense_gives_no_worlds) {
    const Seen duo = table(Game::Duo, {yellow(1), red(3)}, {{red(8)}, {red(9)}});
    const Seen cards = table(Game::FiveCard, {five(1), five(2), five(3), five(9), five(8)}, {{five(4)}});
    const Seen dice = table(Game::Dice, {4, 5, 6}, {{5, 2}});
    const auto none = [](Seen seen, auto spoil) {
        spoil(seen);
        Rng rng{1};
        return buildWorlds(seen, rng).empty();
    };
    for (const Seen& seen : {duo, cards, dice}) {
        CHECK(!none(seen, [](Seen&) {}));
        CHECK(none(seen, [](Seen& s) { s.me = -1; }));
        CHECK(none(seen, [](Seen& s) { s.me = 4; }));
        CHECK(none(seen, [](Seen& s) { s.mine[1] = 255; }));
        CHECK(none(seen, [](Seen& s) { s.mine[0] = 64; }));
        CHECK(none(seen, [](Seen& s) { s.open[1][0] = 254; }));
        CHECK(none(seen, [](Seen& s) { s.openCount[1] = 3; }));
        CHECK(!none(seen, [](Seen& s) { s.openCount[3] = 3, s.open[3] = {255, 255}; }));   // an empty seat
    }
    CHECK(none(duo, [](Seen& s) { s.open[2][0] = 20; }));   // there are 20 sticks
    CHECK(none(cards, [](Seen& s) { s.open[1][0] = 40; }));
    CHECK(none(dice, [](Seen& s) { s.open[1][0] = 0; }));
    CHECK(none(dice, [](Seen& s) { s.open[1][1] = 7; }));
    CHECK(none(dice, [](Seen& s) { s.mine[2] = 0; }));
}

TEST(no_cards_yet_no_worlds_no_advice) {
    Rng rng{1};
    CHECK(buildWorlds(table(Game::Duo, {yellow(1)}, {{red(8)}}), rng).empty());
    CHECK(buildWorlds(table(Game::FiveCard, {}, {{five(3)}}), rng).empty());
    CHECK(buildWorlds(table(Game::Dice, {1, 2}, {{3, 3}}), rng).empty());
    CHECK_EQ(percent(Game::Duo, {}, 0b0011, 0), 0);
    CHECK_EQ(choose(Game::Duo, fresh(2, 1500, 100), {}, kMinds, kAllMoves, 0, rng).move, NoMove);
}

TEST(dice_weights_sum) {
    Rng rng{1};
    for (uint8_t a = 1; a <= 6; ++a)
        for (uint8_t b = 1; b <= 6; ++b)
            for (const auto& open : std::vector<std::vector<std::vector<uint8_t>>>{{{a, b}}, {{a, b}, {b, 3}}, {{a, b}, {b, a}, {6, 6}}, {{a}, {}}})
                CHECK_NEAR(totalWeight(buildWorlds(table(Game::Dice, {4, 5, 6}, open), rng)), 1.0, 1e-9);
}

TEST(dice_hidden_die_may_be_a_cheater) {
    Rng rng{1};
    const auto worlds = buildWorlds(table(Game::Dice, {4, 5, 6}, {{5, 2}}), rng);   // 5-2-2 or 5-2-5, and a cheater takes the 2
    CHECK_EQ(worlds.size(), 2u);
    for (const World& w : worlds) CHECK_NEAR(w.weight, w.hands[1].rank == diceHand(5, 2, 2).rank ? 0.42 + 0.16 : 0.42, 1e-12);
    CHECK_EQ(percent(Game::Dice, worlds, 0b0011, 0), 100);
}

// The share of every rank among many sampled hands against a full count: the open stick and any four of the other 34, in any order.
TEST(five_open_stick_is_in_every_world) {
    const Seen seen = table(Game::FiveCard, {five(1), five(2), five(3), five(10), five(10, 1)}, {{five(10, 2)}});
    std::vector<uint8_t> rest;
    for (uint8_t stick = 0; stick < 40; ++stick)
        if (std::find(seen.mine.begin(), seen.mine.end(), stick) == seen.mine.end() && stick != seen.open[1][0]) rest.push_back(stick);
    CHECK_EQ(rest.size(), 34u);
    std::array<double, 25> rank{}, blind{};
    double all = 0;
    const size_t n = rest.size();
    for (size_t a = 0; a < n; ++a)
        for (size_t b = a + 1; b < n; ++b)
            for (size_t c = b + 1; c < n; ++c)
                for (size_t d = c + 1; d < n; ++d) {
                    const std::array<uint8_t, 5> hand{rest[a], rest[b], rest[c], rest[d], seen.open[1][0]};
                    all += 1;
                    rank[fiveHand(hand).rank] += 1;
                    for (int i = 0; i < 5; ++i)
                        for (int j = i + 1; j < 5; ++j) {   // the two sticks dealt last
                            std::array<uint8_t, 5> dealt = hand;
                            std::swap(dealt[j], dealt[4]);
                            std::swap(dealt[i], dealt[3]);
                            blind[fiveHand(dealt).blind] += 0.1;
                        }
                }
    Rng rng{1};
    std::array<double, 25> gotRank{}, gotBlind{};
    double got = 0;
    for (int i = 0; i < 60; ++i) {
        const auto worlds = buildWorlds(seen, rng);
        CHECK_EQ(worlds.size(), 1000u);
        for (const World& w : worlds) {
            CHECK(w.weight == 1);
            got += 1;
            gotRank[w.hands[1].rank] += 1;
            gotBlind[w.hands[1].blind] += 1;
        }
    }
    const auto same = [&](double count, double exact) {   // five sigmas
        const double p = exact / all;
        CHECK_NEAR(count / got, p, 5 * std::sqrt(p * (1 - p) / got));
    };
    for (size_t i = 0; i < rank.size(); ++i) same(gotRank[i], rank[i]), same(gotBlind[i], blind[i]);
}

TEST(five_own_order_is_random_when_it_was_not_seen) {
    Seen seen = table(Game::FiveCard, {five(2), five(3), five(5), five(7), five(7, 1)}, {{five(9)}});
    Rng rng{1};
    for (const World& w : buildWorlds(seen, rng)) CHECK(w.hands[0].rank == 21 && w.hands[0].blind == 21);
    seen.dealtOrder = false;
    int ready = 0, count = 0;
    for (int i = 0; i < 100; ++i)
        for (const World& w : buildWorlds(seen, rng)) {
            CHECK_EQ(w.hands[0].rank, 21);
            CHECK(w.hands[0].blind == 0 || w.hands[0].blind == 21);
            ready += w.hands[0].blind == 21;
            ++count;
        }
    CHECK_NEAR(ready / static_cast<double>(count), 0.1, 0.01);   // one split in ten has 2+3+5 in front
}

TEST(sure_win_is_100) {
    const Seen seen = table(Game::Duo, {red(3), red(8)}, {{red(1)}, {yellow(10)}});
    const Advice advice = advise(seen, fresh(3, 1500, 100));
    CHECK_EQ(advice.percent, 100);
    CHECK(advice.move != Fold && advice.move != NoMove);
}

TEST(sure_loss_is_0_and_never_costs) {
    const Seen seen = table(Game::Dice, {1, 2, 3}, {{6, 6}, {5, 5}});   // the worst hand there is
    Bets bets = fresh(3, 2500, 200);
    for (uint64_t seed = 1; seed <= 50; ++seed) {
        const Advice advice = advise(seen, bets, kAllMoves, seed);
        CHECK_EQ(advice.percent, 0);
        CHECK_EQ(advice.move, Check);
    }
    bets.turn = 1;
    bets = apply(apply(bets, 1, Raise), 2, Call);
    CHECK_EQ(bets.turn, 0);
    for (uint64_t seed = 1; seed <= 50; ++seed) {
        const Advice advice = advise(seen, bets, kAllMoves & ~bit(Check), seed);
        CHECK_EQ(advice.percent, 0);
        CHECK_EQ(advice.move, Fold);
    }
}

static World world(double weight, int mine, int other, int third = 0) {
    const auto hand = [](int rank) { return Hand{.rank = static_cast<uint8_t>(rank), .blind = static_cast<uint8_t>(rank)}; };
    return {weight, {hand(mine), hand(other), hand(third)}};
}

TEST(almost_sure_is_99) {
    std::vector<World> worlds{world(999, 5, 4), world(1, 5, 6)};
    CHECK_EQ(percent(Game::Dice, worlds, 0b0011, 0), 99);
    CHECK_EQ(percent(Game::Dice, worlds, 0b0011, 1), 1);
    worlds[1].weight = 0;   // a world that cannot be does not count
    CHECK_EQ(percent(Game::Dice, worlds, 0b0011, 0), 100);
    CHECK_EQ(percent(Game::Dice, worlds, 0b0011, 1), 0);
    worlds[1] = world(1, 5, 5);   // a tie is not a sure win either
    CHECK_EQ(percent(Game::Dice, worlds, 0b0011, 0), 99);
}

TEST(tie_counts_as_a_share) {
    CHECK_EQ(percent(Game::Dice, std::vector{world(1, 5, 5)}, 0b0011, 0), 50);
    CHECK_EQ(percent(Game::Dice, std::vector{world(1, 5, 5, 5)}, 0b0111, 0), 33);
    CHECK_EQ(percent(Game::Dice, std::vector{world(3, 5, 5), world(1, 5, 4)}, 0b0011, 0), 63);   // 62.5
    CHECK_EQ(percent(Game::Dice, std::vector{world(1, 5, 5, 6)}, 0b0111, 0), 0);
    CHECK_EQ(percent(Game::Dice, std::vector{world(1, 5, 5, 6)}, 0b0011, 0), 50);   // the third one has folded
    CHECK_EQ(percent(Game::Dice, std::vector{world(1, 5, 4)}, 0b0010, 0), 0);
}

// A sample cannot prove anything: the one bad world may be missing from it.
TEST(sampled_worlds_are_never_certain) {
    Rng rng{1};
    const auto cards = buildWorlds(table(Game::FiveCard, {five(10), five(10, 1), five(10, 2), five(3), five(7)}, {{five(4)}, {five(5)}}), rng);
    CHECK_EQ(cards[0].hands[0].rank, 24);
    CHECK_EQ(percent(Game::FiveCard, cards, 0b0111, 0), 99);
    CHECK_EQ(percent(Game::FiveCard, cards, 0b0111, 1), 1);
    CHECK_EQ(percent(Game::FiveCard, cards, 0b0001, 0), 100);   // all the others have folded
    CHECK_EQ(percent(Game::FiveCard, cards, 0b0110, 0), 0);     // he has folded

    const std::vector<uint8_t> prime{red(3), red(8)};
    CHECK_EQ(percent(Game::Duo, buildWorlds(table(Game::Duo, prime, {{}, {}}), rng), 0b0111, 0), 99);
    CHECK_EQ(percent(Game::Duo, buildWorlds(table(Game::Duo, prime, {{}}), rng), 0b0011, 0), 100);   // 153 worlds: all of them
}

TEST(five_card_percent_is_about_the_real_hand) {
    World w = world(1, 0, 0);
    w.hands[0] = {.rank = 20, .blind = 0};
    w.hands[1] = {.rank = 3, .blind = 3};
    CHECK_EQ(percent(Game::FiveCard, std::vector{w}, 0b0011, 0), 100);
}

TEST(only_allowed_moves) {
    const Seen seen = table(Game::Duo, {yellow(5), red(5)}, {{red(8)}, {red(9)}});
    const Bets bets = fresh(3, 1500, 100);
    for (int i = 0; i < kMoves; ++i) CHECK_EQ(advise(seen, bets, static_cast<uint8_t>(1 << i)).move, i);
    for (int moves = 1; moves <= kAllMoves; ++moves) {
        const Advice advice = advise(seen, bets, static_cast<uint8_t>(moves));
        CHECK(advice.move != NoMove && moves >> advice.move & 1);
        for (int i = 0; i < kMoves; ++i)
            if (moves >> i & 1) CHECK(advice.value[advice.move] >= advice.value[i]);
    }
    const Advice nothing = advise(seen, bets, 0);
    CHECK_EQ(nothing.move, NoMove);
    CHECK_EQ(nothing.percent, advise(seen, bets).percent);
}

// Kliff must add 200 and has 150: whatever he adds is all he has, and he plays only for as much as he has put in.
static Bets shortOfMoney(int64_t ante, int64_t need, int64_t money) {
    Bets b = fresh(2, 5000, ante);
    b.bet[1] += need;
    b.pot += need;
    b.money[0] = money;
    b.act[1] = Raise;
    b.canCheck = b.fresh = false;
    return b;
}

TEST(short_money_all_in) {
    const Bets bets = shortOfMoney(100, 200, 150);
    const uint8_t moves = kAllMoves & ~bit(Check);
    const Advice win = advise(table(Game::Duo, {red(3), red(8)}, {{yellow(1)}}), bets, moves);
    CHECK_EQ(win.percent, 100);
    CHECK_EQ(win.move, Call);   // of four equal moves
    for (Move move : {Call, Raise, Half, AllIn}) CHECK_NEAR(win.value[move], std::pow(500, 0.2), 1e-9);   // 100 + 150, and as much of the other's
    CHECK_NEAR(win.value[Fold], std::pow(150, 0.2), 1e-9);
    CHECK_EQ(advise(table(Game::Duo, {red(3), red(8)}, {{yellow(1)}}), bets, bit(Fold) | bit(AllIn)).move, AllIn);   // Call may be greyed out

    const Advice loss = advise(table(Game::Dice, {1, 2, 3}, {{6, 6}}), bets, moves);
    CHECK_EQ(loss.move, Fold);
    for (Move move : {Call, Raise, Half, AllIn}) CHECK(loss.value[move] == 0);
}

// The first move of a replay can end it: nobody else is asked when only one of them still has money.
TEST(all_in_that_ends_a_replay_wins_only_what_is_there) {
    Bets bets = fresh(2, 1000, 300);
    bets.base = 100;
    const Seen seen = table(Game::Duo, {red(3), red(8)}, {{yellow(1)}});
    const Advice advice = advise(seen, bets);
    CHECK_EQ(advice.percent, 100);
    CHECK_NEAR(advice.value[AllIn], std::pow(1000 + 300 + 300, 0.2), 1e-9);
    CHECK(advise(seen, fresh(2, 1000, 300)).value[AllIn] > advice.value[AllIn] + 0.01);   // not a replay: the other one may call
}

TEST(five_card_utility_has_a_floor) {
    const Bets bets = shortOfMoney(400, 800, 500);
    const std::vector<World> worlds{world(1, 3, 20)};
    Rng rng{1};
    const Advice advice = choose(Game::FiveCard, bets, worlds, kMinds, kAllMoves & ~bit(Check), 0, rng);
    CHECK_EQ(advice.move, Fold);
    CHECK_NEAR(advice.value[Fold], -std::pow(500, -0.7), 1e-12);
    CHECK_NEAR(advice.value[AllIn], -std::pow(100, -0.7), 1e-12);   // everything is lost: a quarter of the ante
}

TEST(same_seed_same_advice) {
    const Seen seen = table(Game::FiveCard, {five(1), five(2), five(3), five(9), five(8)}, {{five(4)}, {five(5)}, {five(6)}});
    const Bets bets = fresh(4, 15000, 400);
    const Advice a = advise(seen, bets, kAllMoves, 7), b = advise(seen, bets, kAllMoves, 7), other = advise(seen, bets, kAllMoves, 8);
    CHECK_EQ(a.move, b.move);
    CHECK_EQ(a.percent, b.percent);
    CHECK(a.value == b.value);
    CHECK(a.value != other.value);
}

// A position before a move of Kliff, and what the reference model says about every move.
struct Position {
    Seen seen;
    Bets start;
    std::array<int, kSeats> minds{};
    std::vector<std::pair<int, Move>> moves;   // since the start of the bets
    Chances mean{}, spread{};                  // of the utility
};

static Position readPosition(const std::vector<double>& numbers) {
    Row row{numbers};
    Position p{};
    p.seen.game = row.next<Game>();
    const int n = row.next();
    Bets& b = p.start;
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
    for (int i = 0; i < n; ++i) p.minds[i] = row.next();
    p.seen.alive = ~b.out & 0b1111;
    p.seen.dealtOrder = true;
    p.seen.mineCount = p.seen.game == Game::Duo ? 2 : p.seen.game == Game::FiveCard ? 5 : 3;
    for (int i = 0; i < p.seen.mineCount; ++i) p.seen.mine[i] = row.next<uint8_t>();
    for (int i = 1; i < n; ++i) {
        p.seen.openCount[i] = p.seen.game == Game::Dice ? 2 : 1;
        for (int j = 0; j < p.seen.openCount[i]; ++j) p.seen.open[i][j] = row.next<uint8_t>();
    }
    for (int left = row.next(); left > 0; --left) {
        const int seat = row.next();
        p.moves.emplace_back(seat, row.next<Move>());
    }
    for (int i = 0; i < kMoves; ++i) p.mean[i] = row.next<double>(), p.spread[i] = row.next<double>();
    CHECK(row.finished());
    return p;
}

// The worlds of a position, weighted by the moves the opponents have made, and the bets as they are now.
// Five-Card worlds are a random sample: `samples` of them are put together.
static std::pair<std::vector<World>, Bets> replay(const Position& p, Rng& rng, int samples = 1) {
    std::vector<World> worlds;
    for (int i = 0; i < samples; ++i) {
        const auto more = buildWorlds(p.seen, rng);
        worlds.insert(worlds.end(), more.begin(), more.end());
    }
    Bets bets = p.start;
    for (const auto& [seat, move] : p.moves) {
        CHECK_EQ(bets.turn, seat);
        if (seat != 0) {
            std::vector<World> weighted = worlds;
            for (World& w : weighted) w.weight *= decide(p.seen.game, bets, seat, w.hands, p.minds[seat])[move];
            if (totalWeight(weighted) > 0) worlds = weighted;
        }
        bets = apply(bets, seat, move);
    }
    CHECK_EQ(bets.turn, 0);
    return {worlds, bets};
}

// One over the number of equal worlds that would tell as much as these weighted ones; 0 when they are all there is, not a sample.
static double worldsNoise(Game game, std::span<const World> worlds) {
    if (game != Game::FiveCard) return 0;
    double squares = 0;
    for (const World& w : worlds) squares += w.weight * w.weight;
    return squares / (totalWeight(worlds) * totalWeight(worlds));
}

// Both sides are averages over random playouts, so they are compared within the error of such an average. One sigma is spread / sqrt(number),
// where the spread of a single playout comes from the model. In Five-Card the worlds are a sample too, and that adds 1 / worlds to 1 / number.
constexpr double kPlayouts = 400, kModelPlayouts = 20000;
constexpr int kRuns = 20;

// The model does not fold while it can check.
static uint8_t movesOf(const Bets& bets) { return kAllMoves & ~bit(bets.canCheck ? Fold : Check); }
static int bestOf(const Position& p, uint8_t moves) {
    int best = NoMove;
    for (int i = 0; i < kMoves; ++i)
        if (moves >> i & 1 && (best == NoMove || p.mean[i] > p.mean[best])) best = i;
    return best;
}

// The average of kRuns calls has kRuns * 400 playouts, the model has 20000: the values must agree within 5 sigmas of both together.
// Five-Card gets about as many worlds as the model had (20 * 1000): a rough chance to win would move his later calls and folds, not only add noise.
TEST(values_match_the_model) {
    const auto rows = rowsOf("advice");
    CHECK_EQ(rows.size(), 200u);
    uint64_t seed = 0;
    for (const auto& numbers : rows) {
        const Position p = readPosition(numbers);
        Rng rng{++seed};
        const auto [worlds, bets] = replay(p, rng, p.seen.game == Game::FiveCard ? 20 : 1);
        const uint8_t moves = movesOf(bets);
        Chances sum{};
        for (int run = 0; run < kRuns; ++run) {
            const Advice advice = choose(p.seen.game, bets, worlds, p.minds, moves, 0, rng);
            for (int i = 0; i < kMoves; ++i) sum[i] += advice.value[i];
        }
        const double noise = 1 / (kPlayouts * kRuns) + 1 / kModelPlayouts + 2 * worldsNoise(p.seen.game, worlds);
        for (int i = 0; i < kMoves; ++i) {
            if (!(moves >> i & 1)) continue;
            const double rounding = 1e-8 * std::abs(p.mean[i]);   // the rows have 10 digits
            CHECK_NEAR(sum[i] / kRuns, p.mean[i], 5 * p.spread[i] * std::sqrt(noise) + rounding);
        }
    }
}

// One call has 400 playouts per move, so the difference of two moves is off by sqrt((spread1^2 + spread2^2) / 400). A move that is worse
// by more than 4 sigmas of that would be taken by chance once in 30000 times: such a choice is an error in the code.
// Losses are measured against the utility of the money Kliff has now. A few Five-Card positions, where a rare loss takes everything, are so
// noisy that a move worse by over 2 % is taken again and again. So the number of such choices is held against what the noise explains: the
// chance that it covers the loss, added up over all calls. The true noise is smaller, because all moves are played with the same luck.
// Every game is counted by itself: Five-Card would hide mistakes in the other two.
TEST(choices_are_as_good_as_in_the_model) {
    struct Count {
        const char* game;
        int calls = 0, same = 0, over2 = 0;
        double lost = 0, explained = 0;
    } counts[] = {{"Duo"}, {"Five-Card"}, {"dice"}};
    uint64_t seed = 0;
    for (const auto& numbers : rowsOf("advice")) {
        const Position p = readPosition(numbers);
        Count& count = counts[static_cast<int>(p.seen.game)];
        for (int run = 0; run < kRuns; ++run) {
            Rng rng{++seed};
            const auto [worlds, bets] = replay(p, rng);
            const uint8_t moves = movesOf(bets);
            const Move chosen = choose(p.seen.game, bets, worlds, p.minds, moves, 0, rng).move;
            if (!CHECK(chosen != NoMove && moves >> chosen & 1)) return;
            const int best = bestOf(p, moves);
            const double noise = std::sqrt(1 / kPlayouts + worldsNoise(p.seen.game, worlds));
            const auto sigma = [&](int move) { return std::hypot(p.spread[best], p.spread[move]) * noise; };
            const double loss = p.mean[best] - p.mean[chosen];
            CHECK(loss <= 4 * sigma(chosen));

            const double unit = std::pow(bets.money[0] + bets.bet[0], p.seen.game == Game::FiveCard ? -0.7 : 0.2);
            for (int i = 0; i < kMoves; ++i)
                if (const double worse = p.mean[best] - p.mean[i]; moves >> i & 1 && worse > 0.02 * unit && sigma(i) > 0)
                    count.explained += std::erfc(worse / sigma(i) / std::sqrt(2)) / 2;
            ++count.calls;
            count.same += loss == 0;
            count.over2 += loss > 0.02 * unit;
            count.lost += loss / unit;
        }
    }
    for (const Count& c : counts) {
        std::printf("choices against the model in %s: the same or equal in %.1f%%, worse by over 2%% in %.2f%% (noise explains %.2f%%), on average by %.3f%%\n",
                    c.game, 100.0 * c.same / c.calls, 100.0 * c.over2 / c.calls, 100 * c.explained / c.calls, 100 * c.lost / c.calls);
        CHECK(c.calls >= 66 * kRuns);
        CHECK(c.same > 0.9 * c.calls);
        CHECK(c.over2 <= c.explained + 3);   // in Duo and dice the noise explains hardly any, and one call may be bad luck
        CHECK(c.lost < 0.0004 * c.calls);
    }
}

// A tie is a replay: he wins all of it or loses all of it, and careful play does not like that. So the utility is averaged, not the money.
TEST(tie_is_all_or_nothing) {
    Bets bets = fresh(2, 1000, 300);
    bets.base = 100;   // a replay: his all-in ends the betting
    Rng rng{1};
    const auto value = [&](Game game, const World& w) { return choose(game, bets, std::vector{w}, kMinds, bit(AllIn), 0, rng).value[AllIn]; };
    CHECK_NEAR(value(Game::Dice, world(1, 5, 5)), (std::pow(1600, 0.2) + std::pow(1000, 0.2)) / 2, 1e-9);
    CHECK_NEAR(value(Game::FiveCard, world(1, 5, 5)), -(std::pow(1600, -0.7) + std::pow(1000, -0.7)) / 2, 1e-12);

    bets = fresh(3, 1000, 300);
    bets.base = 100;
    bets.money = {1000, 0, 0, 0};
    CHECK_NEAR(value(Game::Dice, world(1, 5, 5, 5)), (std::pow(1900, 0.2) + 2 * std::pow(1000, 0.2)) / 3, 1e-9);
    CHECK_NEAR(value(Game::Dice, world(1, 5, 5, 4)), (std::pow(1900, 0.2) + std::pow(1000, 0.2)) / 2, 1e-9);
}

// A check costs nothing, and he can still fold later.
TEST(no_fold_while_a_check_is_free) {
    for (uint8_t a = 0; a < 20; ++a)
        for (uint8_t b = 0; b < a; ++b) {
            std::vector<std::vector<uint8_t>> open;
            for (uint8_t stick = 19; open.size() < 3; --stick)
                if (stick != a && stick != b) open.push_back({stick});
            const Advice advice = advise(table(Game::Duo, {a, b}, open), fresh(4, 300, 100));
            CHECK(advice.move != Fold);
            CHECK(advice.value[Fold] == 0);   // not even played out
        }
    const Seen worst = table(Game::Dice, {1, 2, 3}, {{6, 6}});
    CHECK_EQ(advise(worst, fresh(2, 2500, 200), bit(Fold) | bit(Check)).move, Check);
    CHECK_EQ(advise(worst, fresh(2, 2500, 200), bit(Fold)).move, Fold);   // the Check row is grey, whatever the bets say
}

// Bets that make no sense, as if the table was read while the game was changing it: no hang.
TEST(endless_round_is_cut) {
    Bets bets = fresh(3, 1500, 0);
    bets.canCheck = bets.fresh = false;
    bets.money[0] = 0;
    Rng rng{1};
    const Advice advice = choose(Game::Dice, bets, std::vector{world(1, 5, 5, 5)}, kMinds, bit(AllIn), 0, rng);
    CHECK_EQ(advice.move, AllIn);
}

// The advice is worked out inside a frame of the game: worlds and choice together take at most 2 ms at a table of four.
TEST(advice_fits_in_a_frame) {
    const struct { const char* name; Seen seen; Bets bets; } tables[] = {
        {"Duo", table(Game::Duo, {yellow(5), red(5)}, {{red(8)}, {red(9)}, {red(10)}}), fresh(4, 1400, 100)},
        {"Five-Card", table(Game::FiveCard, {five(1), five(2), five(3), five(9), five(8)}, {{five(4)}, {five(5)}, {five(6)}}), fresh(4, 14600, 400)},
        {"dice", table(Game::Dice, {4, 4, 6}, {{6, 6}, {5, 5}, {3, 3}}), fresh(4, 2600, 200)},
    };
    for (const auto& t : tables) {
        std::vector<double> ms;
        for (int run = 0; run < 200; ++run) {
            const ThreadTimer timer;
            const Advice advice = advise(t.seen, t.bets, kAllMoves, run);
            ms.push_back(timer.ms());
            CHECK(advice.move != NoMove);
        }
        std::sort(ms.begin(), ms.end());
        std::printf("advice in %s: %.2f ms, 95 of 100 within %.2f ms\n", t.name, ms[100], ms[190]);
        CHECK(ms[190] <= 2);
    }
}
