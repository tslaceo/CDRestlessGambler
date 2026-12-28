#pragma once
// What the player has chosen in RestlessGambler.ini. Only its text is read here, see settings_file.h for the file.
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace rg {

struct KeyName {
    const char* written;    // by the player, in any letter case
    const char* game;       // in the game's key map
    bool another = false;   // one more name for a key that has one: it is not in the lists of the file
};
std::span<const KeyName> keyboardNames();
std::span<const KeyName> gamepadNames();

struct Settings {
    bool autoplay = true;                                 // false: autoplay is removed
    std::string key = "f", button = "padD";               // what turns it on and off, by the game's names
    std::string keyName = "F", buttonName = "DpadDown";   // and by the player's
    std::vector<std::string> notes;                       // what was not understood, lines for the journal
};

// Never fails: what is missing or cannot be used has its default. Only an Autoplay that is not understood means that it is removed.
Settings readSettings(std::string_view text);
std::string inForce(const Settings&);   // a line for the journal
std::string defaultSettingsText();      // the file as the mod writes it

}  // namespace rg
