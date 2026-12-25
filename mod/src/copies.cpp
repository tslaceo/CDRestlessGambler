#include "copies.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <tlhelp32.h>

#include <cwchar>
#include <fstream>
#include <iterator>
#include <string>

namespace rg {

namespace {

// Whose file has this text is not old. "used" keeps it there in one piece.
[[gnu::used]] constexpr char kClaim[] = "RestlessGambler, the one copy in process ";

// Also a file that was copied or downloaded twice: "RestlessGambler (1).asi".
bool isOurs(const wchar_t* name) {
    constexpr wchar_t kName[] = L"RestlessGambler", kType[] = L".asi";
    constexpr size_t kNameSize = std::size(kName) - 1, kTypeSize = std::size(kType) - 1;
    const size_t size = std::wcslen(name);
    return size >= kNameSize + kTypeSize && !_wcsnicmp(name, kName, kNameSize) && !_wcsicmp(name + size - kTypeSize, kType);
}

bool isOld(const wchar_t* path) {
    std::ifstream file(path, std::ios::binary);
    const std::string bytes((std::istreambuf_iterator<char>(file)), {});
    return !bytes.empty() && bytes.find(kClaim) == std::string::npos;
}

}  // namespace

bool firstCopy() {
    const std::string name = kClaim + std::to_string(GetCurrentProcessId());
    CreateMutexA(nullptr, FALSE, name.c_str());   // never closed: the claim lasts as long as the game
    return GetLastError() != ERROR_ALREADY_EXISTS;
}

bool oldCopy() {
    HANDLE modules;
    do modules = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE, 0);
    while (modules == INVALID_HANDLE_VALUE && GetLastError() == ERROR_BAD_LENGTH);   // one more was being loaded: Windows says to ask again
    if (modules == INVALID_HANDLE_VALUE) return false;
    bool old = false;
    MODULEENTRY32W module{};
    module.dwSize = sizeof module;
    for (BOOL more = Module32FirstW(modules, &module); more && !old; more = Module32NextW(modules, &module))
        old = isOurs(module.szModule) && isOld(module.szExePath);
    CloseHandle(modules);
    return old;
}

}  // namespace rg
