#pragma once
// MinHook's MH_CreateHook, but not where it would crash the game, and a hook that takes only some of the calls.
#include <optional>

namespace rg {

// Returns null if the hook can be enabled now, else the reason why not, for the journal.
const char* createHook(void* function, void* ours, void** original);

// `take` does all the work of a call and returns its result, or changes nothing and returns nullopt. Then the call goes on to `next` as
// if we were not there: by a jump, so that `next` returns to the game itself. Another mod's hook may look at that address, and do
// nothing when it is ours.
template <auto take, auto* next, class R, class... Args>
R takeOrPass(Args... args) {
    if (const std::optional<R> result = take(args...)) return *result;
    [[clang::musttail]] return (*next)(args...);
}

}  // namespace rg
