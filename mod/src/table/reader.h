#pragma once
// Turns the game's table in memory into a TableView; opponents' hidden sticks and dice are never read.
#include <cstdint>
#include <string_view>
#include <vector>

#include "rules/bets.h"
#include "table/cheat.h"
#include "table/view.h"

namespace rg {

struct ListedAction {
    uint32_t action;
    uint8_t code;
};

struct ClassNames {
    virtual ~ClassNames() = default;
    virtual std::string_view of(const void* object) const = 0;   // RTTI name
};

bool readTable(const void* table, const ClassNames&, TableView&, CheatMarks&);   // false: not one of our three games
std::vector<ListedAction> listed(const void* table);                             // table+0x18, count +0x20

// Five-Card: the sticks the game hands to its screen (0x8D6590). Pass a stick on only in the phase Bet, and clear() at every new
// deal, after a tie too: the opening shows whole hands through the same function, and so does an animation (0x1541F20), at any
// time and those of players who folded too. A hand shown whole is told by its second stick, which follows the first at once.
class ShownSticks {
public:
    void clear();
    void show(uint32_t order, uint32_t index, const uint8_t* stick);
    void fill(TableView&) const;

private:
    std::array<uint8_t, kSeats> card_{};    // by the player's order at the table (Kliff is 0): the stick
    std::array<bool, kSeats> known_{};
    uint32_t new_ = 0;                      // whose stick the last call brought; 0: nobody's
};

// Whether the second look, however late, is at a round that was going on at the first one: the same players, nobody has got or brought
// money, and no bet has become smaller. A finished round and a new sitting do not pass: there the pot is empty.
bool sameRound(const TableView& before, const TableView& now);

Bets betsOf(const TableView&);

}  // namespace rg
