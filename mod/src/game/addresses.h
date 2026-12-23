#pragma once
// Finds the game's functions by byte patterns, so that a game update turns the mod off instead of crashing the game.
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "game/image.h"

namespace rg {

enum class Site : uint8_t {
    ParseMarkup, CompileCss, AddRow, ClearRows, PhaseCards, PhaseDice, Press, UpdateTable, ShowStick,
    FindElement, SetText, AddClass, RemoveClass, ClassId, SetRowLabel, ActionId, Count
};

struct Addresses {
    std::array<uint32_t, (size_t)Site::Count> rva{};
    bool usable = false;
    uint8_t games = 0;   // bit per Game
    std::vector<std::string> missing;
};

Addresses resolve(const Image&);
const char* nameOf(Site);
std::string whyMissing(std::string_view exeVersion);   // for the journal: the likely cause of something in Addresses::missing

}  // namespace rg
