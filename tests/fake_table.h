#pragma once
// A gambling table laid out in memory like the game's own, for tests. Build it by hand:
//
//     FakeTable t(Game::Duo);                              // Kliff alone in seat 0, phase Ready
//     t.sit(2, 1500, 60).hand(0, {duo(3, 1), duo(8, 1)}).hand(2, {duo(4), duo(9, 1)});
//     t.phase(Phase::Bet).turn(2).bet(2, 300, Raise).pot(400);
//     const Reading r = t.read();                          // r.ok, r.view, r.marks
//
// or from a line of a recorded game: for (const Record& line : recorded("table-20261222-005418")) FakeTable t(line);
//
// The offsets are written down here a second time, not taken from reader.cpp, so that a wrong one on either side is caught.
// Every byte that is not known is junk (0xCD): a reader that looks at the wrong place does not find a harmless zero.
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <initializer_list>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include "table/reader.h"

namespace fake {

using namespace rg;

// Card numbers as in rules/hands.h. Five-Card: which of the four equal numbers, 0 and 2 are red.
inline uint8_t duo(int number, int red = 0) { return static_cast<uint8_t>((number - 1) * 2 + red); }
inline uint8_t five(int number, int which = 0) { return static_cast<uint8_t>((number - 1) * 4 + which); }

// ---- A line of a recorded game. The numbers are what the log says; the hex fields are raw bytes of the table and the seats.

using Bytes = std::vector<uint8_t>;

inline std::vector<std::string> split(const std::string& text, char by) {
    std::vector<std::string> parts(1);
    for (char c : text) {
        if (c == by) parts.emplace_back();
        else parts.back() += c;
    }
    return parts;
}
inline Bytes unhex(const std::string& text) {
    Bytes bytes;
    for (size_t i = 0; i + 1 < text.size(); i += 2) bytes.push_back(static_cast<uint8_t>(std::stoi(text.substr(i, 2), nullptr, 16)));
    return bytes;
}

struct RecordedSeat {
    int seat = 0;
    int64_t money = 0, bet = 0;
    int act = 6;                // the game's number of the last action
    Bytes x18, x38, x49;        // seat+0x18..0x28, +0x38..0x48, +0x49..0x78
    std::vector<Bytes> hand;    // 16 bytes a stick or a die
    uint8_t byte(int offset) const { return offset < 0x28 ? x18.at(offset - 0x18) : offset < 0x48 ? x38.at(offset - 0x38) : x49.at(offset - 0x49); }
    uint32_t order() const { return x38.at(4) | x38.at(5) << 8 | x38.at(6) << 16 | static_cast<uint32_t>(x38.at(7)) << 24; }
    bool left() const { return !(x18.at(0) | x18.at(1) | x18.at(2) | x18.at(3)); }   // stood up: the game empties seat+0x18
};

struct Record {
    Game game = Game::Duo;                   // recorded() sets it for the whole log
    int line = 0;
    double time = 0;
    std::string phase, next;                 // the class name without its common part: SeotdaBet, CommonResult
    int actions = 0, turn = 0, winner = 0, first = 0, players = 0, accuser = 0;
    int64_t pot = 0, stake = 0, base = 0;    // table+0xB8, +0xC0, +0xD4
    int dealt = 0, deck = 0;
    float limit = 0, think = 0, clock = 0;   // +0xE4, +0xE8, +0xEC
    Bytes xF8, x150, dice;                   // table+0xF8..0x128, +0x150..0x158, dice +0x128..0x150
    int accused = -1, caught = -1;           // only while an accusation is judged
    std::vector<std::string> stash;          // the four seats' +0x60, 4 bytes, and +0x5D; not in the first logs
    std::vector<RecordedSeat> seats;         // only seats that somebody took

