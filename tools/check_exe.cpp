// Checks the patterns on an exe file, for example after a game update; the game is not run and nothing is changed.
//   check_exe.exe <CrimsonDesert.exe>
// Returns 0 if everything works, 1 if a game does not or autoplay can have no key of its own, 2 if the mod cannot be used with this exe.
#include <windows.h>

#include <chrono>
#include <cstdio>
#include <string>

#include "game/sites.h"

using namespace rg;

static std::string versionOf(const wchar_t* path) {
    std::vector<uint8_t> info(GetFileVersionInfoSizeW(path, nullptr));
    VS_FIXEDFILEINFO* fixed = nullptr;
    UINT size = 0;
    if (info.empty() || !GetFileVersionInfoW(path, 0, static_cast<DWORD>(info.size()), info.data()) ||
        !VerQueryValueW(info.data(), L"\\", reinterpret_cast<void**>(&fixed), &size) || size < sizeof *fixed)
        return "unknown";
    char text[48];
    std::snprintf(text, sizeof text, "%u.%u.%u.%u", HIWORD(fixed->dwFileVersionMS), LOWORD(fixed->dwFileVersionMS),
                  HIWORD(fixed->dwFileVersionLS), LOWORD(fixed->dwFileVersionLS));
    return text;
}

int wmain(int argc, wchar_t** argv) {
    if (argc != 2) {
        std::printf("usage: check_exe <CrimsonDesert.exe>\n");
        return 2;
    }
    std::vector<uint8_t> storage;
    Image image;
    if (!fileImage(argv[1], storage, image)) {
        std::printf("the file cannot be read, or is not a 64-bit exe\n");   // without its name: printf stops at a letter it cannot convert
        return 2;
    }
    std::printf("exe version %s\n", versionOf(argv[1]).c_str());

    const auto print = [](const char* name, const Place& place) {
        if (place.matches == 1) std::printf("%-44s 0x%07X  1 match\n", name, place.rva);
        else std::printf("%-44s NOT FOUND  %zu matches\n", name, place.matches);
    };
    std::vector<Place> guardPlaces;
    const auto places = locate(image, &guardPlaces);
    for (size_t i = 0; i < places.size(); ++i) print(nameOf(static_cast<Site>(i)), places[i]);
    for (size_t i = 0; i < guardPlaces.size(); ++i) print(guards()[i].name, guardPlaces[i]);

    const auto start = std::chrono::steady_clock::now();
    const Addresses found = resolve(image);
    const std::chrono::duration<double, std::milli> took = std::chrono::steady_clock::now() - start;
    std::printf("resolve() took %.0f ms\n", took.count());

    std::string without;
    constexpr const char* kGames[] = {"Duo", "Five-Card", "Banker's Dice"};   // in the order of Game
    for (int i = 0; i < 3; ++i)
        if (!(found.games >> i & 1)) without += (without.empty() ? "" : ", ") + std::string(kGames[i]);
    if (!found.usable) std::printf("NOT USABLE\n");
    else if (without.empty()) std::printf("all games\n");
    else std::printf("without: %s\n", without.c_str());
    const bool ownKey = found.rva[static_cast<size_t>(Site::ParseXml)] != 0;
    if (found.usable && !ownKey) std::printf("autoplay stays on S / L2: ParseXml was not found\n");
    return !found.usable ? 2 : without.empty() && ownKey ? 0 : 1;
}
