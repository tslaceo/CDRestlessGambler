#include "game/key_map.h"

#include <algorithm>
#include <cstring>

#include "settings.h"

namespace rg {

namespace {

using std::string_view;
constexpr size_t npos = string_view::npos;
constexpr string_view kSpaces = " \t\r\n";

// The next tag from `at` on; `at` goes to its end. Empty: there is none. What stands in a comment is not a tag.
string_view nextTag(string_view text, size_t& at) {
    while ((at = text.find('<', at)) != npos) {
        const size_t from = at;
        if (text.substr(from).starts_with("<!--")) {
            at = text.find("-->", from);
            continue;
        }
        char quote = 0;
        for (++at; at < text.size(); ++at) {
            const char c = text[at];
            if (quote) quote = c == quote ? 0 : quote;
            else if (c == '"' || c == '\'') quote = c;
            else if (c == '>') return text.substr(from, ++at - from);
        }
    }
    return {};
}

string_view attribute(string_view tag, string_view name) {   // empty: it has none
    for (size_t at = 0;;) {
        const size_t from = tag.find_first_of("\"'", at);
        const size_t to = from == npos ? npos : tag.find(tag[from], from + 1);
        if (to == npos) return {};
        string_view before = tag.substr(at, from - at);   // the space, the name and the equals sign
        before = before.substr(0, before.find_last_not_of(" \t\r\n=") + 1);
        if (before.substr(before.find_last_of(kSpaces) + 1) == name) return tag.substr(from + 1, to - from - 1);
        at = to + 1;
    }
}

bool hasKey(string_view keys, string_view key) {   // "lshift mouseL" are two that are pressed together
    const auto lower = [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; };
    for (size_t at = 0; (at = keys.find_first_not_of(kSpaces, at)) != npos;) {
        const size_t end = std::min(keys.find_first_of(kSpaces, at), keys.size());
        if (std::ranges::equal(keys.substr(at, end - at), key, {}, lower, lower)) return true;
        at = end;
    }
    return false;
}

// Has another action of the group this key? An update of the game or another mod may have put it there, and then a player who means that
// action would let autoplay bet his money. `group` begins after the group's own tag.
bool taken(string_view group, string_view key) {
    string_view action;
    int depth = 0;
    for (size_t at = 0;;) {
        const string_view tag = nextTag(group, at);
        if (tag.empty()) return false;
        if (tag.starts_with("</")) {
            if (!depth) return false;   // the end of the group
            --depth;
            continue;
        }
        if (!depth) action = attribute(tag, "Name");
        const string_view keys = attribute(tag, "Key");
        // Two that are no reason: the hat's, because whoever chooses S or L2 has read about it, and both sticks together, which the game has
        // at the tables itself.
        const bool known = action == kHatAction || (action == "CardMiniGamePressLSRS" && keys == "buttonLS buttonRS");
        if (!known && hasKey(keys, key)) return true;
        if (!tag.ends_with("/>")) ++depth;
    }
}

}  // namespace

bool isKeyMap(const char* text) {
    if (!text) return false;
    if (!std::strncmp(text, "\xEF\xBB\xBF", 3)) text += 3;
    while (*text == ' ' || *text == '\t' || *text == '\r' || *text == '\n') ++text;
    constexpr string_view kStart = "<GroupLayer>";
    return !std::strncmp(text, kStart.data(), kStart.size());
}

KeyMap withOwnAction(string_view map, string_view key, string_view button) {
    constexpr string_view kGroup = "<InputGroup Name=\"CardMiniGamePanel\"";
    const size_t group = map.find(kGroup);
    if (group == npos) return {{}, "the game's key map has no keys for the tables"};
    if (map.find(kGroup, group + 1) != npos) return {{}, "the game's key map has the keys for the tables twice"};
    const size_t end = map.find('>', group);
    if (end == npos || map[end - 1] == '/') return {{}, "the game's key map has no keys for the tables"};
    if (map.find(kOwnAction) != npos) return {{}, "the game's key map has our action already"};

    const string_view inside = map.substr(end + 1);
    const Settings defaults;
    const bool otherKey = taken(inside, key), otherButton = taken(inside, button);
    if (otherKey) key = defaults.key;
    if (otherButton) button = defaults.button;
    if ((otherKey && taken(inside, key)) || (otherButton && taken(inside, button)))
        return {{}, "neither the chosen key nor the default one is free at the tables"};

    std::string own = "\r\n\t<Input Name=\"" + std::string(kOwnAction) + "\">";   // like the action of the hat
    const auto add = [&own](string_view device, string_view name) {
        for (const char* const method : {"downonce", "release"})
            own.append("\r\n\t\t<").append(device).append(" Key=\"").append(name).append("\" Method=\"").append(method).append("\"/>");
    };
    add("GamePad", button);
    add("KeyboardMouse", key);
    own += "\r\n\t</>";
    return {std::string(map.substr(0, end + 1)).append(own).append(inside), nullptr, otherKey, otherButton};
}

}  // namespace rg