    explicit Record(const std::string& text) {
        for (const std::string& word : split(text, ' ')) {
            const size_t is = word.find('=');
            if (is == std::string::npos) throw std::runtime_error("bad word in a record: " + word);
            const std::string key = word.substr(0, is), value = word.substr(is + 1);
            if (key == "line") line = std::stoi(value);
            else if (key == "t") time = std::stod(value);
            else if (key == "ph") phase = value;
            else if (key == "next") next = value;
            else if (key == "sub") actions = std::stoi(value);
            else if (key == "pot") pot = std::stoll(value);
            else if (key == "bet") stake = std::stoll(value);
            else if (key == "turn") turn = std::stoi(value);
            else if (key == "win") winner = std::stoi(value);
            else if (key == "first") first = std::stoi(value);
            else if (key == "ante") base = std::stoll(value);
            else if (key == "d8") players = std::stoi(value);
            else if (key == "dc") accuser = std::stoi(value);
            else if (key == "e0") dealt = std::stoi(value);
            else if (key == "limit") limit = static_cast<float>(std::stod(value));
            else if (key == "clock") {
                think = static_cast<float>(std::stod(split(value, ',').at(0)));
                clock = static_cast<float>(std::stod(split(value, ',').at(1)));
            }
            else if (key == "f8") xF8 = unhex(value);
            else if (key == "deck") deck = std::stoi(value);
            else if (key == "b150") x150 = unhex(value);
            else if (key == "dice") dice = unhex(value);
            else if (key == "acc") {
                accused = std::stoi(split(value, ',').at(0));
                caught = std::stoi(split(value, ',').at(1));
            }
            else if (key == "hide") stash = split(value, ',');
            else if (key == "seat") {
                const std::vector<std::string> part = split(value, ':');
                RecordedSeat s;
                s.seat = std::stoi(part.at(0));
                s.money = std::stoll(part.at(1));
                s.bet = std::stoll(part.at(2));
                s.act = std::stoi(part.at(3));
                s.x18 = unhex(part.at(4));
                s.x38 = unhex(part.at(5));
                s.x49 = unhex(part.at(6));
                if (!part.at(7).empty())
                    for (const std::string& stick : split(part.at(7), ',')) s.hand.push_back(unhex(stick));
                seats.push_back(s);
            }
            else throw std::runtime_error("unknown word in a record: " + word);
        }
    }

