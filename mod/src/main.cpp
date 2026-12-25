// The entry point of RestlessGambler.asi. An ASI loader brings it into the game; in any other program it does nothing.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <cwchar>
#include <string>

#include "copies.h"
#include "plugin.h"

namespace {

wchar_t exePath[32768];   // room for the longest path Windows has

DWORD WINAPI run(void*) {
    const std::wstring path = exePath;
    try {
        if (rg::oldCopy() || !rg::firstCopy()) return 0;   // the other copy works, and the journal is its
        rg::startPlugin(path.substr(0, path.rfind(L'\\') + 1));   // the exe's folder, with the backslash at the end
    } catch (...) {
        // Without the mod the game still works; an exception that leaves this thread would close it.
    }
    return 0;
}

}  // namespace

// Windows holds the loader lock here, so the work itself waits for a thread of its own.
BOOL WINAPI DllMain(HINSTANCE, DWORD reason, void*) {
    if (reason != DLL_PROCESS_ATTACH) return TRUE;
    GetModuleFileNameW(nullptr, exePath, ARRAYSIZE(exePath));
    const wchar_t* slash = std::wcsrchr(exePath, L'\\');
    if (slash && CompareStringOrdinal(slash + 1, -1, L"CrimsonDesert.exe", -1, TRUE) == CSTR_EQUAL)
        if (HANDLE thread = CreateThread(nullptr, 0, run, nullptr, 0, nullptr)) CloseHandle(thread);
    return TRUE;
}
