// Plays whole games against the model of the table and counts how often Kliff takes all the money. He does what the mod advises and
// knows only what the mod can see.
//   match.exe duo|five|dice MINDS SECONDS [accuse]
//   match.exe duo 30,60,70 50         three opponents with these minds, 50 seconds
//   match.exe dice 30,30,30 50 accuse     every opponent who swaps his die is accused
#include <windows.h>

#include <algorithm>
#include <charconv>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <optional>
#include <random>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#include "table_model.h"
#include "thread_time.h"

using namespace rg;

namespace {

constexpr int kThreads = 8;
using Clock = std::chrono::steady_clock;

struct Slowest {
    uint64_t most = 0, all = 0;
    int64_t calls = 0, over = 0;       // over: longer than the limit
    void add(uint64_t ticks, uint64_t limit) {
        most = std::max(most, ticks);
        all += ticks;
        over += ticks > limit;
        ++calls;
    }
    void add(const Slowest& other) { most = std::max(most, other.most), all += other.all, over += other.over, calls += other.calls; }
};

struct Timed : Follower {
    uint64_t limit = 0;
    Slowest advice, looking;           // looking: at a picture of the table; the worlds are built and weighed there

    void see(const TableView& view) {
        const uint64_t start = threadTicks();
        Follower::see(view);
        looking.add(threadTicks() - start, limit);
    }
    Move move(const TableView& view) {
        const uint64_t start = threadTicks();
        const Move move = Follower::move(view);
        advice.add(threadTicks() - start, limit);
        return move;
    }
};

struct Sum {
    int64_t games = 0, won = 0, unfinished = 0, rounds = 0, replays = 0, refused = 0, impossible = 0;
    std::array<int64_t, kMoves> moves{};
    Slowest advice, looking;
    void add(const Sum& s) {
        games += s.games, won += s.won, unfinished += s.unfinished, rounds += s.rounds, replays += s.replays, refused += s.refused, impossible += s.impossible;
        for (int i = 0; i < kMoves; ++i) moves[i] += s.moves[i];
        advice.add(s.advice), looking.add(s.looking);
    }
};

void play(Game game, std::span<const int> minds, bool accuse, uint64_t seed, Clock::time_point end, uint64_t limit, Sum& sum) {
    Rng seeds{seed};
    Sum mine;
    while (Clock::now() < end) {
        TableModel table(game, minds, static_cast<uint64_t>(seeds.below(UINT32_MAX)) << 32 | seeds.below(UINT32_MAX));
        Timed kliff;
        kliff.accuses = accuse;
        kliff.limit = limit;
        mine.won += playGame(table, kliff);
        ++mine.games;
        mine.unfinished += table.goesOn();
        mine.rounds += table.rounds();
        mine.replays += table.replays();
        mine.refused += kliff.refused;
        mine.impossible += kliff.impossible;
        for (int i = 0; i < kMoves; ++i) mine.moves[i] += kliff.moves[i];
        mine.advice.add(kliff.advice);
        mine.looking.add(kliff.looking);
    }
    sum = mine;
}

// The number, if the text is one and nothing else.
std::optional<int> number(std::string_view text) {
    int value = 0;
    const char* const end = text.data() + text.size();
    const auto [rest, error] = std::from_chars(text.data(), end, value);
    if (error != std::errc() || rest != end) return std::nullopt;
    return value;
}

int usage() {
    std::fputs("usage: match.exe duo|five|dice MINDS SECONDS [accuse]   for example: match.exe duo 30,60,70 50\n", stderr);
    return 2;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 4 || argc > 5) return usage();
    const std::string_view name = argv[1];
    if (name != "duo" && name != "five" && name != "dice") return usage();
    const Game game = name == "duo" ? Game::Duo : name == "five" ? Game::FiveCard : Game::Dice;
    std::vector<int> minds;
    for (std::string_view left = argv[2];;) {
        const size_t comma = left.find(',');
        const std::optional<int> mind = number(left.substr(0, comma));
        if (!mind || *mind < 0 || *mind > 100) return usage();
        minds.push_back(*mind);
        if (comma == left.npos) break;
        left.remove_prefix(comma + 1);
    }
    const int seconds = number(argv[3]).value_or(0);
    const bool accuse = argc == 5 && std::string_view(argv[4]) == "accuse";
    if (minds.size() >= static_cast<size_t>(kSeats) || seconds <= 0 || (argc == 5 && !accuse)) return usage();
    if (accuse && game != Game::Dice) return std::fputs("accuse: only the dice table has cheaters here\n", stderr), 2;

    SetPriorityClass(GetCurrentProcess(), BELOW_NORMAL_PRIORITY_CLASS);   // the game may be running
    const double perMs = ticksPerMs();
    std::random_device random;
    std::vector<Sum> sums(kThreads);
    const auto start = Clock::now();
    {
        std::vector<std::jthread> threads;
        for (Sum& sum : sums)
            threads.emplace_back(play, game, std::span<const int>(minds), accuse, static_cast<uint64_t>(random()) << 32 | random(),
                                 start + std::chrono::seconds(seconds), static_cast<uint64_t>(2 * perMs), std::ref(sum));
    }
    const double took = std::chrono::duration<double>(Clock::now() - start).count();
    Sum all;
    for (const Sum& sum : sums) all.add(sum);

    const double games = static_cast<double>(all.games), rounds = static_cast<double>(all.rounds), won = static_cast<double>(all.won) / games;
    std::printf("%s, minds %s%s: %lld tables, %.0f a second\n", argv[1], argv[2], accuse ? ", accuse" : "", static_cast<long long>(all.games), games / took);
    std::printf("  all the money: %.2f%% +-%.2f, %.1f rounds a table\n", 100 * won, 200 * std::sqrt(won * (1 - won) / games), rounds / games);
    std::printf("  per 1000 rounds: %.2f impossible moves, %.1f replays\n", 1000 * static_cast<double>(all.impossible) / rounds, 1000 * static_cast<double>(all.replays) / rounds);
    std::printf("  advice that was not possible: %lld of %lld; games without an end: %lld\n", static_cast<long long>(all.refused),
                static_cast<long long>(all.advice.calls), static_cast<long long>(all.unfinished));
    const auto time = [&](const char* what, const Slowest& s) {
        std::printf("  %s: %.2f ms on average, the longest %.2f ms, over 2 ms %lld of %lld\n", what, static_cast<double>(s.all) / static_cast<double>(s.calls) / perMs,
                    static_cast<double>(s.most) / perMs, static_cast<long long>(s.over), static_cast<long long>(s.calls));
    };
    time("advise()", all.advice);
    time("see()", all.looking);
    std::printf("  moves:");
    static const char* const kNames[] = {"Fold", "Check", "Call", "Raise", "Half", "All-in"};
    for (int i = 0; i < kMoves; ++i) std::printf(" %s %.0f%%", kNames[i], 100 * static_cast<double>(all.moves[i]) / static_cast<double>(all.advice.calls));
    std::printf("\n");
    return 0;
}