    const RecordedSeat* at(int seat) const {
        for (const RecordedSeat& s : seats)
            if (s.seat == seat) return &s;
        return nullptr;
    }
};

// The folder with the recorded games, or null: such a test then calls SKIP("RG_ROUNDS is not set").
inline const char* rounds() { return std::getenv("RG_ROUNDS"); }

// All lines of one log. It is a log of one table, so the game is known from the first line (nobody has begun to play there yet).
inline std::vector<Record> recorded(const std::string& name) {
    std::ifstream file(std::string(rounds()) + "/" + name + ".txt");
    if (!file) throw std::runtime_error("no recorded game " + name + " in RG_ROUNDS");
    std::vector<Record> lines;
    for (std::string text; std::getline(file, text);) lines.emplace_back(text);
    if (lines.empty()) throw std::runtime_error("nothing recorded in " + name);
    const std::string phase = lines[0].phase;
    const Game game = phase.starts_with("Seotda") ? Game::Duo : phase.starts_with("JitgoTtaeng") ? Game::FiveCard : Game::Dice;
    for (Record& line : lines) line.game = game;
    return lines;
}

// ---- The table.

struct Reading {
    bool ok = false;
    TableView view{};
    CheatMarks marks{};
};

class FakeTable : public ClassNames {
public:
    explicit FakeTable(Game g) : game(g) {
        junk();
        put<uint32_t>(0x20, 0);                   // no actions listed
        for (int offset : {0xB8, 0xC0}) put<uint64_t>(offset, 0);
        turn(-1).first(-1).winner(-1).me(0).stakes(100, 100).canCheck(true).phaseTime(0).gameId(1).step(0).mark(false).swapped(-1);
        started(true).moves(0);
        put<int32_t>(0xD8, 1);                    // players
        put<int32_t>(0xDC, -1);                   // nobody accuses
        for (int i = 0; i < kSeats; ++i) {
            for (int offset : {0x10, 0x18, 0x38, 0x40, 0x60}) putSeat<uint32_t>(i, offset, 0);
            for (int offset : {0x1E, 0x1F, 0x20, 0x21, 0x5D}) putSeat<uint8_t>(i, offset, 0);
            for (int offset : {0x28, 0x30}) putSeat<int64_t>(i, offset, 0);
            putSeat<uint32_t>(i, 0x3C, ~0u).putSeat<uint8_t>(i, 0x48, 6).putSeat<const void*>(i, 0x08, hands_[i]);
        }
        phase(Phase::Ready);
        sit(0, 1500);
    }
    // The log has no table+0xA8 (Kliff's seat). He is the one with the order 0, and he sat in seat 0 in every log.
    explicit FakeTable(const Record& r) : FakeTable(r.game) {
        phase(r.phase);
        nextName_ = rtti(r.next);
        put<uint32_t>(0x20, static_cast<uint32_t>(r.actions));
        std::memset(actions_, 0, sizeof actions_);          // the log has their count only
        put<int64_t>(0xB8, r.pot);
        put<int64_t>(0xC0, r.stake);
        put<int32_t>(0xC8, r.turn);
        put<int32_t>(0xCC, r.winner);
        put<int32_t>(0xD0, r.first);
        put<uint32_t>(0xD4, static_cast<uint32_t>(r.base));
        put<int32_t>(0xD8, r.players);
        put<int32_t>(0xDC, r.accuser);
        put<int32_t>(0xE0, r.dealt);
        put<float>(0xE4, r.limit);
        put<float>(0xE8, r.think);
        put<float>(0xEC, r.clock);
        put<int32_t>(0x148, r.deck);
        copy(table_ + 0xF8, r.xF8);
        copy(table_ + 0x128, r.dice);
        copy(table_ + 0x150, r.x150);
        if (r.accused >= 0) {
            put<int32_t>(phase_, 0x28, r.accused);
            put<uint8_t>(phase_, 0x38, static_cast<uint8_t>(r.caught));
        }
        std::memset(seats_, 0, sizeof seats_);
        for (int i = 0; i < kSeats; ++i) {
            putSeat<uint32_t>(i, 0x3C, ~0u);
            putSeat<uint8_t>(i, 0x48, 6);
            if (static_cast<size_t>(i) < r.stash.size() && r.stash[i] != "-") {   // a stick can be hidden at an empty seat
                copy(seats_[i] + 0x60, unhex(r.stash[i].substr(0, 8)));
                putSeat<uint8_t>(i, 0x5D, static_cast<uint8_t>(std::stoi(r.stash[i].substr(9))));
            }
        }
        for (const RecordedSeat& s : r.seats) {
            uint8_t* seat = seats_[s.seat];
            copy(seat + 0x18, s.x18);
            put<int64_t>(seat, 0x28, s.bet);
            put<int64_t>(seat, 0x30, s.money);
            copy(seat + 0x38, s.x38);
            put<uint8_t>(seat, 0x48, static_cast<uint8_t>(s.act));
            copy(seat + 0x49, s.x49);
            for (size_t j = 0; j < s.hand.size(); ++j) copy(hands_[s.seat][j], s.hand[j]);
            put<uint32_t>(seat, 0x10, static_cast<uint32_t>(s.hand.size()));
            put<const void*>(seat, 0x08, s.hand.empty() ? nullptr : hands_[s.seat]);
            if (s.order() == 0) me(s.seat);
        }
    }
    FakeTable(const FakeTable&) = delete;                    // full of pointers to itself
    FakeTable& operator=(const FakeTable&) = delete;

    const Game game;
    const void* table() const { return table_; }
    Reading read() const {
        Reading r;
        r.ok = readTable(table_, *this, r.view, r.marks);
        return r;
    }

    // The table as a whole. phase() takes the class the game uses for it, and moves the next phase along.
    FakeTable& phase(Phase p) { return phase(nameOf(p)); }
    FakeTable& phase(const std::string& name) { phaseName_ = nextName_ = rtti(name); return *this; }
    FakeTable& step(int s) { return put<uint8_t>(game == Game::Duo ? 0x151 : game == Game::FiveCard ? 0x150 : 0x140, static_cast<uint8_t>(s)); }
    FakeTable& started(bool has) { return put<uint8_t>(0xFC, !has); }            // false: the phase is new, the rest still from the one before
    FakeTable& moves(int made) { return put<int32_t>(0xE0, made); }              // in this betting
    FakeTable& phaseTime(float seconds) { return put<float>(0xEC, seconds); }
    FakeTable& me(int seat) { return put<int32_t>(0xA8, seat); }
    FakeTable& turn(int seat) { return put<int32_t>(0xC8, seat); }
    FakeTable& winner(int seat) { return put<int32_t>(0xCC, seat); }
    FakeTable& first(int seat) { return put<int32_t>(0xD0, seat); }              // deals and moves first
    FakeTable& pot(int64_t copper) { return put<int64_t>(0xB8, copper); }
    FakeTable& stakes(int64_t ante, uint32_t base) { return put<int64_t>(0xC0, ante).put<uint32_t>(0xD4, base); }
    FakeTable& canCheck(bool can) { return put<uint8_t>(0x105, can); }
    FakeTable& gameId(uint16_t id) { put<uint16_t>(script_, 0x8, id); return *this; }
    FakeTable& actions(std::initializer_list<ListedAction> list) {
        uint32_t n = 0;
        for (const ListedAction& a : list) {
            put<uint32_t>(actions_[n], 0, a.action);
            put<uint8_t>(actions_[n++], 4, a.code);
        }
        return put<uint32_t>(0x20, n);
    }

