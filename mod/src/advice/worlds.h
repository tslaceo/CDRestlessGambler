#pragma once
// Worlds: the hidden hands that fit what is seen, with weights, and the chance to take the pot over them.
#include <span>
#include <vector>

#include "rules/hands.h"

namespace rg {

struct World {
    double weight = 1;
    Hands hands;
    bool sampled = false;   // one of a random sample, not of all the worlds there are
};

struct Seen {
    Game game;
    SeatMask alive;   // everybody who was dealt in this round, also who has folded since: his open sticks are not back in the deck
    int8_t me;
    uint8_t mineCount;
    std::array<uint8_t, 5> mine;
    bool dealtOrder;   // Five-Card: mine is in the order it was dealt
    std::array<uint8_t, kSeats> openCount;
    std::array<std::array<uint8_t, 2>, kSeats> open;
};

std::vector<World> buildWorlds(const Seen&, Rng&);                      // none if nothing is dealt yet or the input makes no sense
int percent(Game, std::span<const World>, SeatMask alive, int seat);   // alive: who has not folded

}  // namespace rg
