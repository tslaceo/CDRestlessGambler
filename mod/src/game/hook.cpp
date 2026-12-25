#include "game/hook.h"

#include <MinHook.h>

#include <cstdint>

namespace rg {

const char* createHook(void* function, void* ours, void** original) {
    // Some mods hook a function with a breakpoint and wait for the exception at its address. MinHook copies the first instructions to
    // its own memory: the exception would come from there, and nobody would take it.
    if (*static_cast<const uint8_t*>(function) == 0xCC) return "another mod has set a breakpoint there, and no hook can stand on top of it";
    const MH_STATUS status = MH_CreateHook(function, ours, original);
    return status == MH_OK ? nullptr : MH_StatusToString(status);
}

}  // namespace rg
