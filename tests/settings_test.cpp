// The text of RestlessGambler.ini: what a player may write there, and what the mod makes of it.
#include "settings.h"

#include <algorithm>
#include <sstream>

#include "check.h"

using namespace rg;
using namespace std::string_literals;

namespace {

// "on f/F padD/DpadDown": available, then the two keys by the game's names and by the player's. After it the notes.
std::string read(std::string_view text) {
    const Settings s = readSettings(text);
    std::string all = (s.autoplay ? "on " : "off ") + s.key + "/" + s.keyName + " " + s.button + "/" + s.buttonName;
    for (const std::string& note : s.notes) all += " | " + note;
    return all;
}
const std::string kDefaults = "on f/F padD/DpadDown";

std::string upper(std::string text) {
    std::ranges::transform(text, text.begin(), [](char c) { return c >= 'a' && c <= 'z' ? static_cast<char>(c - 'a' + 'A') : c; });
    return text;
}

// The names in a list of the file: from the line after the one that starts with `title` to an empty comment.
std::vector<std::string> listed(const std::string& title, bool firstOnly) {
    std::vector<std::string> names;
    std::istringstream text(defaultSettingsText());
    bool inside = false;
    for (std::string line; std::getline(text, line);) {
        if (line.ends_with('\r')) line.pop_back();
        if (inside && line == ";") break;
        if (inside) {
            std::istringstream words(line.substr(1, line.find('(') - 1));
            for (std::string word; words >> word;) {
                names.push_back(word);
                if (firstOnly) break;   // the rest of the line explains it
            }
        }
        inside = inside || line.starts_with(title);
    }
    return names;
}

}  // namespace

TEST(the_file_the_mod_writes_has_the_defaults) {
    const std::string text = defaultSettingsText();
    CHECK_EQ(read(text), kDefaults);
    CHECK_EQ(read(""), kDefaults);
    CHECK(text.starts_with("; Restless Gambler settings. Restart the game after a change.\r\n"));
    CHECK(text.find("\r\nAutoplay=1\r\n") != text.npos);
    CHECK(text.find("\r\nAutoplayKey=F\r\nAutoplayButton=DpadDown\r\n") != text.npos);
    CHECK(text.ends_with("\r\n; S and L2 belong to Deceiver's Fedora. If you wear it at the table, choose something else.\r\n"));
    CHECK_EQ(std::ranges::count(text, '\n'), std::ranges::count(text, '\r'));
    for (size_t at = text.find('\n'); at != text.npos; at = text.find('\n', at + 1)) CHECK_EQ(text[at - 1], '\r');
}

TEST(the_file_names_every_key) {
    const struct {
        std::vector<std::string> inFile;
        std::span<const KeyName> known;
        std::string setting;
    } both[] = {{listed("; Names for AutoplayKey", false), keyboardNames(), "AutoplayKey="},
                {listed("; Names for AutoplayButton", true), gamepadNames(), "AutoplayButton="}};
    CHECK_EQ(both[0].inFile.size(), 20);
    CHECK_EQ(both[1].inFile.size(), 5);
    for (const auto& [inFile, known, setting] : both) {
        for (const std::string& name : inFile)
            if (!CHECK(readSettings(setting + name).notes.empty())) std::printf("  ^ %s\n", name.c_str());
        for (const KeyName& name : known)
            if (!CHECK_EQ(std::ranges::count(inFile, name.written), name.another ? 0 : 1)) std::printf("  ^ %s\n", name.written);
    }
}

TEST(the_keys_have_the_games_names) {
    CHECK_EQ(read("AutoplayKey=R"), "on r/R padD/DpadDown");
    CHECK_EQ(read("AutoplayKey=PageUp"), "on pageup/PageUp padD/DpadDown");
    CHECK_EQ(read("AutoplayButton=DpadRight"), "on f/F padR/DpadRight");
    CHECK_EQ(read("AutoplayButton=L3"), "on f/F buttonLS/L3");
    CHECK_EQ(read("AutoplayButton=LS"), "on f/F buttonLS/LS");
    CHECK_EQ(read("AutoplayButton=R3"), "on f/F buttonRS/R3");
    CHECK_EQ(read("AutoplayButton=RS"), "on f/F buttonRS/RS");
    CHECK_EQ(read("AutoplayButton=L2"), "on f/F buttonLT/L2");
    CHECK_EQ(read("AutoplayButton=LT"), "on f/F buttonLT/LT");
    for (const KeyName& name : keyboardNames()) {   // the game has the same ones in small letters
        CHECK_EQ(readSettings("AutoplayKey="s + name.written).key, name.game);
        CHECK_EQ(upper(name.game), upper(name.written));
        CHECK(std::string(name.game) != name.written);
    }
}

