#include "settings.h"

#include <algorithm>
#include <cstdint>
#include <initializer_list>
#include <optional>

namespace rg {

namespace {

using std::string;
using std::string_view;
constexpr size_t npos = string_view::npos;

// Only keys that the game leaves free at its tables, and S and L2, which had autoplay before there were settings. The same names stand
// in the text below.
constexpr KeyName kKeyboard[] = {
    {"A", "a"}, {"C", "c"}, {"F", "f"}, {"G", "g"}, {"H", "h"}, {"L", "l"}, {"N", "n"}, {"O", "o"}, {"R", "r"}, {"S", "s"}, {"U", "u"}, {"Y", "y"},
    {"Enter", "enter"}, {"Backspace", "backspace"}, {"Insert", "insert"}, {"Delete", "delete"},
    {"Home", "home"}, {"End", "end"}, {"PageUp", "pageup"}, {"PageDown", "pagedown"},
};
constexpr KeyName kGamepad[] = {
    {"DpadDown", "padD"}, {"DpadRight", "padR"}, {"L3", "buttonLS"}, {"R3", "buttonRS"}, {"L2", "buttonLT"},
    {"LS", "buttonLS", true}, {"RS", "buttonRS", true}, {"LT", "buttonLT", true},
};

constexpr const char* kFile = R"(; Restless Gambler settings. Restart the game after a change.
; The best move, your win chance and the cheating warning are always on.

; Autoplay, when the mod plays for you: 1 = available, 0 = removed
Autoplay=1

; What turns autoplay on and off. The names to write here are in the lists below.
AutoplayKey=F
AutoplayButton=DpadDown

; Names for AutoplayKey, the keyboard:
;   A C F G H L N O R S U Y      (the game uses the other letters)
;   Enter Backspace Insert Delete Home End PageUp PageDown
;
; Names for AutoplayButton, the gamepad:
;   DpadDown     D-pad down
;   DpadRight    D-pad right
;   L3           left stick, pressed in (LS on Xbox)
;   R3           right stick, pressed in (RS on Xbox)
;   L2           left trigger (LT on Xbox)
;
; S and L2 belong to Deceiver's Fedora. If you wear it at the table, choose something else.
)";

char lower(char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; }
bool same(string_view a, string_view b) { return std::ranges::equal(a, b, {}, lower, lower); }
bool among(string_view text, std::initializer_list<string_view> words) {
    return std::ranges::any_of(words, [&](string_view word) { return same(text, word); });
}

string_view trimmed(string_view text) {
    constexpr string_view kSpaces = " \t\v\f";
    const size_t from = text.find_first_not_of(kSpaces);
    return from == npos ? string_view() : text.substr(from, text.find_last_not_of(kSpaces) - from + 1);
}

string_view unquoted(string_view text) {
    const bool quoted = text.size() >= 2 && text.front() == text.back() && (text.front() == '"' || text.front() == '\'');
    return quoted ? trimmed(text.substr(1, text.size() - 2)) : text;
}

// The size of the UTF-8 letter at this place; 0 if there is none, or if it cannot be printed.
size_t letterAt(string_view text, size_t at) {
    const auto byte = [&](size_t i) { return i < text.size() ? static_cast<uint8_t>(text[i]) : uint8_t{0}; };
    const uint8_t first = byte(at);
    if (first < 0x80) return first >= ' ' && first != 0x7F ? 1 : 0;
    const size_t size = first < 0xC2 ? 0 : first < 0xE0 ? 2 : first < 0xF0 ? 3 : first < 0xF5 ? 4 : 0;
    for (size_t i = 1; i < size; ++i)
        if ((byte(at + i) & 0xC0) != 0x80) return 0;
    return first == 0xC2 && byte(at + 1) < 0xA0 ? 0 : size;   // the other control characters
}

// The file without the mark of its encoding. With two bytes for a letter only ASCII is kept: nothing else means anything here. A no-break
// space comes along when a line is copied from a web page. It looks like a space, so it is one.
string plainText(string_view file) {
    const bool lowFirst = file.starts_with("\xFF\xFE"), highFirst = file.starts_with("\xFE\xFF");
    string text;
    if (lowFirst || highFirst) {
        for (size_t at = 2; at + 1 < file.size(); at += 2) {
            const uint8_t high = static_cast<uint8_t>(file[at + lowFirst]), low = static_cast<uint8_t>(file[at + highFirst]);
            text += high ? '?' : low == 0xA0 ? ' ' : low < 0x80 ? static_cast<char>(low) : '?';
        }
        return text;
    }
    if (file.starts_with("\xEF\xBB\xBF")) file.remove_prefix(3);
    while (!file.empty()) {
        const string_view letter = file.substr(0, std::max<size_t>(letterAt(file, 0), 1));
        text += letter == "\xC2\xA0" || letter == "\xA0" ? " " : letter;   // the second one is that of the old encodings of Windows
        file.remove_prefix(letter.size());
    }
    return text;
}

// A piece of the file as it goes to the journal.
string shown(string_view text) {
    constexpr int kMost = 40;   // letters
    string result;
    int letters = 0;
    for (size_t at = 0; at < text.size();) {
        if (letters++ == kMost) return result + "...";
        const size_t size = letterAt(text, at);
        if (size) result += text.substr(at, size);
        else result += '?';
        at += std::max<size_t>(size, 1);
    }
    return result;
}

}  // namespace

