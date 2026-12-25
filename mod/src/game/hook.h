#pragma once
// MinHook's MH_CreateHook, but not where it would crash the game.

namespace rg {

// Returns null if the hook can be enabled now, else the reason why not, for the journal.
const char* createHook(void* function, void* ours, void** original);

}  // namespace rg
