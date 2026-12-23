#pragma once
// What everybody at the table can see. There is no field for hidden sticks or dice, so the advice cannot use them.
#include "rules/types.h"

namespace rg {

enum class Phase : uint8_t { Other, Ready, Deal, Roll, Bet, Open, Caught, Result, Regame, GameEnd };

struct Seat {
    bool here = false, folded = false;
    int64_t money = 0, bet = 0;
    Move act = NoMove;
    int mind = 0;
    uint32_t order = 0;
    uint8_t openCount = 0;
    std::array<uint8_t, 2> open{};   // only what everybody at the table can see
};

struct TableView {
    Game game;
    uint16_t gameId;
    Phase phase;
    float phaseTime;
    uint8_t step;
    int8_t me, turn, first, winner;   // winner: only in the phase Result, otherwise -1; the game itself knows him before the hands are open
    bool canCheck;
    bool fresh;   // nobody has moved yet in this betting
    int64_t pot, ante, base;
    std::array<Seat, kSeats> seats;
    uint8_t mineCount;
    std::array<uint8_t, 5> mine;
};

}  // namespace rg
