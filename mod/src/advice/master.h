#pragma once
// Picks the move: plays the round out in the likely worlds and takes the move with the best average result.
#include <span>

#include "advice/worlds.h"
#include "rules/bets.h"

namespace rg {

struct Advice {
    Move move = NoMove;
    int percent = 0;
    Chances value{};
};

// allowedMoves: bit per Move.
Advice choose(Game, const Bets&, std::span<const World>, const std::array<int, kSeats>& minds, uint8_t allowedMoves, int seat, Rng&);

}  // namespace rg
