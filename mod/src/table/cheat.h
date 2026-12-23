#pragma once
// Signs that an opponent is cheating, and whether he can be caught right now. Kept apart from TableView: the advice does not get them.
#include "table/view.h"

namespace rg {

struct CheatMarks {
    bool table = false;
    std::array<bool, kSeats> seat{};
    int8_t dice = -1;
};

int accusable(const TableView&, const CheatMarks&);   // seat that can be caught now, or -1

}  // namespace rg
