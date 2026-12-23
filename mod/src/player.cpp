#include "player.h"

#include <algorithm>

#include "autoplay.h"
#include "journal.h"
#include "screen.h"
#include "table/codes.h"
#include "words.h"

namespace rg {

namespace {

bool lists(std::span<const ListedAction> actions, uint8_t code) {
    return std::ranges::find(actions, code, &ListedAction::code) != actions.end();
}

// The moves whose rows can be pressed, a bit for each.
uint8_t movesOf(std::span<const Row> rows) {
    uint8_t moves = 0;
    for (const Row& row : rows)
        if (const Move move = moveOf(row.key); move != NoMove && !row.off) moves |= static_cast<uint8_t>(1 << move);
    return moves;
}

std::string betsText(const TableView& table, const Bets& bets) {
    std::string text = "pot " + moneyText(bets.pot) + ", stake " + moneyText(bets.ante);
    if (bets.ante != bets.base) text += ", at first " + moneyText(bets.base);
    text += bets.canCheck ? ", Check is possible" : ", no Check";
    if (bets.fresh) text += ", nobody has moved";
    for (int i = 0; i < kSeats; ++i) {
        if (!table.seats[i].here && !bets.bet[i]) continue;
        text += "; " + seatText(table, i) + ": bet " + moneyText(bets.bet[i]) + ", has " + moneyText(bets.money[i]) + ", " + nameOf(bets.act[i]);
        if (bets.out >> i & 1 && bets.act[i] != Fold) text += ", out";
    }
    return text;
}

}  // namespace

Player::Player(Screen& screen, Autoplay& autoplay, Journal& journal)
    : screen_(screen), autoplay_(autoplay), journal_(journal), log_(journal), toldStamp_(screen.stamp() - 1) {}   // the first rows are there already

Key Player::frame(const TableView& table, const CheatMarks& marks, std::span<const ListedAction> actions, uint64_t now) {
    screen_.frame(now);
    log_.see(table);
    follow(table);
    tellRows(lists(actions, kOwnCheatCode));

    const int cheat = accusable(table, marks);
    const bool offered = lists(actions, kAccuseCode);
    const bool accuse = cheat >= 0 && offered;
    tellCheat(cheat, offered);

    // The turn is Kliff's some seconds before his rows come, and stays his after the last move of a betting: the rows tell when he decides.
    const std::span<const Row> rows = actions.empty() ? std::span<const Row>() : std::span<const Row>(screen_.rows());
    const bool turn = table.phase == Phase::Bet && table.turn == table.me;
    if (!turn) advised_ = false;
    const uint8_t moves = turn ? movesOf(rows) : 0;
    const Move advice = moves ? advise(table, moves) : NoMove;

    if (accuse) screen_.light(Key::Accuse, -1);
    else if (advice != NoMove) screen_.light(keyOf(advice), advice_.percent);
    else if (!advised_ || !screen_.rows().empty()) screen_.dark();   // rows that are away for a moment bring their light back with them

    const Key key = autoplay_.step({now, &table, rows, screen_.stamp(), screen_.since(), accuse, advice, advice_.percent});
    screen_.setAutoplay(autoplay_.on());
    return key;
}

// Round and RoundLog see the same moves. RoundLog tells them; of Round's notes only the one that it alone can make is told.
void Player::follow(const TableView& table) {
    round_.see(table);
    for (const Round::Note& note : round_.takeNotes()) {
        advised_ = false;
        if (note.kind == Round::Note::Impossible) tellImpossible(table, note);
    }
}

// The move to light. Worked out once in a turn, and again only for another picture: it takes up to a millisecond.
Move Player::advise(const TableView& table, uint8_t offered) {
    Picture now{.offered = offered, .mineCount = table.mineCount};
    for (int i = 0; i < kSeats; ++i) {
        now.openCount[i] = table.seats[i].openCount;
        now.open[i] = table.seats[i].open;
    }
    if (advised_ && now == picture_) return advice_.move;
    advised_ = true;
    picture_ = now;
    advice_ = round_.advise(offered);
    if (advice_.move != NoMove) journal_.line("Advice: %s, %d%%", nameOf(advice_.move), advice_.percent);
    else journal_.line("No advice for this turn%s", table.mineCount ? "" : ": Kliff's hand is not known");
    return advice_.move;
}

// Either the rules of the bets are wrong or something was not seen. The hands and the moves before are in the journal already.
void Player::tellImpossible(const TableView& table, const Round::Note& note) {
    journal_.line("Impossible: %s with skill %d: %s, puts %s. It fits none of %zu cases. The bets before: %s", seatText(table, note.seat).c_str(),
                  round_.minds()[note.seat], nameOf(note.shown.move), moneyText(note.shown.put).c_str(), round_.worlds().size(),
                  betsText(table, note.before).c_str());
}

// Accusing and Kliff's own cheating are on one key.
void Player::tellRows(bool ownCheat) {
    if (screen_.stamp() == toldStamp_) return;
    toldStamp_ = screen_.stamp();
    std::string keys;
    for (const Row& row : screen_.rows()) {
        const std::string name = row.key == Key::Other ? row.action : row.key == Key::Accuse && ownCheat ? "Change Dice or Hide Hand" : nameOf(row.key);
        keys += (keys.empty() ? "" : ", ") + name + (row.off ? " (grey)" : "");
    }
    if (!keys.empty()) journal_.line("Keys: %s", keys.c_str());
}

void Player::accused() { accused_ = toldCheat_; }

void Player::tellCheat(int seat, bool offered) {
    if (seat != accused_) accused_ = -1;
    else if (seat >= 0) return;   // the row goes because it was pressed: that is no news
    if (seat == toldCheat_ && (offered == toldOffered_ || seat < 0)) return;
    if (seat < 0) journal_.line("The sign of cheating is gone");
    else journal_.line("Seat %d cheats, %s", seat, offered ? "Accuse is lit" : "but the game does not offer Accuse now");
    toldCheat_ = seat;
    toldOffered_ = offered;
}

}  // namespace rg
