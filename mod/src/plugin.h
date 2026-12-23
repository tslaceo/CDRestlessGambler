#pragma once
// Starts and stops the whole mod inside the game: finds the addresses, sets the hooks, opens the journal.
#include <string>

namespace rg {

bool startPlugin(const std::wstring& journalDir);
void stopPlugin();

}  // namespace rg
