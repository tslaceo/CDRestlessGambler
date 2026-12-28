#pragma once
// Finds the game's functions by byte patterns, so that a game update turns the mod off instead of crashing the game.
#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

#include "game/image.h"

namespace rg {

enum class Site : uint8_t {
    ParseMarkup, CompileCss, AddRow, ClearRows, PhaseCards, PhaseDice, Press, UpdateTable, ShowStick,
    FindElement, SetText, AddClass, RemoveClass, ClassId, SetRowLabel, ActionId,
    ParseXml,   // no game needs it: without it autoplay has no key of its own
    Count
};

// How it went with the game's file. Different: it does not match the running game well enough, so nothing is taken from it.
enum class FileSearch : uint8_t { NotNeeded, Unreadable, Different, Done };

struct Addresses {
    std::array<uint32_t, (size_t)Site::Count> rva{};
    bool usable = false;
    uint8_t games = 0;   // bit per Game
    std::vector<std::string> missing;
    std::vector<std::string> fromFile;   // found only there: another mod has changed these places in memory
    FileSearch file = FileSearch::NotNeeded;
};

Addresses resolve(const Image&);
// Other mods change the game's code in memory, but not in its file. The file has 0.3 GB, so it is read only when something is missing.
using ReadExe = std::function<bool(std::vector<uint8_t>& storage, Image&)>;   // see fileImage()
Addresses resolve(const Image& memory, const ReadExe&);
const char* nameOf(Site);
std::string whyMissing(std::string_view exeVersion, FileSearch);   // for the journal: the likely cause of something in Addresses::missing

}  // namespace rg
