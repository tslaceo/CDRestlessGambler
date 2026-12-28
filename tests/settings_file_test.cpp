// RestlessGambler.ini on the disk: made once, read afterwards, never written over.
#include "settings_file.h"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>

#include "check.h"
#include "scratch.h"
#include "settings.h"

#include <windows.h>   // after check.h: it defines "near" and "far"

using namespace rg;

namespace {

constexpr const char* kInForce = "Settings: autoplay on F and DpadDown";

struct Folder {   // the game's folder with the journal in it
    TestJournal log;
    std::filesystem::path file;

    explicit Folder(const std::string& name) : log("settings-" + name), file(log.folder.dir / "RestlessGambler.ini") {}
    Settings load() { return loadSettings(log.folder.dir.wstring(), log.journal); }
    void write(const std::string& text) const { std::ofstream(file, std::ios::binary) << text; }
    std::string text() const {
        std::ifstream in(file, std::ios::binary);
        return {std::istreambuf_iterator<char>(in), {}};
    }
};

}  // namespace

TEST(the_first_start_makes_the_file) {
    Folder f("first");
    const Settings s = f.load();
    CHECK(s.autoplay);
    CHECK_EQ(s.key + " " + s.button, "f padD");
    CHECK_EQ(f.text(), defaultSettingsText());
    CHECK_EQ(f.log.count("RestlessGambler.ini has been created"), 1);
    CHECK_EQ(f.log.last(), kInForce);
    CHECK_EQ(f.log.lines().size(), 2);

    f.load();   // the next start
    CHECK_EQ(f.text(), defaultSettingsText());
    CHECK_EQ(f.log.count("created"), 1);
    CHECK_EQ(f.log.lines().size(), 3);
}

TEST(a_file_that_is_there_is_read_and_not_touched) {
    Folder f("there");
    const std::string mine = "Autoplay=0\nAutoplayKey=E";
    f.write(mine);
    const auto time = std::filesystem::last_write_time(f.file);
    CHECK(!f.load().autoplay);
    CHECK_EQ(f.text(), mine);
    CHECK(std::filesystem::last_write_time(f.file) == time);
    CHECK_EQ(f.log.lines().size(), 2);
    CHECK_EQ(f.log.lines().at(0), "Settings: AutoplayKey=E cannot be used, F is used instead");
    CHECK_EQ(f.log.last(), "Settings: autoplay is removed");

    f.write("");   // an empty one is somebody's too
    CHECK(f.load().autoplay);
    CHECK_EQ(f.text(), "");
    CHECK_EQ(f.log.last(), kInForce);
}

TEST(a_folder_with_and_without_a_backslash) {
    Folder f("slash");
    f.write("AutoplayKey=G");
    CHECK_EQ(loadSettings(f.log.folder.dir.wstring() + L"\\", f.log.journal).key, "g");
    CHECK_EQ(loadSettings(f.log.folder.dir.wstring(), f.log.journal).key, "g");
}

TEST(text_from_the_file_is_no_format) {
    Folder f("format");
    f.write("AutoplayKey=%s%n%d");
    f.load();
    CHECK_EQ(f.log.lines().at(0), "Settings: AutoplayKey=%s%n%d cannot be used, F is used instead");
}

TEST(a_file_open_in_an_editor) {
    Folder f("editor");
    f.write("AutoplayKey=G");
    const HANDLE editor = CreateFileW(f.file.c_str(), GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    CHECK_EQ(f.load().key, "g");
    CloseHandle(editor);

    const HANDLE alone = CreateFileW(f.file.c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, 0, nullptr);   // lets nobody in
    CHECK_EQ(f.load().key, "f");
    CloseHandle(alone);
    CHECK_EQ(f.log.count("Settings: RestlessGambler.ini cannot be read (error 32), so the defaults are used"), 1);
    CHECK_EQ(f.log.last(), kInForce);
    CHECK_EQ(f.text(), "AutoplayKey=G");
}

TEST(a_file_too_big_is_not_read) {
    Folder f("big");
    const std::string off = "Autoplay=0\n";
    f.write(off + std::string(64 * 1024 - off.size(), ';'));
    CHECK(!f.load().autoplay);
    f.write(off + std::string(64 * 1024 - off.size() + 1, ';'));
    CHECK(f.load().autoplay);
    CHECK_EQ(f.log.count("Settings: RestlessGambler.ini is too big, so the defaults are used"), 1);
    CHECK_EQ(f.log.last(), kInForce);
}

TEST(a_folder_with_the_name_of_the_file) {
    Folder f("folder");
    std::filesystem::create_directory(f.file);
    CHECK_EQ(f.load().key, "f");
    CHECK_EQ(f.log.count("cannot be read"), 1);
    CHECK_EQ(f.log.last(), kInForce);
}

TEST(a_folder_that_takes_no_new_files) {   // the game may be in Program Files
    Folder f("readonly");
    const std::string path = f.log.folder.dir.string();
    if (std::system(("icacls \"" + path + "\" /deny *S-1-1-0:(WD) >nul").c_str())) SKIP("icacls did not work");
    const Settings s = f.load();
    std::system(("icacls \"" + path + "\" /remove:d *S-1-1-0 >nul").c_str());
    CHECK_EQ(s.key, "f");
    CHECK(!std::filesystem::exists(f.file));
    CHECK_EQ(f.log.count("Settings: RestlessGambler.ini cannot be created (error 5), so the defaults are used"), 1);
    CHECK_EQ(f.log.last(), kInForce);
}

TEST(no_folder_at_all) {
    Folder f("none");
    CHECK_EQ(loadSettings((f.log.folder.dir / "missing").wstring(), f.log.journal).key, "f");
    CHECK_EQ(f.log.last(), kInForce);
    CHECK(!std::filesystem::exists(f.log.folder.dir / "missing"));
}
