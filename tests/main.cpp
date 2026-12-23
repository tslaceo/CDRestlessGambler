// Runs the tests: tests.exe [filter], where the filter is a part of "file.test_name". Returns 0 only if nothing failed.
#include <csignal>
#include <cstdlib>
#include <exception>

#include "check.h"

static std::string running;

static void crashed(int) {
    std::printf("CRASHED %s\n", running.c_str());
    std::fflush(stdout);
    std::_Exit(3);
}

int main(int argc, char** argv) {
    const std::string filter = argc > 1 ? argv[1] : "";
    for (int signal : {SIGSEGV, SIGABRT, SIGILL, SIGFPE}) std::signal(signal, crashed);

    int ran = 0, failed = 0, skipped = 0;
    for (const check::Case& test : check::cases()) {
        std::string file = test.file;
        file.erase(0, file.find_last_of("/\\") + 1);
        running = file.substr(0, file.rfind('.')) + "." + test.name;
        if (running.find(filter) == std::string::npos) continue;
        ++ran;
        check::failures = 0;
        check::skipped.clear();
        try {
            test.body();
        } catch (const std::exception& e) {
            check::report(false, test.file, 0, std::string("exception: ") + e.what());
        } catch (...) {
            check::report(false, test.file, 0, "unknown exception");
        }
        if (check::failures) {
            ++failed;
            std::printf("FAILED %s\n", running.c_str());
        } else if (!check::skipped.empty()) {
            ++skipped;
            std::printf("skipped: %s  [%s]\n", check::skipped.c_str(), running.c_str());
        }
        std::fflush(stdout);
    }
    if (!ran) {
        std::printf("no test matches \"%s\"\n", filter.c_str());
        return 1;
    }
    std::printf("%d tests, %d failed, %d skipped\n", ran, failed, skipped);
    return failed ? 1 : 0;
}