TEST(autoplay_on_and_off) {
    for (const char* on : {"1", "on", "true", "yes", "YES", "On"}) CHECK_EQ(read("Autoplay="s + on), kDefaults);
    for (const char* off : {"0", "off", "false", "no", "NO", "Off", "\"0\"", " 0 ", "0 ; no money for this"})
        CHECK_EQ(read("Autoplay="s + off), "off f/F padD/DpadDown");
}

// Whoever edits this line wants autoplay off, and it bets his money.
TEST(autoplay_that_is_not_understood_is_off) {
    for (const std::string value : {"disabled", "0.", "0 // off", "2", "-1", "", "\"\"", "= 0", "\xD0\xBD\xD0\xB5\xD1\x82"})
        CHECK_EQ(read("Autoplay=" + value), "off f/F padD/DpadDown | Settings: Autoplay=" + value + " is not understood, so autoplay is removed");
    CHECK_EQ(read("Autoplay= ; 1"), "off f/F padD/DpadDown | Settings: Autoplay= is not understood, so autoplay is removed");
    CHECK_EQ(read("Autoplay=1\nAutoplay=none\nAutoplayKey=G"), "off g/G padD/DpadDown | Settings: Autoplay=none is not understood, so autoplay is removed");
    // Without the equals sign, or with another one, it is still this line.
    for (const char* line : {"Autoplay 0", "Autoplay: 0", "autoplay:off", "Autoplay\t0"}) CHECK_EQ(read(line), "off f/F padD/DpadDown");
    CHECK_EQ(read("Autoplay"), "off f/F padD/DpadDown | Settings: Autoplay= is not understood, so autoplay is removed");
    CHECK_EQ(read("Autoplay off please"), "off f/F padD/DpadDown | Settings: Autoplay=off please is not understood, so autoplay is removed");
    // No such line: the default.
    CHECK_EQ(read("AutoplayKey=G"), "on g/G padD/DpadDown");
    CHECK_EQ(read(";Autoplay=0"), kDefaults);
}

TEST(the_way_it_is_written_does_not_matter) {
    const std::string wanted = "off s/S buttonLT/L2";
    for (const char* text : {
             "Autoplay=0\r\nAutoplayKey=S\r\nAutoplayButton=L2\r\n",
             "Autoplay=0\nAutoplayKey=S\nAutoplayButton=L2",   // no last line break
             "\xEF\xBB\xBF" "Autoplay=0\nAutoplayKey=S\nAutoplayButton=L2\n",   // Notepad may put this mark there
             "autoplay=OFF\nAUTOPLAYKEY=s\nautoplaybutton=l2",
             "  Autoplay = 0\t\n\tAutoplayKey\t=  S  \n AutoplayButton= L2 \n\n",
             "Autoplay=0;x\nAutoplayKey=S ; my key\nAutoplayButton=L2 # the trigger; yes\n#AutoplayKey=G\n ;AutoplayKey=G",
             "AutoplayKey = \"S\"\nAutoplayButton='L2'\nAutoplay= \" no \"",
             "[Settings]\nAutoplay=0\nAutoplayKey=S\nAutoplayButton=L2",
             "[Settings] Autoplay=0\n[Keys]AutoplayKey=S\n[]\n  [x] AutoplayButton=L2",
             "\xC2\xA0" "Autoplay\xC2\xA0=\xC2\xA0" "0\xC2\xA0\nAutoplayKey=S\xC2\xA0\nAutoplayButton=\xC2\xA0L2",   // no-break spaces, as in a web page
             "Autoplay=0\xA0\nAutoplayKey=\xA0S\nAutoplayButton=L2\xA0;\xA0",                                         // the same in the old encoding of Windows
             "Autoplay=0\rAutoplayKey=S\rAutoplayButton=L2\r",
         })
        CHECK_EQ(read(text), wanted);
}

TEST(a_file_with_two_bytes_for_a_letter) {   // Notepad and PowerShell can save it so, and Autoplay=0 must not get lost there
    std::u16string text = u"\uFEFFAutoplay=0\u00A0\r\nAutoplayKey=G\r\nAutoplayButton=\u0424\u0130";
    for (const bool bigEnd : {false, true}) {   // which half of a letter comes first
        std::string wide;
        for (const char16_t c : text)
            for (const bool high : {bigEnd, !bigEnd}) wide += static_cast<char>(high ? c >> 8 : c & 0xFF);
        CHECK_EQ(read(wide), "off g/G padD/DpadDown | Settings: AutoplayButton=?? cannot be used, DpadDown is used instead");
        wide.pop_back();   // half a letter
        CHECK_EQ(read(wide), "off g/G padD/DpadDown | Settings: AutoplayButton=? cannot be used, DpadDown is used instead");
        CHECK_EQ(read(wide.substr(0, 2)), kDefaults);
    }
}

