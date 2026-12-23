#include "round_log.h"

#include <algorithm>

#include "journal.h"
#include "table/reader.h"
#include "words.h"

namespace rg {

namespace {

bool nobodyBets(const TableView& table) {
    return std::ranges::all_of(table.seats, [](const Seat& seat) { return seat.bet == 0; });
}
bool dealing(Phase phase) { return phase == Phase::Deal || phase == Phase::Roll; }
bool roundPhase(Phase phase) {
    return dealing(phase) || phase == Phase::Bet || phase == Phase::Open || phase == Phase::Caught || phase == Phase::Regame;
}

void add(std::string& list, const std::string& item) { list += (list.empty() ? "" : ", ") + item; }

}  // namespace

RoundLog::RoundLog(Journal& journal) : journal_(journal) {}

void RoundLog::see(const TableView& view) {
    if (!seen_) table(view);
    // The first look at the bets may come after the first moves.
    const bool moved = seen_ && (last_.phase == Phase::Bet || (last_.pot > 0 && sameRound(last_, view)));
    if (!playing_ && roundPhase(view.phase) && !nobodyBets(view)) begin(view);
    if (playing_) {
        if (view.phase == Phase::Regame) replays_ = true;
        else if (replays_) replay(view);   // whatever comes next: nobody has seen a tie with sticks yet
        if (view.phase == Phase::Bet || view.phase == Phase::Open) hands(view);
        if (moved) moves(view);
        if (view.phase == Phase::Caught) accusation(view);
        if (view.winner >= 0) winner_ = view.winner;
        if (view.pot == 0 && nobodyBets(view)) end(view);
    }
    last_ = view;
    seen_ = true;
}

void RoundLog::table(const TableView& view) {
    std::string others;
    for (int i = 0; i < kSeats; ++i) {
        const Seat& seat = view.seats[i];
        if (seat.here && i != view.me) others += "; " + seatText(view, i) + ": " + moneyText(seat.money) + ", skill " + std::to_string(seat.mind);
    }
    journal_.line("Table: %s, game %04x, stake %s. Kliff sits in seat %d with %s%s", nameOf(view.game), view.gameId, moneyText(view.base).c_str(),
                  view.me, moneyText(view.seats[view.me].money).c_str(), others.c_str());
}

void RoundLog::begin(const TableView& view) {
    playing_ = true;
    ++round_;
    winner_ = -1;
    accused_ = replays_ = saidMine_ = false;
    saidOpen_ = {};
    std::string bets;
    for (int i = 0; i < kSeats; ++i) {
        const Seat& seat = view.seats[i];
        brought_[i] = seat.money + seat.bet;
        if (seat.bet) add(bets, seatText(view, i) + " " + moneyText(seat.bet));
    }
    const std::string late = seen_ || dealing(view.phase) ? "" : ", seen from " + std::string(nameOf(view.phase)) + " on";
    journal_.line("Round %d%s: pot %s, first %s. Bets: %s", round_, late.c_str(), moneyText(view.pot).c_str(),
                  view.first < 0 ? "nobody" : seatText(view, view.first).c_str(), bets.c_str());
}

void RoundLog::replay(const TableView& view) {
    replays_ = false;
    saidOpen_ = {};
    std::string who;
    for (int i = 0; i < kSeats; ++i) {
        const Seat& seat = view.seats[i];
        if (seat.here && !seat.folded) add(who, seatText(view, i));
        else saidOpen_[i] = static_cast<uint8_t>(seat.open.size());   // he only watches, and his hand is an old one
    }
    saidMine_ = saidOpen_[view.me] != 0;
    journal_.line("A tie: %s play again. Pot %s, stake %s", who.c_str(), moneyText(view.pot).c_str(), moneyText(view.ante).c_str());
}

// Told once for each deal. Kliff's hand in Five-Card is in the order it was dealt: the game sorts it only later.
void RoundLog::hands(const TableView& view) {
    if (!saidMine_ && view.mineCount) {
        journal_.line("Kliff's hand: %s", cardsText(view.game, {view.mine.data(), view.mineCount}).c_str());
        saidMine_ = true;
    }
    for (int i = 0; i < kSeats; ++i) {
        const Seat& seat = view.seats[i];
        if (i == view.me || !seat.here || seat.openCount <= saidOpen_[i]) continue;
        journal_.line("%s shows %s", seatText(view, i).c_str(), cardsText(view.game, {seat.open.data(), seat.openCount}).c_str());
        saidOpen_[i] = seat.openCount;
    }
}

void RoundLog::moves(const TableView& view) {
    const int first = std::max<int>(last_.phase == Phase::Bet ? last_.turn : view.first, 0);
    for (int n = 0; n < kSeats; ++n) {   // a slow frame may bring several, in the order of the turns
        const int i = (first + n) % kSeats;
        const Seat &now = view.seats[i], &before = last_.seats[i];
        if (!now.here || now.act == NoMove || (now.act == before.act && now.bet == before.bet)) continue;
        const int64_t put = now.bet - before.bet;
        journal_.line("%s: %s%s. Pot %s", seatText(view, i).c_str(), nameOf(now.act), put ? (", puts " + moneyText(put)).c_str() : "",
                      moneyText(view.pot).c_str());
    }
}

void RoundLog::accusation(const TableView& view) {
    if (!accused_) journal_.line("Accused: the game judges");
    accused_ = true;
    if (last_.phase != Phase::Caught) return;
    for (int i = 0; i < kSeats; ++i)
        if (last_.seats[i].money > 0 && view.seats[i].money == 0)
            journal_.line("%s has lost the money on the table: %s", seatText(view, i).c_str(), moneyText(last_.seats[i].money).c_str());
}

void RoundLog::end(const TableView& view) {
    playing_ = false;
    std::string result;
    for (int i = 0; i < kSeats; ++i) {
        const Seat& seat = view.seats[i];
        if (!seat.here && !brought_[i]) continue;
        const int64_t won = (seat.here ? seat.money : 0) - brought_[i];
        add(result, seatText(view, i) + " " + (seat.here ? moneyText(seat.money) : "left") + " (" + (won < 0 ? "" : "+") + moneyText(won) + ")");
    }
    const std::string how = accused_ ? " after an accusation" : winner_ < 0 ? ": nobody wins" : ": " + seatText(view, winner_) + " wins";
    journal_.line("Round %d is over%s. %s", round_, how.c_str(), result.c_str());
}

}  // namespace rg
