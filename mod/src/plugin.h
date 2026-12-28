#pragma once
// Starts and stops the whole mod inside the game: opens the journal, reads the settings, finds the addresses, sets the hooks.
#include <string>

namespace rg {

bool startPlugin(const std::wstring& dir);   // for the journal and the settings
void stopPlugin();

}  // namespace rg
