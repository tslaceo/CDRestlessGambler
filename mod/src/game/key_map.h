#pragma once
// Our own action in the game's map of keys, ui/inputmap_common.xml. The game then draws its key in our row and tells the table when it is
// pressed, on the keyboard and on every gamepad.
#include <string>
#include <string_view>

namespace rg {

inline constexpr const char* kOwnAction = "RestlessGamblerAutoplay";
inline constexpr const char* kHatAction = "CardMiniGamePressLT";   // the game's own on S / L2, for Deceiver's Fedora

// Looks only at the beginning, up to the zero at the end: the game reads hundreds of other files with the same function.
bool isKeyMap(const char* text);

struct KeyMap {
    std::string text;                             // empty: leave the map alone
    const char* why = nullptr;                    // then: the reason
    bool otherKey = false, otherButton = false;   // the chosen one has another action at the tables: the default stands in its place
};
// The map with our action in the group of the card tables, which the dice have too. The keys by the game's names: "f", "padD".
KeyMap withOwnAction(std::string_view map, std::string_view key, std::string_view button);

}  // namespace rg
