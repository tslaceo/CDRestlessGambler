#pragma once
// How resolve() finds each place in the exe. For tools/check_exe.cpp and the tests: the mod itself needs only addresses.h.
#include <array>
#include <cstdint>
#include <span>
#include <vector>

#include "game/addresses.h"

namespace rg {

struct Rule {
    Site site;
    const char* code;     // the function's first bytes; or, with a target, other code that leads to the function by @@
    const char* target;   // the function's first bytes then: what lies there has to look like this, else it is no match
};
std::span<const Rule> rules();   // one for each site, in the order of Site

// Code of the game that reads the same fields as the mod. It is never called or hooked: when it is gone, the fields may have
// moved, and the mod would read something else there.
struct Guard {
    const char* name;     // for the log
    uint8_t games;        // bit per Game: which need these fields
    const char* code;
};
std::span<const Guard> guards();

struct Place {
    uint32_t rva = 0;     // of the first match
    size_t matches = 0;   // only 1 is good
};
// The sites; with a second argument also the guards, in the order of guards().
std::array<Place, static_cast<size_t>(Site::Count)> locate(const Image&, std::vector<Place>* guards = nullptr);

}  // namespace rg
