#include "table/cheat.h"

namespace rg {

// A false accusation costs all the money on the table, so every condition here has to hold at once.
int accusable(const TableView& table, const CheatMarks& marks) {
    int seat = -1;
    if (table.game == Game::Dice) {
        // Step 4: he looks under the cup, after the swap. The mark is on for this whole step.
        if (table.phase == Phase::Roll && table.step == 4 && marks.dice == table.turn) seat = marks.dice;
    } else if (table.phase == Phase::Deal) {
        // The dealer decides at step 2 and deals at step 3. At the other steps the mark can be a leftover.
        if (marks.table && (table.step == 2 || table.step == 3)) seat = table.first;
    } else if (table.phase == Phase::Open && table.turn >= 0 && table.turn < kSeats) {
        // The game sets both marks together for the one who opens. The table's alone can be from the seat before,
        // the seat's alone from an older round.
        if (marks.table && marks.seat[table.turn]) seat = table.turn;
    }
    if (seat < 0 || seat >= kSeats || seat == table.me) return -1;
    return table.seats[seat].here && !table.seats[seat].folded ? seat : -1;
}

}  // namespace rg
