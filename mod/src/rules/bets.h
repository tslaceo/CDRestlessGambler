#pragma once
// Betting: the state of a round's bets, what a move does to it, and how the game's opponents decide.
#include "rules/types.h"

namespace rg {

// All money is in copper (100 = 1.00). An empty seat is out with no money.
struct Bets {
    int64_t pot = 0;
    std::array<int64_t, kSeats> bet{}, money{};
    std::array<Move, kSeats> act{NoMove, NoMove, NoMove, NoMove};
    SeatMask out = 0;
    int64_t ante = 0, base = 0;   // ante: table+0xC0, grows after a replay; base: table+0xD4, does not
    bool canCheck = true, done = false;
    bool fresh = true;            // nobody has moved yet in this betting (table+0xE0 is 0); a replay starts a new one
    int8_t turn = 0;
};

int64_t need(const Bets&, int seat);
Bets apply(const Bets&, int seat, Move);
bool over(const Bets&);
Chances decide(Game, const Bets&, int seat, const Hands&, int mind);

struct Shown {
    Move move = NoMove;
    int64_t put = 0;
    bool operator==(const Shown&) const = default;
};
Shown shown(const Bets&, int seat, Move decision);   // what the table will record for this decision
double likelihood(Game, const Bets&, int seat, const Hands&, int mind, Shown seen);
int64_t profit(const Bets&, int winner, int seat);          // of a seat when the winner takes the pot alone
double payoff(Game, const Bets&, const Hands&, int seat);   // profit against the money before the round; a tie is
                                                           // the average of each tied player winning alone

}  // namespace rg
