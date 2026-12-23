#pragma once
// One frame of play without the game: the table and the rows go in, the light and the key to press come out.
#include <array>
#include <cstdint>
#include <span>

#include "advice/round.h"
#include "keys.h"
#include "round_log.h"
#include "table/cheat.h"
#include "table/reader.h"
#include "table/view.h"

namespace rg {

class Autoplay;
class Journal;
class Screen;

class Player {
public:
    Player(Screen&, Autoplay&, Journal&);   // one for each table
    // The actions are those the table takes right now, and every row that is not grey has to be among them. None: nothing can be
    // pressed in this frame, whatever rows there are. The key that comes back has to be pressed.
    Key frame(const TableView&, const CheatMarks&, std::span<const ListedAction>, uint64_t now);
    void accused();   // Accuse was pressed, by autoplay or by the player

private:
    // All that can change during Kliff's turn and matters for the advice. What happens between his turns comes with Round's notes.
    struct Picture {
        uint8_t offered = 0;   // bit per Move
        uint8_t mineCount = 0;
        std::array<uint8_t, kSeats> openCount{};
        std::array<std::array<uint8_t, 2>, kSeats> open{};
        bool operator==(const Picture&) const = default;
    };

    void follow(const TableView&);
    Move advise(const TableView&, uint8_t offered);
    void tellImpossible(const TableView&, const Round::Note&);
    void tellRows(bool ownCheat);
    void tellCheat(int seat, bool offered);

    Screen& screen_;
    Autoplay& autoplay_;
    Journal& journal_;
    RoundLog log_;               // tells the journal what happens at the table
    Round round_;                // knows the same for the advice
    bool advised_ = false;       // the next two are of this turn
    Picture picture_;            // what the advice was worked out from
    Advice advice_;
    unsigned toldStamp_ = 0;     // the rows that are in the journal
    int toldCheat_ = -1;         // the seat that cheats, as the journal has it
    bool toldOffered_ = false;
    int accused_ = -1;           // the seat that has just been accused; its sign stays until the game judges
};

}  // namespace rg
