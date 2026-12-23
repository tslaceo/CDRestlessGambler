#include "game/markup.h"

#include <initializer_list>

#include "rules/types.h"

// The compiled markup (.uibinary) is a tree. A number is a little-endian uint32, a string is its length and its bytes.
// An element is: the number of classes and the classes; 1, the number of children and the children with a 1 before each, or
// just 0; seven optional parts, 0 for each one missing; five strings, the first is the id; a number; three bytes of flags.
// A named component is written the other way round: first its content, then its name.
// A file starts with 1 and the root element, or with 0 if it holds only components. It ends with its own path and five zero bytes.

namespace rg {
namespace {

using std::string;
using std::string_view;
constexpr size_t npos = string_view::npos;
constexpr size_t kZerosAtEnd = 5;

string number(size_t v) {
    return {static_cast<char>(v), static_cast<char>(v >> 8), static_cast<char>(v >> 16), static_cast<char>(v >> 24)};
}
string text(string_view s) { return number(s.size()).append(s); }

char lower(char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c + ('a' - 'A')) : c; }
bool endsWith(string_view s, string_view end) {   // in any letter case
    if (s.size() < end.size()) return false;
    s.remove_prefix(s.size() - end.size());
    for (size_t i = 0; i < end.size(); ++i)
        if (lower(s[i]) != lower(end[i])) return false;
    return true;
}

struct Known {
    string_view path;   // a table's file of components ends with the same path as its screen
    MarkupKind kind;
};
constexpr Known kKnown[] = {{"UI/GameMain/Play/CardMiniGameView.html", MarkupKind::Duo},
                            {"UI/GameMain/Play/JitgoTtaengMiniGameView.html", MarkupKind::FiveCard},
                            {"UI/GameMain/Play/DiceMiniGameView.html", MarkupKind::Dice},
                            {"UI/GameMain/Template/KeyGuide.thtml", MarkupKind::Rows}};

string_view withoutZeros(string_view file) { return file.substr(0, file.find_last_not_of('\0') + 1); }

// Where `what` ends in the file, or npos if it is not there exactly once.
size_t afterTheOnly(string_view file, string_view what) {
    const size_t at = file.find(what);
    return at == npos || file.find(what, at + 1) != npos ? npos : at + what.size();
}

// A plain element without content, written as a child.
string plain(string_view id, std::initializer_list<string_view> classes) {
    string out = '\1' + number(classes.size());
    for (string_view name : classes) out += text(name);
    out.append(1 + 7, '\0');   // no children and no optional parts
    out += text(id);
    out.append(4 * 4 + 4, '\0');   // the other strings are empty, the number is 0
    return out.append("\1\0\6", 3);   // the flags of an ordinary div
}
constexpr string_view kHidden = "!cpp-none";   // the game's class for "not shown"; the exclamation mark is part of the name

// Puts `child` before the first child of an element that must have exactly `children` of them; `at` is where its classes end.
std::optional<string> putFirst(string_view file, size_t at, size_t children, const string& child) {
    if (!file.substr(at).starts_with('\1' + number(children) + '\1')) return std::nullopt;
    const size_t count = at + 1, first = count + 4;
    string out;
    out.reserve(file.size() + child.size());
    out.append(file.substr(0, count)).append(number(children + 1)).append(child).append(file.substr(first));
    return out;
}

// Before anything is added, the file must have a plain element of the game's own that is, byte for byte, what plain() writes, and
// after it the bytes we expect. Otherwise a game update has changed the format, and ours would be misread.

// The mark tells whose table a screen is. It goes into the column of key hints, which every mini-game's screen has.
std::optional<string> addMark(string_view file, string_view game) {
    const size_t at = afterTheOnly(file, text("minigame-keyguide-list-wrap"));   // the last class of the column
    if (at == npos) return std::nullopt;
    // The column's last child, and after it the column's own attributes.
    const string known = plain("KeyGuideWrap", {"minigame-right-keyguide-wrap"}) + '\1' + number(2) + text("keymap-groupname");
    if (file.find(known, at) == npos) return std::nullopt;
    return putFirst(file, at, 3, plain("RestlessGamblerMark", {"rg-mark", game, kHidden}));
}

// The percent goes into the template of one key hint, before its focus frame, price, label and key icon.
// The template is the content of the component CoinRightKeyGuide, so it is looked for backwards from this name.
std::optional<string> addPercent(string_view file) {
    const size_t nameEnd = afterTheOnly(file, text("CoinRightKeyGuide"));
    if (nameEnd == npos) return std::nullopt;
    // The hint's last class; its only child is a box without classes, and the box holds the four parts.
    const string start = text("keyguide-set") + '\1' + number(1) + '\1' + number(0);
    const size_t at = file.substr(0, nameEnd).rfind(start);
    if (at == npos) return std::nullopt;
    // From there to the name must be this hint and nothing else: otherwise the start belongs to another component.
    const string_view hint = file.substr(at, nameEnd - at);
    const string id = text("KeyGuideButtonWidget");
    const string end = id + number(0) + text("KeyGuide.CoinRightKeyGuideButton") + text("CoinRightKeyGuideButton") +
                       text("UIGamePlayControl_Common_KeyGuideButton") + number(0) + string("\4\0\6", 3) + number(0) + text("CoinRightKeyGuide");
    if (afterTheOnly(hint, id) == npos || !hint.ends_with(end)) return std::nullopt;
    // The label, and after it the key icon.
    const string known = plain("KeyGuideButtonText", {"cpp-able-layer", "font-text-sub-white", "keyguide-disable-text", "keyguide-label"}) + '\1' +
                         number(1) + text("keyguide-icon-wrap");
    if (hint.find(known) == npos) return std::nullopt;
    return putFirst(file, at + start.size(), 4, plain("RestlessGamblerPercent", {"rg-pct", "keyguide-label", "font-text-sub-white", kHidden}));
}

}  // namespace

