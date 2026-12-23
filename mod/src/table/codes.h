#pragma once
// What a press means to the table: the codes in its list of actions. Only these two have to be known.
// Both sit on the same key and look alike: the row's label is in the game's language.
#include <cstdint>

namespace rg {

constexpr uint8_t kAccuseCode = 0xB;
constexpr uint8_t kOwnCheatCode = 0xA;   // Kliff's own cheating, "Change Dice" and "Hide Hand": never pressed and never lit

}  // namespace rg
