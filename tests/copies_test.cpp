// Two copies of the mod in one game. A small library of Windows stands for a copy: only its name and what is in its file count.
#include "copies.h"

#include "check.h"
#include "scratch.h"

#include <windows.h>   // after check.h: it defines "near" and "far"

#include <iterator>

using namespace rg;

namespace {

std::string contents(const std::filesystem::path& file) {
    std::ifstream in(file, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), {}};
}
std::filesystem::path ownFile() {
    wchar_t path[MAX_PATH]{};
    GetModuleFileNameW(nullptr, path, MAX_PATH);
    return path;
}
std::filesystem::path smallLibrary() {
    wchar_t path[MAX_PATH]{};
    GetSystemDirectoryW(path, MAX_PATH);
    return std::filesystem::path(path) / L"version.dll";
}

struct Copy {   // a file with this name, in the game's memory as long as this lives
    HMODULE module;
    Copy(const Scratch& folder, const wchar_t* name, const std::string& added = "") {
        const std::filesystem::path file = folder.dir / name;
        std::ofstream(file, std::ios::binary) << contents(smallLibrary()) << added;
        module = LoadLibraryExW(file.c_str(), nullptr, DONT_RESOLVE_DLL_REFERENCES);   // none of its code runs
        CHECK(module);
    }
    ~Copy() { FreeLibrary(module); }
};

}  // namespace

TEST(an_old_copy_is_seen_wherever_it_lies) {
    const Scratch folder("old-copy");
    CHECK(!oldCopy());
    for (const wchar_t* name : {L"RestlessGambler.asi", L"restlessgambler.ASI", L"RestlessGambler (1).asi"}) {
        const Copy copy(folder, name);
        CHECK(oldCopy());
    }
    CHECK(!oldCopy());
}

TEST(a_new_copy_and_other_mods_are_not_old) {
    const Scratch folder("new-copy");
    const std::string built = contents(ownFile());   // this program has the new code in it, like every build from now on
    const Copy copy(folder, L"RestlessGambler.asi", built), other(folder, L"Fishing.asi"), dev(folder, L"RestlessGambler-dev.dll");
    CHECK(!oldCopy());
    const Copy old(folder, L"RestlessGambler-1.0.0.asi");   // beside a new one
    CHECK(oldCopy());
}

TEST(only_one_new_copy_is_the_first) {
    CHECK(firstCopy());
    CHECK(!firstCopy());
}
