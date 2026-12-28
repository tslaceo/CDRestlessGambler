// The development build, RestlessGambler-dev.dll: a loader calls Start and Stop, so that a new build can replace the old one while the
// game runs. The journal and the settings are in the folder in the environment variable RG_JOURNAL_DIR, or else next to this file.
// If the game has read its key map by then, autoplay is on S / L2.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <string>

#include "plugin.h"

namespace {

HMODULE self;

std::wstring journalDir() {
    std::wstring dir(32768, L'\0');
    const auto room = static_cast<DWORD>(dir.size());
    const DWORD size = GetEnvironmentVariableW(L"RG_JOURNAL_DIR", dir.data(), room);
    if (size && size < room) return dir.substr(0, size);
    dir.resize(GetModuleFileNameW(self, dir.data(), room));
    return dir.substr(0, dir.rfind(L'\\') + 1);
}

}  // namespace

BOOL WINAPI DllMain(HINSTANCE module, DWORD reason, void*) {
    if (reason == DLL_PROCESS_ATTACH) self = module;
    return TRUE;
}

extern "C" __declspec(dllexport) bool Start() {
    try {
        return rg::startPlugin(journalDir());
    } catch (...) {
        return false;
    }
}

extern "C" __declspec(dllexport) void Stop() {
    try {
        rg::stopPlugin();
    } catch (...) {
        // Nothing to do about it: the hooks are off, or were never set.
    }
}