std::span<const KeyName> keyboardNames() { return kKeyboard; }
std::span<const KeyName> gamepadNames() { return kGamepad; }

Settings readSettings(string_view file) {
    constexpr int kTold = 10;   // so many of the lines that are not understood
    const string text = plainText(file);
    Settings result;
    std::optional<string_view> autoplay, key, button;   // as they are written; the last line with a name counts
    int unknown = 0;
    for (string_view rest = text; !rest.empty();) {
        const string_view whole = rest.substr(0, rest.find_first_of("\r\n"));
        rest.remove_prefix(std::min(whole.size() + 1, rest.size()));
        string_view line = trimmed(whole.substr(0, whole.find_first_of(";#")));
        if (line.starts_with('['))   // [a heading], as in other .ini files, maybe with a setting behind it
            if (const size_t end = line.find(']'); end < line.find('=')) line = trimmed(line.substr(end + 1));
        if (line.empty()) continue;
        // The equals sign may be missing: "Autoplay 0" must not mean that nothing was written.
        const string_view name = line.substr(0, line.find_first_of(" \t\v\f=:"));
        string_view value = trimmed(line.substr(name.size()));
        if (value.starts_with('=') || value.starts_with(':')) value = trimmed(value.substr(1));
        if (same(name, "Autoplay")) autoplay = value;
        else if (same(name, "AutoplayKey")) key = value;
        else if (same(name, "AutoplayButton")) button = value;
        else if (++unknown <= kTold) result.notes.push_back("Settings: not understood: " + shown(line));
    }
    if (unknown > kTold) result.notes.push_back("Settings: not understood: " + std::to_string(unknown - kTold) + " more lines");

    const auto cannot = [&](const char* name, string_view value, const string& instead) {
        result.notes.push_back(string("Settings: ") + name + "=" + shown(value) + " cannot be used, " + instead + " is used instead");
    };
    if (autoplay) {
        const string_view value = unquoted(*autoplay);
        result.autoplay = among(value, {"1", "on", "true", "yes"});
        // Whoever has edited this line wants autoplay off, and it bets his money.
        if (!result.autoplay && !among(value, {"0", "off", "false", "no"}))
            result.notes.push_back("Settings: Autoplay=" + shown(*autoplay) + " is not understood, so autoplay is removed");
    }
    const auto choose = [&](const char* setting, const std::optional<string_view>& value, std::span<const KeyName> names, string& game, string& written) {
        if (!value) return;
        const auto found = std::ranges::find_if(names, [&](const KeyName& name) { return same(unquoted(*value), name.written); });
        if (found == names.end()) return cannot(setting, *value, written);
        game = found->game;
        written = found->written;
    };
    choose("AutoplayKey", key, kKeyboard, result.key, result.keyName);
    choose("AutoplayButton", button, kGamepad, result.button, result.buttonName);
    return result;
}

string inForce(const Settings& settings) {
    if (!settings.autoplay) return "Settings: autoplay is removed";
    return "Settings: autoplay on " + settings.keyName + " and " + settings.buttonName;
}

string defaultSettingsText() {
    string text;
    for (const char* c = kFile; *c; ++c) {
        if (*c == '\n') text += '\r';
        text += *c;
    }
    return text;
}

}  // namespace rg
