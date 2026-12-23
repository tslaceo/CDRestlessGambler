#pragma once
// The chance to take the pot at showdown, before it is rounded to a percent. Only worlds.cpp and master.cpp need it.
#include "advice/worlds.h"

namespace rg {

struct Chance {
    double share = 0;    // a tie is a share of the pot
    bool known = true;   // there is no doubt: all the worlds there are agree, or nobody is left to compare hands with
};
Chance chanceOf(Game, std::span<const World>, SeatMask alive, int seat);
int percentOf(Chance);   // 0 and 100 only when the outcome is known

}  // namespace rg
