#include "journal.h"

#include <cstdlib>
#include <thread>

#include "check.h"
#include "scratch.h"

using namespace rg;

TEST(first_line_has_both_versions) {
    const Scratch folder("first");
    Journal journal;
    CHECK(journal.open(folder.dir.wstring(), "1.0.0.4090"));
    journal.line("seat %d: %s", 2, "Raise");
    const auto lines = folder.lines("RestlessGambler.log");   // read while the journal is still open: nothing is kept back
    if (!CHECK_EQ(lines.size(), 2)) return;
    CHECK_EQ(lines[0], "Restless Gambler 1.0.0, CrimsonDesert.exe 1.0.0.4090");
    CHECK_EQ(lines[1].substr(12), "  seat 2: Raise");
    CHECK(lines[1][2] == ':' && lines[1][5] == ':' && lines[1][8] == '.');   // 21:30:05.123
}

TEST(the_last_log_is_kept) {
    const Scratch folder("old");
    Journal first, second, third;   // the ones before are still open, as after a swap of the build in a running game
    CHECK(first.open(folder.dir.wstring(), "1"));
    first.line("one");
    CHECK(second.open(folder.dir.wstring(), "2"));
    second.line("two");
    CHECK(third.open(folder.dir.wstring() + L"\\", "3"));
    const auto now = folder.lines("RestlessGambler.log"), old = folder.lines("RestlessGambler.log.old");
    CHECK_EQ(now.size(), 1);
    if (!CHECK_EQ(old.size(), 2)) return;
    CHECK(old[1].ends_with("two"));
}

TEST(a_long_line_is_cut) {
    const Scratch folder("long");
    Journal journal;
    CHECK(journal.open(folder.dir.wstring(), "1"));
    journal.line("%s", std::string(100000, 'x').c_str());
    journal.line("after");
    const auto lines = folder.lines("RestlessGambler.log");
    if (!CHECK_EQ(lines.size(), 3)) return;
    CHECK(lines[1].size() > 500 && lines[1].size() < 5000);
    CHECK(lines[1].ends_with("x..."));
    CHECK(lines[2].ends_with("  after"));
}

TEST(a_line_stays_one_line) {
    const Scratch folder("breaks");
    Journal journal;
    CHECK(journal.open(folder.dir.wstring(), "1"));
    journal.line("a%sb", "\r\n");
    const auto lines = folder.lines("RestlessGambler.log");
    if (!CHECK_EQ(lines.size(), 2)) return;
    CHECK(lines[1].ends_with("  a  b"));
}

TEST(threads_do_not_mix_their_lines) {
    const Scratch folder("threads");
    Journal journal;
    CHECK(journal.open(folder.dir.wstring(), "1"));
    {
        std::vector<std::jthread> all;
        for (char c : {'a', 'b', 'c', 'd'})
            all.emplace_back([&journal, c] { for (int i = 0; i < 200; ++i) journal.line("%s", std::string(80, c).c_str()); });
    }
    const auto lines = folder.lines("RestlessGambler.log");
    CHECK_EQ(lines.size(), 801);
    for (size_t i = 1; i < lines.size(); ++i) CHECK_EQ(lines[i].substr(14), std::string(80, lines[i].back()));
}

TEST(no_folder_no_journal) {
    const Scratch folder("none");
    Journal journal;
    CHECK(!journal.open((folder.dir / "missing").wstring(), "1"));
    journal.line("nobody hears this");
    CHECK(!std::filesystem::exists(folder.dir / "missing"));
}

TEST(a_folder_that_cannot_be_written) {   // the game may be in Program Files
    const Scratch folder("readonly");
    const std::string path = folder.dir.string();
    if (std::system(("icacls \"" + path + "\" /deny *S-1-1-0:(WD,AD,DC) >nul").c_str())) SKIP("icacls did not work");
    Journal journal;
    CHECK(!journal.open(folder.dir.wstring(), "1"));
    journal.line("nobody hears this");
    std::system(("icacls \"" + path + "\" /remove:d *S-1-1-0 >nul").c_str());
    CHECK(std::filesystem::is_empty(folder.dir));
}