// Called for every screen file of the game, so it looks only at both ends of the file.
MarkupKind markupKind(string_view file) {
    const string_view body = withoutZeros(file);
    for (const Known& known : kKnown) {
        if (!endsWith(body, known.path) || !body.substr(0, body.size() - known.path.size()).ends_with(number(known.path.size()))) continue;
        const char first = known.kind == MarkupKind::Rows ? '\0' : '\1';   // components, or a screen with a root element
        return file.front() == first ? known.kind : MarkupKind::Other;
    }
    return MarkupKind::Other;
}

std::optional<string> patchMarkup(string_view file, uint8_t games) {
    const auto on = [games](Game game) { return (games >> static_cast<int>(game) & 1) != 0; };
    const MarkupKind kind = markupKind(file);
    if (kind == MarkupKind::Other || file.size() - withoutZeros(file).size() != kZerosAtEnd) return std::nullopt;
    if (kind == MarkupKind::Duo && on(Game::Duo)) return addMark(file, "rg-duo");
    if (kind == MarkupKind::FiveCard && on(Game::FiveCard)) return addMark(file, "rg-five");
    if (kind == MarkupKind::Dice && on(Game::Dice)) return addMark(file, "rg-dice");
    if (kind == MarkupKind::Rows && (on(Game::Duo) || on(Game::FiveCard) || on(Game::Dice))) return addPercent(file);
    return std::nullopt;
}

// A brush stroke behind the lit hint, in the colour of its move: the colours of the game's own diamonds next to the players,
// as they look on the screen.
string_view extraCss() {
    return "\r\n.rg-lit { background-image: textureid(cd_minigame_tujeon_player_message_00); background-blend-mode: multiply; padding-left: 14px; }"
           "\r\n.rg-pct { margin-right: 8px; }"
           "\r\n.rg-check { background-color: #335b90; }"
           "\r\n.rg-call { background-color: #437732; }"
           "\r\n.rg-raise { background-color: #b3570c; }"
           "\r\n.rg-half { background-color: #967722; }"
           "\r\n.rg-allin { background-color: #a03622; }"
           "\r\n.rg-fold { background-color: #5b5b5b; }"
           "\r\n.rg-accuse { background-color: #e00f4b; }\r\n";
}

bool isCommonCss(const char* path) {
    constexpr string_view kName = "TemplateCommon.css";
    const string_view whole = path ? path : "";
    if (!endsWith(whole, kName)) return false;
    const string_view folder = whole.substr(0, whole.size() - kName.size());
    return folder.empty() || folder.ends_with('/') || folder.ends_with('\\');
}

}  // namespace rg