    // The seats. Sitting down gives everybody his order again: Kliff 0, the others 1, 2, 3.
    FakeTable& sit(int seat, int64_t money, int mind = 0) {
        putSeat<uint32_t>(seat, 0x18, 0xA0100001u + static_cast<uint32_t>(seat));
        putSeat<uint32_t>(seat, 0x38, 0xB0100001u + static_cast<uint32_t>(seat));
        putSeat<int64_t>(seat, 0x30, money);
        putSeat<int32_t>(seat, 0x40, mind);
        return orders();
    }
    FakeTable& leave(int seat) {                             // what the game leaves of a player who stood up
        putSeat<uint32_t>(seat, 0x18, 0);
        putSeat<uint32_t>(seat, 0x3C, ~0u);
        putSeat<int64_t>(seat, 0x30, 0);
        return orders();
    }
    // Sticks and dice by their numbers; openAt: the one shown to everybody, -1: none (dice have no such byte in use).
    FakeTable& hand(int seat, std::initializer_list<uint8_t> cards, int openAt = 0) {
        int n = 0;
        for (uint8_t card : cards) {
            uint8_t* stick = hands_[seat][n];
            std::memset(stick, 0, 16);
            stick[1] = game != Game::Dice && n == openAt;
            if (game == Game::Duo) { stick[0] = card % 2; stick[2] = card / 2 + 1; stick[3] = !stick[0]; }
            else if (game == Game::FiveCard) { stick[0] = card % 2 == 0; stick[2] = card / 4 + 1; stick[3] = card % 4; }
            else stick[2] = card;
            ++n;
        }
        putSeat<const void*>(seat, 0x08, hands_[seat]);
        return putSeat<uint32_t>(seat, 0x10, static_cast<uint32_t>(n));
    }
    FakeTable& money(int seat, int64_t copper) { return putSeat<int64_t>(seat, 0x30, copper); }
    FakeTable& bet(int seat, int64_t copper, Move act) {     // his whole bet in this round and his last action
        constexpr uint8_t number[] = {5, 1, 0, 3, 2, 4, 6};  // Fold, Check, Call, Raise, Half, AllIn, NoMove in the game's numbers
        putSeat<int64_t>(seat, 0x28, copper).putSeat<uint8_t>(seat, 0x1E, act == Fold).putSeat<uint8_t>(seat, 0x20, act == AllIn);
        return putSeat<uint8_t>(seat, 0x48, number[act]);
    }
    FakeTable& folded(int seat, bool is = true) { return putSeat<uint8_t>(seat, 0x1E, is); }

    // Cheating. mark: the table's own flag. opens: this seat turns its hand over now, cheating or not. swapped: whose third die is false.
    FakeTable& mark(bool on) { return put<uint8_t>(0x102, on); }
    FakeTable& opens(int seat, bool cheats) {
        return turn(seat).mark(cheats).putSeat<uint8_t>(seat, 0x21, 1).putSeat<uint8_t>(seat, 0x5D, cheats);
    }
    FakeTable& swapped(int seat) { return game == Game::Dice ? put<int32_t>(0x144, seat) : *this; }

    // Any byte, for tests of a broken table.
    template <class T> FakeTable& put(int offset, T value) { put<T>(table_, offset, value); return *this; }
    template <class T> FakeTable& putSeat(int seat, int offset, T value) { put<T>(seats_[seat], offset, value); return *this; }
    FakeTable& noSeat(int seat) { array_[seat] = nullptr; return *this; }
    void renameTable(std::string name) { tableName_ = std::move(name); }

    std::string_view of(const void* object) const override {
        return object == table_ ? tableName_ : object == phase_ ? phaseName_ : object == next_ ? nextName_ : unknown_;
    }

private:
    template <class T> static void put(uint8_t* object, int offset, T value) { std::memcpy(object + offset, &value, sizeof value); }
    static void copy(uint8_t* to, const Bytes& bytes) { if (!bytes.empty()) std::memcpy(to, bytes.data(), bytes.size()); }

