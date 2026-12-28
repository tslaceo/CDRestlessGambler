#pragma once
// The rows of the table's key guide: which key a row is, and the names the game uses for them.
#include <cstdint>
#include <string>
#include <string_view>

#include "rules/types.h"

namespace rg {

enum class Key : uint8_t { None, Check, Call, Raise, Half, AllIn, Fold, Start, Back, Accuse, Other };

struct Row {   // of the game: our own one, Autoplay, is not among them, see Screen::autoplayAction()
    Key key;
    bool off;   // grey, cannot be pressed
    void* widget;
    std::string action, label;
};

// The game's action name; "" for None and Other. Fold and Back share one name: Screen decides which of the two a row is.
inline const char* actionOf(Key key) {
    switch (key) {
        case Key::Check: return "CardMiniGameButtonRB";
        case Key::Call: return "CardMiniGameButtonA";
        case Key::Raise: return "CardMiniGameButtonY";
        case Key::Half: return "CardMiniGameButtonX";
        case Key::AllIn: return "CardMiniGameButtonRT";
        case Key::Fold:
        case Key::Back: return "CardMiniGameButtonB";
        case Key::Start: return "CardMiniGameButtonAPress";
        case Key::Accuse: return "CardMiniGameButtonYPress";
        case Key::None:
        case Key::Other: break;
    }
    return "";
}

// The key of a game action. Fold and Back share one action: it is Fold when the rows belong to a turn. Other for an unknown name.
inline Key keyOf(std::string_view action, bool turn) {
    if (action == actionOf(Key::Fold)) return turn ? Key::Fold : Key::Back;
    for (const Key key : {Key::Check, Key::Call, Key::Raise, Key::Half, Key::AllIn, Key::Start, Key::Accuse})
        if (action == actionOf(key)) return key;
    return Key::Other;
}

// NoMove for a key that is not a move.
inline Move moveOf(Key key) {
    switch (key) {
        case Key::Fold: return Fold;
        case Key::Check: return Check;
        case Key::Call: return Call;
        case Key::Raise: return Raise;
        case Key::Half: return Half;
        case Key::AllIn: return AllIn;
        default: return NoMove;
    }
}

// Key::None for NoMove.
inline Key keyOf(Move move) {
    switch (move) {
        case Fold: return Key::Fold;
        case Check: return Key::Check;
        case Call: return Key::Call;
        case Raise: return Key::Raise;
        case Half: return Key::Half;
        case AllIn: return Key::AllIn;
        case NoMove: break;
    }
    return Key::None;
}

}  // namespace rg
