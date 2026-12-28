#pragma once
// The mod's log file, RestlessGambler.log; the one from the last run is kept as RestlessGambler.log.old.
#include <string>
#include <string_view>

namespace rg {

class Journal {
public:
    Journal() = default;
    ~Journal();
    Journal(const Journal&) = delete;
    Journal& operator=(const Journal&) = delete;

    bool open(const std::wstring& dir, std::string_view exeVersion);   // false: no file, and line() does nothing
    // One event, from any thread, also in the middle of the game's code. Windows has it when the call returns, so a crash of the game
    // loses nothing. Without memory the line is lost.
    void line(const char* fmt, ...) noexcept __attribute__((format(printf, 2, 3)));

private:
    void write(std::string text);

    void* file_ = nullptr;
};

}  // namespace rg