    void junk() {
        const auto fill = [](auto& part) { std::memset(&part, 0xCD, sizeof part); };
        fill(table_), fill(seats_), fill(hands_), fill(actions_), fill(script_), fill(phase_), fill(next_);
        for (int i = 0; i < kSeats; ++i) array_[i] = seats_[i];
        put<const void*>(0x18, actions_);
        put<const void*>(0x38, array_);
        put<uint32_t>(0x40, kSeats);
        put<const void*>(0x88, script_);
        put<const void*>(0x90, phase_);
        put<const void*>(0x98, next_);
        put<int32_t>(0xAC, kSeats);
        tableName_ = std::string(".?AVIScriptFunctions_MiniGameData_") +
                     (game == Game::Duo ? "CardSeotda" : game == Game::FiveCard ? "JitgoTtaeng" : "DiceCeeLo") + "@gameClientScript@pa@@";
    }
    static std::string rtti(const std::string& phase) { return ".?AVMiniGamePhaseData_" + phase + "@gameClientScript@pa@@"; }
    FakeTable& orders() {
        int32_t kliff = 0;
        uint32_t next = 1, taken = 0;
        std::memcpy(&kliff, table_ + 0xA8, sizeof kliff);
        for (int i = 0; i < kSeats; ++i) {
            std::memcpy(&taken, seats_[i] + 0x18, sizeof taken);
            if (taken) putSeat<uint32_t>(i, 0x3C, i == kliff ? 0 : next++);
        }
        return *this;
    }
    std::string nameOf(Phase p) const {
        const std::string own = game == Game::Duo ? "Seotda" : game == Game::FiveCard ? "JitgoTtaeng" : "CeeLo";
        const bool dice = game == Game::Dice;
        switch (p) {
            case Phase::Ready: return own + "Ready";
            case Phase::Deal: return own + "Deal";
            case Phase::Roll: return own + "RollDice";
            case Phase::Bet: return own + "Bet";
            case Phase::Open: return dice ? "CommonDiceOpen" : own + "Open";
            case Phase::Caught: return dice ? "CeeLoTryCatchFake" : "CommonTryCatchFake";
            case Phase::Result: return dice ? "CeeLoResult" : "CommonResult";
            case Phase::Regame: return own + "Regame";
            case Phase::GameEnd: return own + "GameEnd";
            case Phase::Other: break;
        }
        return "SomethingElse";
    }

    alignas(8) uint8_t table_[0x180];
    alignas(8) uint8_t seats_[kSeats][0x78];
    alignas(8) uint8_t hands_[kSeats][8][16];
    alignas(8) uint8_t actions_[16][8];
    alignas(8) uint8_t script_[0x10], phase_[0x40], next_[0x40];
    const void* array_[kSeats];
    std::string tableName_, phaseName_, nextName_;
    const std::string unknown_;
};

}  // namespace fake

namespace rg {

// Everything in a view as text: to compare two views, and to print them when a check fails.
inline std::string describe(const TableView& v) {
    std::string s = "game " + std::to_string(+static_cast<uint8_t>(v.game)) + " id " + std::to_string(v.gameId) + " phase " +
                    std::to_string(+static_cast<uint8_t>(v.phase)) + " time " + std::to_string(v.phaseTime) + " step " + std::to_string(v.step) +
                    " me " + std::to_string(v.me) + " turn " + std::to_string(v.turn) + " first " + std::to_string(v.first) + " winner " +
                    std::to_string(v.winner) + " check " + std::to_string(v.canCheck) + " fresh " + std::to_string(v.fresh) + " pot " + std::to_string(v.pot) + " ante " +
                    std::to_string(v.ante) + " base " + std::to_string(v.base) + " mine";
    for (int i = 0; i < v.mineCount; ++i) s += " " + std::to_string(v.mine[i]);
    for (const Seat& seat : v.seats) {
        s += seat.here ? "\n    seat" : "\n    empty";
        s += " money " + std::to_string(seat.money) + " bet " + std::to_string(seat.bet) + " act " + std::to_string(+seat.act) + " folded " +
             std::to_string(seat.folded) + " mind " + std::to_string(seat.mind) + " order " + std::to_string(seat.order) + " open";
        for (int i = 0; i < seat.openCount; ++i) s += " " + std::to_string(seat.open[i]);
    }
    return s;
}

}  // namespace rg
