#include "autoplay.h"

#include <algorithm>

namespace rg {

namespace {

// Milliseconds.
constexpr uint64_t kSamePress = 400;       // the game may report one press of the Autoplay key more than once
constexpr uint64_t kLookFirst = 1500;      // the player sees the rows and what is lit before it is pressed
constexpr uint64_t kAccuseAfter = 500;     // the sign of cheating has to last this long; it is there for about 5 s
constexpr uint64_t kGreyStart = 3000;      // Start is grey: not enough money, or nobody to play with
constexpr uint64_t kNoStart = 10000;       // only Back is there; a new table shows it alone for about 3.2 s
constexpr uint64_t kAnswer = 2000;         // a move or Start changes the table at once
constexpr uint64_t kAccuseAnswer = 10000;  // Accuse does not: the game first finishes the deal or the look under the cup; 1.1 to 7.7 s seen

constexpr uint32_t kOutOfPlay = 0xFFFFFFFF;   // Seat::order of an opponent who has left the game

bool passed(uint64_t now, uint64_t since, uint64_t ms) { return now >= since + ms; }

const Row* find(std::span<const Row> rows, Key key) {
    const auto row = std::ranges::find(rows, key, &Row::key);
    return row == rows.end() ? nullptr : &*row;
}

bool live(const Row* row) { return row && !row->off; }

bool anyMove(std::span<const Row> rows) {
    return std::ranges::any_of(rows, [](const Row& row) { return !row.off && moveOf(row.key) != NoMove; });
}

bool anyOpponent(const TableView& table) {
    for (int i = 0; i < kSeats; ++i)
        if (i != table.me && table.seats[i].here && table.seats[i].order != kOutOfPlay) return true;
    return false;
}

}  // namespace

bool Autoplay::on() const { return on_; }
const char* Autoplay::reason() const { return reason_; }

void Autoplay::toggle(uint64_t now) {
    if (toggled_ && now <= toggledAt_ + kSamePress) return;
    toggled_ = true;
    toggledAt_ = now;
    if (on_) return turnOff("the player turned it off");
    on_ = true;
    reason_ = "";
}

void Autoplay::playerPressed(Key key) {
    if (moveOf(key) != NoMove || key == Key::Start || key == Key::Back || key == Key::Accuse) turnOff("the player pressed a key");
}

void Autoplay::tableGone() {
    turnOff("the table is gone");
    accusing_ = false;
}

void Autoplay::turnOff(const char* why) {
    if (!on_) return;
    on_ = waiting_ = false;
    reason_ = why;
}

Key Autoplay::step(const Moment& m) {
    if (m.accuse && !accusing_) accuseSince_ = m.now;
    accusing_ = m.accuse;
    if (m.advice != advice_ || (m.advice != NoMove && m.percent != percent_)) litSince_ = m.now;
    advice_ = m.advice;
    percent_ = m.percent;
    if (!on_ || !m.table) return Key::None;

    if (waiting_) {
        if (lookAt(*m.table) == before_) {
            if (m.now >= waitUntil_) turnOff("the table did not change after the press");
            return Key::None;
        }
        waiting_ = false;
    }

    const Row* const start = find(m.rows, Key::Start);
    if (!anyOpponent(*m.table)) turnOff("no opponents left");
    else if (start && start->off && m.now > m.since + kGreyStart) turnOff("Start has been grey for 3 s");
    else if (!start && find(m.rows, Key::Back) && m.now > m.since + kNoStart) turnOff("no Start for 10 s");
    if (!on_ || (pressed_ && pressedStamp_ == m.stamp)) return Key::None;

    // Without the sign the same row is Kliff's own cheating, "Change Dice": it is never pressed. While the sign is young, nothing else
    // is pressed either: any press would take the chance to accuse away.
    if (m.accuse && live(find(m.rows, Key::Accuse)))
        return passed(m.now, accuseSince_, kAccuseAfter) ? press(Key::Accuse, m) : Key::None;

    if (!passed(m.now, std::max(m.since, litSince_), kLookFirst)) return Key::None;
    if (live(start)) return press(Key::Start, m);
    const bool myTurn = m.table->phase == Phase::Bet && m.table->turn == m.table->me && m.table->phaseTime > 0;
    if (!myTurn) return Key::None;
    // There would have been advice by now. The player still has most of the ten seconds before the game moves for him.
    if (m.advice == NoMove && anyMove(m.rows)) turnOff("no advice for this turn");
    const Key move = keyOf(m.advice);
    return on_ && live(find(m.rows, move)) ? press(move, m) : Key::None;
}

Key Autoplay::press(Key key, const Moment& m) {
    waiting_ = pressed_ = true;
    waitUntil_ = m.now + (key == Key::Accuse ? kAccuseAnswer : kAnswer);
    before_ = lookAt(*m.table);
    pressedStamp_ = m.stamp;
    return key;
}

Autoplay::Look Autoplay::lookAt(const TableView& table) {
    Look look{table.phase, table.turn, {}, {}};
    for (int i = 0; i < kSeats; ++i) {
        look.bet[i] = table.seats[i].bet;
        look.act[i] = table.seats[i].act;
    }
    return look;
}

}  // namespace rg
