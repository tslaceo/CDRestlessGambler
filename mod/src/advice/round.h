#pragma once
// Watches a round from its first frame, keeps the worlds and their weights up to date, and gives the advice.
#include <span>
#include <vector>

#include "advice/master.h"
#include "advice/worlds.h"
#include "rules/bets.h"
#include "table/view.h"

namespace rg {

class Round {
public:
    void see(const TableView&);   // every frame, any phase
    bool ready() const;
    std::span<const World> worlds() const;
    const Bets& bets() const;
    const std::array<int, kSeats>& minds() const;
    Advice advise(uint8_t allowedMoves);   // bit per Move; the seed comes from the table's visible state

    struct Note {
        enum Kind : uint8_t { Dealt, Moved, Impossible, Replay, Ended } kind;
        int seat;   // who moved; who took the pot, if the table says so; otherwise -1
        Shown shown;
        Bets before{};   // Impossible: the bets he made this move in
    };
    std::vector<Note> takeNotes();

private:
    enum class Stage : uint8_t { None, Betting, Showdown, Replay };   // Showdown: the bets are over, the pot is still there
    struct Step {                                                     // an opponent's move
        Bets before;
        int seat;
        Shown shown;
        bool impossible = false;
    };

    void begin(const TableView&, bool sawTheDeal);
    bool isAnotherRound(const TableView&) const;
    bool learn(const TableView&);
    void build();
    void follow(const TableView&);
    void weigh(Step&);
    void note(Note::Kind, int seat, Shown = {}, const Bets& before = {});

    TableView last_{};
    bool started_ = false;            // last_ is a real view
    Stage stage_ = Stage::None;
    bool begun_ = false;              // the table's flags are of this betting, not of the one before
    Seen seen_{};                     // what is known of the hands: alive is who was dealt one, mine is in the order of the deal
    Bets bets_;
    std::array<int, kSeats> minds_{};
    std::vector<Step> steps_;         // since the bets began; the weights are worked out again from them when a stick is shown late
    std::vector<World> worlds_;
    std::vector<double> weights_;     // scratch, kept so that a move needs no memory
    std::vector<Note> notes_;
};

}  // namespace rg
