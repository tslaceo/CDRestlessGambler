#pragma once
// Writes a round to the journal as everybody at the table sees it: hands, moves, sums and the result, one line per event.
#include <array>
#include <cstdint>

#include "table/view.h"

namespace rg {

class Journal;

class RoundLog {
public:
    explicit RoundLog(Journal&);
    void see(const TableView&);   // every frame

private:
    void table(const TableView&);
    void begin(const TableView&);
    void replay(const TableView&);
    void hands(const TableView&);
    void moves(const TableView&);
    void accusation(const TableView&);
    void end(const TableView&);

    Journal& journal_;
    TableView last_{};
    bool seen_ = false;      // last_ is set
    int round_ = 0;
    bool playing_ = false;
    std::array<int64_t, kSeats> brought_{};   // each player's money before the round
    int8_t winner_ = -1;
    bool accused_ = false;   // somebody was accused in this round
    bool replays_ = false;   // a tie: the next deal goes on with the same pot
    bool saidMine_ = false;
    std::array<uint8_t, kSeats> saidOpen_{};   // how many open sticks or dice of each player are in the journal
};

}  // namespace rg
