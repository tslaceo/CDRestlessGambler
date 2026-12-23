#include "words.h"

#include <cstdio>

namespace rg {

const char* nameOf(Game game) {
    switch (game) {
        case Game::Duo: return "Duo";
        case Game::FiveCard: return "Five-Card";
        case Game::Dice: return "Banker's Dice";
    }
    return "?";
}

const char* nameOf(Phase phase) {
    switch (phase) {
        case Phase::Other: return "another phase";
        case Phase::Ready: return "between rounds";
        case Phase::Deal: return "the deal";
        case Phase::Roll: return "the throws";
        case Phase::Bet: return "the bets";
        case Phase::Open: return "the opening";
        case Phase::Caught: return "an accusation";
        case Phase::Result: return "the result";
        case Phase::Regame: return "a replay";
        case Phase::GameEnd: return "the end of the game";
    }
    return "?";
}

const char* nameOf(Move move) { return move == NoMove ? "no move" : nameOf(keyOf(move)); }

const char* nameOf(Key key) {
    switch (key) {
        case Key::None: return "nothing";
        case Key::Check: return "Check";
        case Key::Call: return "Call";
        case Key::Raise: return "Raise";
        case Key::Half: return "Half-Pot";
        case Key::AllIn: return "All-in";
        case Key::Fold: return "Fold";
        case Key::Start: return "Start";
        case Key::Back: return "Back";
        case Key::Accuse: return "Accuse";
        case Key::Autoplay: return "Autoplay";
        case Key::Other: return "another key";
    }
    return "?";
}

std::string moneyText(int64_t copper) {
    const bool minus = copper < 0;
    const uint64_t size = minus ? 0 - static_cast<uint64_t>(copper) : static_cast<uint64_t>(copper);
    char text[32];
    std::snprintf(text, sizeof text, "%s%llu.%02llu", minus ? "-" : "", size / 100, size % 100);
    return text;
}

// The numbers of the sticks are explained in rules/hands.h. Five-Card has two red and two yellow ones of each number.
std::string cardsText(Game game, std::span<const uint8_t> cards) {
    std::string all;
    for (const uint8_t card : cards) {
        if (!all.empty()) all += game == Game::Dice ? " " : ", ";
        if (game == Game::Duo) all += (card % 2 ? "red " : "yellow ") + std::to_string(card / 2 + 1);
        else if (game == Game::FiveCard) all += (card % 2 ? "yellow " : "red ") + std::to_string(card / 4 + 1);
        else all += std::to_string(card);
    }
    return all;
}

std::string seatText(const TableView& table, int seat) { return seat == table.me ? "Kliff" : "seat " + std::to_string(seat); }

}  // namespace rg
