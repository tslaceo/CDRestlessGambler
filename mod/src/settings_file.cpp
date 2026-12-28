#include "settings_file.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include "journal.h"

namespace rg {

namespace {

constexpr LONGLONG kMost = 64 * 1024;   // bytes. Ours has about a thousand: a bigger file is not one of settings
constexpr DWORD kShare = FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE;   // it may be open in an editor

void create(const std::wstring& path, Journal& journal) {
    const std::string text = defaultSettingsText();
    const HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    DWORD error = file == INVALID_HANDLE_VALUE ? GetLastError() : ERROR_SUCCESS;
    if (!error) {
        DWORD written = 0;
        if (!WriteFile(file, text.data(), static_cast<DWORD>(text.size()), &written, nullptr)) error = GetLastError();
        else if (written != text.size()) error = ERROR_DISK_FULL;
        CloseHandle(file);
        if (error) DeleteFileW(path.c_str());   // half of it would stay for ever: a file that is there is never written to
    }
    if (error) journal.line("Settings: RestlessGambler.ini cannot be created (error %lu), so the defaults are used", error);
    else journal.line("Settings: RestlessGambler.ini has been created, with the defaults");
}

std::string read(HANDLE file, Journal& journal) {   // empty: the defaults
    LARGE_INTEGER size{};
    DWORD got = 0;
    std::string text;
    if (GetFileSizeEx(file, &size)) {
        if (size.QuadPart > kMost) {
            journal.line("Settings: RestlessGambler.ini is too big, so the defaults are used");
            return {};
        }
        text.resize(static_cast<size_t>(size.QuadPart));
        if (ReadFile(file, text.data(), static_cast<DWORD>(text.size()), &got, nullptr)) return text.substr(0, got);
    }
    journal.line("Settings: RestlessGambler.ini cannot be read (error %lu), so the defaults are used", GetLastError());
    return {};
}

}  // namespace

Settings loadSettings(const std::wstring& dir, Journal& journal) {
    const std::wstring path = dir + (dir.ends_with(L'\\') || dir.ends_with(L'/') ? L"" : L"\\") + L"RestlessGambler.ini";
    std::string text;
    const HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, kShare, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file != INVALID_HANDLE_VALUE) {
        text = read(file, journal);
        CloseHandle(file);
    } else if (const DWORD error = GetLastError(); error == ERROR_FILE_NOT_FOUND) {
        create(path, journal);
    } else {
        journal.line("Settings: RestlessGambler.ini cannot be read (error %lu), so the defaults are used", error);
    }
    Settings settings = readSettings(text);
    for (const std::string& note : settings.notes) journal.line("%s", note.c_str());
    journal.line("%s", inForce(settings).c_str());
    return settings;
}

}  // namespace rg
