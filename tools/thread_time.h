#pragma once
// How long this thread has really worked. The other programs on the machine and the other threads do not count, so a limit on this
// time holds on a busy machine too.
#include <windows.h>
#include <intrin.h>
#undef near   // windows.h makes them macros, and tests/check.h has a function with this name
#undef far

#include <chrono>
#include <cstdint>

namespace rg {

inline uint64_t threadTicks() {
    ULONG64 ticks = 0;
    QueryThreadCycleTime(GetCurrentThread(), &ticks);
    return ticks;
}

// Measured once, over 50 ms.
inline double ticksPerMs() {
    static const double measured = [] {
        const auto start = std::chrono::steady_clock::now();
        const uint64_t ticks = __rdtsc();
        Sleep(50);
        const uint64_t passed = __rdtsc() - ticks;
        return static_cast<double>(passed) / std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
    }();
    return measured;
}

class ThreadTimer {
public:
    double ms() const {   // since it was made
        const uint64_t ticks = threadTicks() - start_;
        return static_cast<double>(ticks) / ticksPerMs();
    }

private:
    uint64_t start_ = threadTicks();
};

}  // namespace rg