TEST(the_last_one_counts) {
    CHECK_EQ(read("AutoplayKey=G\nAutoplayKey=H"), "on h/H padD/DpadDown");
    CHECK_EQ(read("Autoplay=1\nAutoplay=0"), "off f/F padD/DpadDown");
    CHECK_EQ(read("AutoplayKey=E\nAutoplayKey=H"), "on h/H padD/DpadDown");   // the first one is not used, so it is not told either
}

TEST(what_cannot_be_used_is_told) {
    const auto key = [](const std::string& written, const std::string& shown) {
        CHECK_EQ(read("AutoplayKey=" + written), kDefaults + " | Settings: AutoplayKey=" + shown + " cannot be used, F is used instead");
    };
    key("E", "E");   // the game's own at a table
    key("Tab", "Tab");
    key("", "");
    key("FF", "FF");
    key("DpadDown", "DpadDown");
    key("\xD0\xA4", "\xD0\xA4");   // a Cyrillic letter stays readable
    key("\xD4", "?");              // the same one in the old encoding of Windows
    key("\"E\"", "\"E\"");
    CHECK_EQ(read("AutoplayButton=Start"), kDefaults + " | Settings: AutoplayButton=Start cannot be used, DpadDown is used instead");
    CHECK_EQ(read("AutoplayKey=E\nAutoplayButton=Y\nAutoplay=x"),
             "off f/F padD/DpadDown | Settings: Autoplay=x is not understood, so autoplay is removed | Settings: AutoplayKey=E cannot be used, F is used instead"
                         " | Settings: AutoplayButton=Y cannot be used, DpadDown is used instead");
}

TEST(unknown_lines_are_told) {
    CHECK_EQ(read("AutoplayKye=G\nAuto play 0\n=\nAutoplayKey=H"),
             "on h/H padD/DpadDown | Settings: not understood: AutoplayKye=G | Settings: not understood: Auto play 0 | Settings: not understood: =");
    CHECK_EQ(read("[Autoplay=0]\n[Settings\n[Settings] AutoplayKye=G"),
             kDefaults + " | Settings: not understood: [Autoplay=0] | Settings: not understood: [Settings | Settings: not understood: AutoplayKye=G");
    std::string many;
    for (int i = 0; i < 1000; ++i) many += "line\n";
    const Settings s = readSettings(many + "Autoplay=0");
    CHECK(!s.autoplay);
    if (!CHECK_EQ(s.notes.size(), 11)) return;
    CHECK_EQ(s.notes.back(), "Settings: not understood: 990 more lines");
}

TEST(text_from_the_file_is_made_fit_for_the_journal) {
    const std::string note = readSettings("AutoplayKey=" + std::string(5000, 'x')).notes.at(0);
    CHECK(note.size() < 200);
    CHECK(note.find("xxx... cannot be used") != note.npos);
    std::string cyrillic;
    for (int i = 0; i < 100; ++i) cyrillic += "\xD0\xA4";
    CHECK(readSettings("AutoplayKey=" + cyrillic).notes.at(0).find("\xD0\xA4\xD0\xA4... cannot") != std::string::npos);   // no half letter
    CHECK_EQ(readSettings("AutoplayKey=a\x1B[31m\x07\x7F\0b\xC2\x85"s).notes.at(0),
             "Settings: AutoplayKey=a?[31m???b?? cannot be used, F is used instead");
}

TEST(any_bytes_do_no_harm) {
    uint32_t seed = 1;
    for (int n = 0; n < 2000; ++n) {
        std::string text = n % 3 ? n % 2 ? "Autoplay=" : "\xFF\xFE" : "\xFE\xFF";
        for (int i = 0; i < n % 97; ++i) text += static_cast<char>((seed = seed * 1664525 + 1013904223) >> 24);
        for (const std::string& note : readSettings(text).notes)
            CHECK(std::ranges::none_of(note, [](unsigned char c) { return c < ' ' || c == 0x7F; }));
    }
}

TEST(the_line_with_the_settings_in_force) {
    CHECK_EQ(inForce(readSettings("")), "Settings: autoplay on F and DpadDown");
    CHECK_EQ(inForce(readSettings("AutoplayKey=pageup\nAutoplayButton=rs")), "Settings: autoplay on PageUp and RS");
    CHECK_EQ(inForce(readSettings("Autoplay=0\nAutoplayKey=G")), "Settings: autoplay is removed");
}
