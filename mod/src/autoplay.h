#pragma once
// Autoplay: decides when to press which key, and when to give the control back to the player.
#include <array>
#include <cstdint>
#include <span>

#include "keys.h"
#include "table/view.h"

namespace rg {

struct Moment {
    uint64_t now;   // milliseconds
    const TableView* table;
    std::span<const Row> rows;
    unsigned stamp;   // Screen::stamp() and since()
    uint64_t since;
    bool accuse;   // an opponent can be caught right now
    Move advice;   // the lit row, and its number
    int percent;
};

class Autoplay {
public:
    bool on() const;
    const char* reason() const;   // why it went off, for the journal
    void toggle(uint64_t now);    // a second press within 400 ms is the same press
    void playerPressed(Key);
    void tableGone();
    Key step(const Moment&);      // every frame, also when off; the key to press now, or Key::None. The caller must press it.

private:
    struct Look {   // what tells that the table took the press
        Phase phase = Phase::Other;
        int8_t turn = -1;
        std::array<int64_t, kSeats> bet{};
        std::array<Move, kSeats> act{};
        bool operator==(const Look&) const = default;
    };
    static Look lookAt(const TableView&);
    void turnOff(const char* why);
    Key press(Key, const Moment&);

    bool on_ = false;
    const char* reason_ = "";
    bool toggled_ = false;        // toggledAt_ is set
    uint64_t toggledAt_ = 0;
    bool accusing_ = false;       // the sign of cheating is there, since accuseSince_
    uint64_t accuseSince_ = 0;
    Move advice_ = NoMove;        // what is lit, since litSince_
    int percent_ = 0;
    uint64_t litSince_ = 0;
    bool waiting_ = false;        // pressed, and the table has not changed yet
    uint64_t waitUntil_ = 0;
    Look before_;                 // the table at the moment of the press
    bool pressed_ = false;        // pressedStamp_ is set
    unsigned pressedStamp_ = 0;   // the rows of the last press: never pressed again
};

}  // namespace rg
