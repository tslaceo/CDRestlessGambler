#pragma once
// The rules of the three games: what a hand is worth and who wins the pot.
#include "rules/types.h"

namespace rg {

// Sticks: Duo (number-1)*2 + red, Five-Card (number-1)*4 + which of the four. Dice: 1..6.
Hand duoHand(uint8_t a, uint8_t b);
Hand fiveHand(const std::array<uint8_t, 5>& dealt);   // rank: best split; blind: first three as dealt
Hand diceHand(uint8_t a, uint8_t b, uint8_t c);       // rank 0: no combination
uint8_t bestThirdDie(uint8_t a, uint8_t b);
bool counts(Game, const Hand& own, const Hand& other);   // does the opponent holding own believe other is beaten
SeatMask winners(Game, const Hands&, SeatMask alive);    // several bits: replay for the pot

}  // namespace rg
