#include "journal.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <exception>

#include "version.h"

namespace rg {

Journal::~Journal() {
    if (file_) CloseHandle(file_);
}

bool Journal::open(const std::wstring& dir, std::string_view exeVersion) {
    if (file_) return true;
    const std::wstring path = dir + (dir.ends_with(L'\\') || dir.ends_with(L'/') ? L"" : L"\\") + L"RestlessGambler.log";
    // An older build that was swapped out may still have either file open: such a file can be deleted, but not replaced.
    DeleteFileW((path + L".old").c_str());
    MoveFileW(path.c_str(), (path + L".old").c_str());   // fails the first time: there is nothing to keep
    // Every write goes to the end of the file as a whole, whatever thread it comes from. Others may read, rename and delete it.
    const HANDLE file = CreateFileW(path.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                                    CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return false;
    file_ = file;
    write("Restless Gambler " RG_VERSION ", CrimsonDesert.exe " + std::string(exeVersion));
    return true;
}

void Journal::line(const char* fmt, ...) noexcept {
    if (!file_) return;
    char text[2048];
    SYSTEMTIME t;
    GetLocalTime(&t);
    const int start = std::snprintf(text, sizeof text, "%02d:%02d:%02d.%03d  ", t.wHour, t.wMinute, t.wSecond, t.wMilliseconds);
    va_list args;
    va_start(args, fmt);
    const int size = std::vsnprintf(text + start, sizeof text - start, fmt, args);
    va_end(args);
    if (size < 0) return;
    try {
        std::string line = text;
        if (static_cast<size_t>(size) >= sizeof text - start) line.replace(line.size() - 3, 3, "...");
        std::ranges::replace_if(line, [](char c) { return c == '\r' || c == '\n'; }, ' ');
        write(std::move(line));
    } catch (const std::exception&) {
        // Nobody can be told.
    }
}

void Journal::write(std::string text) {
    text += '\n';
    DWORD written;
    WriteFile(file_, text.data(), static_cast<DWORD>(text.size()), &written, nullptr);
}

}  // namespace rg
