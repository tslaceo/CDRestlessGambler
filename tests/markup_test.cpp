// The game's compiled markup and stylesheet: our elements get in, the rest stays as it was, and a bad file does no harm.
// Most tests use small files made here. The real_ tests need the game's own files in the folder RG_GAME_FILES.
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "check.h"
#include "game/markup.h"
#include "rules/types.h"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#undef near   // windows.h makes it a macro, check.h has a function with this name

using namespace rg;
using namespace std::string_literals;
using namespace std::string_view_literals;

namespace {

constexpr uint8_t kAll = 7, kDuo = 1, kFive = 2, kDice = 4;

const char kCardPath[] = "UI/GameMain/Play/CardMiniGameView.html";
const char kJitgoPath[] = "UI/GameMain/Play/JitgoTtaengMiniGameView.html";
const char kDicePath[] = "UI/GameMain/Play/DiceMiniGameView.html";
const char kSixLoPath[] = "UI/GameMain/Play/SixLoMiniGameView.html";
const char kRowsPath[] = "ui/gamemain/template/keyguide.thtml";

// What must appear in the files, byte by byte.
const std::string kZeros8(8, '\0'), kZeros20(20, '\0');
std::string markBytes(std::string_view game) {
    return "\1\3\0\0\0\7\0\0\0rg-mark"s + static_cast<char>(game.size()) + "\0\0\0"s + std::string(game) + "\x09\0\0\0!cpp-none"s + kZeros8 +
           "\x13\0\0\0RestlessGamblerMark"s + kZeros20 + "\1\0\6"s;
}
const std::string kPercentBytes = "\1\4\0\0\0\6\0\0\0rg-pct\x0e\0\0\0keyguide-label\x13\0\0\0font-text-sub-white\x09\0\0\0!cpp-none"s + kZeros8 +
                                  "\x16\0\0\0RestlessGamblerPercent"s + kZeros20 + "\1\0\6"s;

// --- small files in the game's format ---
using Texts = std::vector<std::string>;

std::string num(uint32_t v) {
    std::string s(4, '\0');
    std::memcpy(s.data(), &v, 4);
    return s;
}
std::string str(const std::string& s) { return num(static_cast<uint32_t>(s.size())) + s; }
std::string list(const Texts& all) {
    std::string s = num(static_cast<uint32_t>(all.size()));
    for (const std::string& one : all) s += str(one);
    return s;
}
// What a game update may add to every element. A test sets it for the files it makes.
struct Added {
    size_t parts = 0, strings = 0;
    std::string flags;
};
Added added;

std::string element(const Texts& classes, const Texts& children = {}, const Texts& names = {"", "", "", "", ""}, const std::string& flags = "\1\0\6"s,
                    const Texts& attributes = {}) {
    std::string s = list(classes);
    s += children.empty() ? '\0' : '\1';
    if (!children.empty()) s += num(static_cast<uint32_t>(children.size()));
    for (const std::string& child : children) s += '\1' + child;
    s += attributes.empty() ? '\0' : '\1';   // the first of the seven optional parts
    if (!attributes.empty()) s += num(static_cast<uint32_t>(attributes.size() / 2));
    for (const std::string& one : attributes) s += str(one);
    s += std::string(6 + added.parts, '\0');
    for (const std::string& name : names) s += str(name);
    return s + std::string(4 * added.strings, '\0') + num(0) + flags + added.flags;
}
std::string end(const std::string& path) { return str(path) + std::string(5, '\0'); }

std::string lastGroup(const std::string& id = "KeyGuideWrap") { return element({"minigame-right-keyguide-wrap"}, {}, {id, "", "", "", ""}); }
std::string column(size_t children = 3, const std::string& last = lastGroup()) {
    Texts groups;
    for (size_t i = 1; i < children; ++i) groups.push_back(element({"group"}, {element({"hint"})}));
    if (children) groups.push_back(last);
    return element({"keyguide-list-wrap", "minigame-keyguide-list-wrap"}, groups, {"", "", "", "", ""}, "\1\0\6"s,
                   {"keymap-groupname", "CardMiniGamePanel", "selector-show-layer-list", ".cpp-show-layer"});
}
std::string table(const std::string& path, const Texts& columns = {column()}) {
    return "\1"s + element({"body"}, columns, {"Cardbody", "", "", "", ""}) + list({path + "#style", "UI/GameCommon.css"}) + end(path);
}

std::string label(const std::string& id = "KeyGuideButtonText") {
    return element({"cpp-able-layer", "font-text-sub-white", "keyguide-disable-text", "keyguide-label"}, {}, {id, "", "", "", ""});
}
std::string button(const std::string& name, size_t children = 4, const std::string& lastClass = "keyguide-set", const std::string& text = label()) {
    Texts parts;
    for (size_t i = 2; i < children; ++i) parts.push_back(element({"part"}, {element({"inside"})}));
    if (children > 1) parts.push_back(text);
    if (children > 0) parts.push_back(element({"keyguide-icon-wrap"}, {element({"icon"})}));
    return element({"cpp-keyguide", "keyguide", lastClass}, {element({}, parts, {"KeyGuideButtonSetBgWrap", "", "", "", ""})},
                   {"KeyGuideButtonWidget", "", "KeyGuide." + name + "Button", name + "Button", "UIGamePlayControl_Common_KeyGuideButton"}, "\4\0\6"s);
}
std::string component(const std::string& name, const std::string& content) {   // the content comes before the name
    return "\0"s + num(1) + '\1' + content + num(0) + str(name) + list({"first-user", "second-user"});
}
std::string left() { return component("CoinLeftKeyGuide", button("CoinLeftKeyGuide")); }
std::string right() { return component("CoinRightKeyGuide", button("CoinRightKeyGuide")); }
std::string dialog() { return component("CoinRightKeyGuide_DialogSequencer", button("CoinRightKeyGuide")); }   // the same button in another component
std::string rows(const std::string& components, const std::string& path = kRowsPath) {   // a file of components has no root element: the first byte is 0
    return "\0\0\0\0\0"s + list({"UI/GameMain/template/Gauge.thtml"}) + components + end(path);
}

// The file with `added` put after the child count that ends at `at`, and the count one bigger.
std::string inserted(std::string file, size_t at, const std::string& added) {
    ++file[at - 4];
    return file.insert(at, added);
}
size_t after(const std::string& file, const std::string& what, size_t from = 0) {
    const size_t at = file.find(what, from);
    return at == std::string::npos ? at : at + what.size();
}
std::string small(std::string s) {
    for (char& c : s)
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + 32);
    return s;
}
size_t columnCount(const std::string& file) { return after(file, str("minigame-keyguide-list-wrap") + '\1') + 4; }

// True if `out` is `in` plus `added` somewhere, with the child count right before it one bigger.
bool onlyInserted(std::string_view in, std::string_view out, std::string_view added) {
    if (out.size() != in.size() + added.size()) return false;
    const size_t at = out.find(added);
    if (at == out.npos || at < 4) return false;
    uint32_t was, now;
    std::memcpy(&was, in.data() + at - 4, 4);
    std::memcpy(&now, out.data() + at - 4, 4);
    return now == was + 1 && out.substr(0, at - 4) == in.substr(0, at - 4) && out.substr(at + added.size()) == in.substr(at);
}

// Memory between two pages that cannot be read: a read outside the file stops the tests.
class Fence {
public:
    explicit Fence(size_t most) : size_((most + kPage - 1) / kPage * kPage) {
        all_ = static_cast<char*>(VirtualAlloc(nullptr, size_ + 2 * kPage, MEM_RESERVE, PAGE_NOACCESS));
        VirtualAlloc(all_ + kPage, size_, MEM_COMMIT, PAGE_READWRITE);
    }
    ~Fence() { VirtualFree(all_, 0, MEM_RELEASE); }
    Fence(const Fence&) = delete;
    Fence& operator=(const Fence&) = delete;
    char* atEnd(std::string_view file) { return put(all_ + kPage + size_ - file.size(), file); }
    char* atStart(std::string_view file) { return put(all_ + kPage, file); }

private:
    static constexpr size_t kPage = 4096;
    static char* put(char* to, std::string_view file) {
        if (!file.empty()) std::memcpy(to, file.data(), file.size());
        return to;
    }
    size_t size_;
    char* all_;
};

// Cuts the file to every step-th length: never patched, never read outside.
void checkCut(const std::string& file, size_t step) {
    Fence fence(file.size());
    size_t patched = 0;
    const auto cut = [&](size_t n) {
        const std::string_view part = std::string_view(file).substr(0, n);
        patched += patchMarkup({fence.atEnd(part), n}, kAll).has_value();
        patched += patchMarkup({fence.atStart(part), n}, kAll).has_value();
    };
    for (size_t n = 0; n < file.size(); n += step) cut(n);
    for (size_t n = file.size() - std::min<size_t>(file.size(), 64); n < file.size(); ++n) cut(n);   // near the end every length
    CHECK_EQ(patched, 0);
    CHECK(patchMarkup({fence.atEnd(file), file.size()}, kAll).has_value());
}

// Changes a few bytes, mostly where the patch looks: refused, or patched with nothing else touched.
void checkDamaged(const std::string& file, const std::string& added, const std::vector<size_t>& places, int times) {
    Fence fence(file.size());
    char* data = fence.atEnd(file);
    const std::string_view view(data, file.size());
    Rng rng{20261222};
    int patched = 0, refused = 0;
    for (int i = 0; i < times; ++i) {
        std::vector<size_t> touched;
        for (uint32_t n = 1 + rng.below(4); n; --n) {
            size_t at = rng.below(static_cast<uint32_t>(file.size()));
            if (const uint32_t pick = rng.below(static_cast<uint32_t>(places.size()) + 1); pick < places.size())
                at = std::min(file.size() - 1, places[pick] - std::min<size_t>(places[pick], 48) + rng.below(96));
            data[at] = rng.below(2) ? static_cast<char>(rng.below(256)) : static_cast<char>(data[at] ^ (1 << rng.below(8)));
            touched.push_back(at);
        }
        const std::optional<std::string> out = patchMarkup(view, kAll);
        if (!out) ++refused;
        else if (++patched; !CHECK(onlyInserted(view, *out, added))) return;
        for (size_t at : touched) data[at] = file[at];
    }
    CHECK(patched > 0);
    CHECK(refused > 0);
}

// --- the game's own files ---
std::optional<std::string> gameFile(const std::string& name) {   // nothing: RG_GAME_FILES is not set
    const char* folder = std::getenv("RG_GAME_FILES");
    if (!folder || !*folder) return std::nullopt;
    std::string data;
    std::FILE* f = std::fopen((std::string(folder) + "/" + name).c_str(), "rb");
    if (!CHECK(f)) return data;
    char part[65536];
    while (const size_t n = std::fread(part, 1, sizeof part, f)) data.append(part, n);
    std::fclose(f);
    return data;
}
struct RealTable {
    const char* name;
    MarkupKind kind;
    uint8_t bit;
    const char* mark;
    size_t size;
};
const RealTable kRealTables[] = {{"cardminigameview_game.uibinary", MarkupKind::Duo, kDuo, "rg-duo", 47719},
                                 {"jitgottaengminigameview_game.uibinary", MarkupKind::FiveCard, kFive, "rg-five", 51593},
                                 {"diceminigameview_game.uibinary", MarkupKind::Dice, kDice, "rg-dice", 34028}};
const char kNoFiles[] = "RG_GAME_FILES is not set";

}  // namespace

// --- tables ---

TEST(table_gets_its_mark) {
    const struct { const char* path; const char* mark; MarkupKind kind; uint8_t bit; } all[] = {
        {kCardPath, "rg-duo", MarkupKind::Duo, kDuo}, {kJitgoPath, "rg-five", MarkupKind::FiveCard, kFive}, {kDicePath, "rg-dice", MarkupKind::Dice, kDice}};
    for (const auto& one : all) {
        const std::string file = table(one.path);
        CHECK_EQ(markupKind(file), one.kind);
        for (uint8_t games : {kAll, one.bit}) {
            const auto out = patchMarkup(file, games);
            if (!CHECK(out)) continue;
            CHECK(*out == inserted(file, columnCount(file), markBytes(one.mark)));
            CHECK(onlyInserted(file, *out, markBytes(one.mark)));
        }
        CHECK(!patchMarkup(file, static_cast<uint8_t>(~one.bit)));   // this game is switched off
        CHECK(!patchMarkup(file, 0));
    }
}

TEST(other_files_are_left_alone) {
    CHECK_EQ(markupKind(table(kSixLoPath)), MarkupKind::Other);
    CHECK(!patchMarkup(table(kSixLoPath), 0xFF));
    CHECK_EQ(markupKind(table("UI/GameMain/Play/CardMiniGameView.html2")), MarkupKind::Other);
    CHECK_EQ(markupKind(table("Old/UI/GameMain/Play/CardMiniGameView.html")), MarkupKind::Other);
    CHECK(!patchMarkup(table("UI/SystemRoot.html"), kAll));
    // A file that only mentions ours: the last path is its own.
    CHECK_EQ(markupKind(str(kCardPath) + table("UI/SystemRoot.html")), MarkupKind::Other);
    CHECK_EQ(markupKind(""), MarkupKind::Other);
    CHECK_EQ(markupKind(std::string_view()), MarkupKind::Other);
    CHECK_EQ(markupKind(std::string(100, '\0')), MarkupKind::Other);
    CHECK(!patchMarkup(std::string_view(), kAll));
    CHECK(!patchMarkup(kCardPath, kAll));
}

TEST(path_in_other_letter_case) {   // the letters alone say nothing about the kind of file
    const std::string path = small(kCardPath);
    CHECK_EQ(markupKind(table(path)), MarkupKind::Duo);
    CHECK(patchMarkup(table(path), kAll));
}

TEST(components_of_a_table_are_not_its_screen) {
    // The table's file of components ends with the same path, in the real files in small letters. Only the first byte tells them apart.
    for (const std::string& path : {std::string(kCardPath), small(kCardPath), small(kJitgoPath), small(kDicePath)}) {
        const std::string file = rows(component("PlayerInfo", element({"player"})) + column(), path);
        CHECK_EQ(markupKind(file), MarkupKind::Other);
        CHECK(!patchMarkup(file, kAll));
    }
    std::string file = rows(right());   // and the hints are ours only as components
    file[0] = '\1';
    CHECK_EQ(markupKind(file), MarkupKind::Other);
    CHECK(!patchMarkup(file, kAll));
}

TEST(table_with_a_surprise_is_refused) {
    for (size_t children : {1, 2, 4, 5, 20}) CHECK(!patchMarkup(table(kCardPath, {column(children)}), kAll));
    CHECK(!patchMarkup(table(kCardPath, {column(0)}), kAll));
    CHECK(!patchMarkup(table(kCardPath, {element({"something"})}), kAll));
    CHECK(!patchMarkup(table(kCardPath, {column(), column()}), kAll));
    CHECK(!patchMarkup(table(kCardPath, {column(), column(0)}), kAll));
    CHECK(!patchMarkup(table(kCardPath, {column(3, lastGroup("OtherWrap"))}), kAll));                   // no element to compare ours with
    CHECK(!patchMarkup(table(kCardPath, {column(3, lastGroup("OtherWrap")), lastGroup()}), kAll));   // it is in another place
    const std::string file = table(kCardPath);
    for (int byte : {-5, -3, -2, -1, 0}) {   // "has children", three high bytes of the count, "the first child is here"
        std::string bad = file;
        bad[columnCount(file) + byte] ^= 1;
        CHECK(!patchMarkup(bad, kAll));
    }
    CHECK(!patchMarkup(file + '\0', kAll));   // not the end we know
    CHECK(!patchMarkup(file + "more", kAll));
    const auto once = patchMarkup(file, kAll);
    if (!CHECK(once)) return;
    CHECK_EQ(markupKind(*once), MarkupKind::Duo);
    CHECK(!patchMarkup(*once, kAll));   // already patched
}

// --- the row template ---

TEST(row_gets_a_place_for_the_percent) {
    // Whatever the order, the place is in the component whose name follows the content.
    for (const std::string& components : {right(), left() + right() + dialog(), dialog() + right() + left(), dialog() + left() + right()}) {
        const std::string file = rows(components);
        CHECK_EQ(markupKind(file), MarkupKind::Rows);
        const auto out = patchMarkup(file, kAll);
        if (!CHECK(out)) continue;
        const std::string start = str("keyguide-set") + "\1"s + num(1) + "\1"s + num(0) + "\1"s;
        const size_t at = after(file, start, file.find(right())) + 4;
        CHECK(*out == inserted(file, at, kPercentBytes));
        CHECK(onlyInserted(file, *out, kPercentBytes));
        CHECK(!patchMarkup(*out, kAll));   // already patched
    }
}

TEST(rows_serve_every_game) {
    const std::string file = rows(left() + right() + dialog());
    for (uint8_t games : {kDuo, kFive, kDice, kAll}) CHECK(patchMarkup(file, games));
    CHECK(!patchMarkup(file, 0));      // no game is on: nothing to change
    CHECK(!patchMarkup(file, 0xF8));   // bits that are not games
}

TEST(rows_with_a_surprise_are_refused) {
    CHECK(!patchMarkup(rows(left() + dialog()), kAll));             // no such component
    CHECK(!patchMarkup(rows(left() + right() + right()), kAll));     // twice
    for (size_t children : {0, 1, 3, 5}) CHECK(!patchMarkup(rows(left() + component("CoinRightKeyGuide", button("CoinRightKeyGuide", children)) + dialog()), kAll));
    // Our component does not start the way we know: the one before it must not be taken instead.
    const std::string changed = component("CoinRightKeyGuide", button("CoinRightKeyGuide", 4, "keyguide-new"));
    CHECK(!patchMarkup(rows(dialog() + changed), kAll));
    CHECK(!patchMarkup(rows(left() + changed + dialog()), kAll));
    // No label to compare our element with, or it is only in another component.
    const std::string noLabel = component("CoinRightKeyGuide", button("CoinRightKeyGuide", 4, "keyguide-set", label("OtherText")));
    CHECK(!patchMarkup(rows(noLabel), kAll));
    CHECK(!patchMarkup(rows(left() + noLabel + dialog()), kAll));
    // The name comes after some other content.
    CHECK(!patchMarkup(rows(component("CoinRightKeyGuide", button("CoinLeftKeyGuide"))), kAll));
    CHECK(!patchMarkup(rows(dialog() + component("CoinRightKeyGuide", element({"empty"}))), kAll));
    CHECK(!patchMarkup(rows(str("CoinRightKeyGuide")), kAll));
    CHECK(!patchMarkup(rows(right()) + '\0', kAll));
}

// --- another format ---

TEST(files_in_a_new_format_are_refused) {
    CHECK(patchMarkup(table(kCardPath), kAll));
    CHECK(patchMarkup(rows(left() + right() + dialog()), kAll));
    // One more optional part, one more string, one more byte of flags.
    for (const Added& update : {Added{1, 0, ""}, Added{0, 1, ""}, Added{0, 0, "\0"s}, Added{0, 0, "\1"s}}) {
        added = update;
        const Texts files = {table(kCardPath), table(kJitgoPath), table(kDicePath), rows(right()), rows(left() + right() + dialog())};
        added = {};
        for (const std::string& file : files) {
            CHECK(markupKind(file) != MarkupKind::Other);
            CHECK(!patchMarkup(file, kAll));
        }
    }
}

TEST(every_byte_around_the_place_counts) {
    const auto check = [](const std::string& file, const std::string& known, size_t from) {
        const size_t at = file.find(known, from);
        if (!CHECK(at != std::string::npos)) return;
        CHECK(patchMarkup(file, kAll));
        for (size_t i = at; i < at + known.size(); ++i) {
            for (int change : {1, -1, 0x80}) {   // a length one too big or too small, too
                std::string bad = file;
                bad[i] = static_cast<char>(bad[i] + change);
                CHECK(!patchMarkup(bad, kAll));
            }
            if (i + 1 < at + known.size()) CHECK(!patchMarkup(std::string(file).erase(i, 1), kAll));   // the same byte may follow the last one
            if (i > at) CHECK(!patchMarkup(std::string(file).insert(i, 1, '\0'), kAll));
        }
    };
    const std::string card = table(kCardPath);
    check(card, str("minigame-keyguide-list-wrap") + "\1"s + num(3) + "\1"s, 0);
    check(card, "\1"s + lastGroup() + "\1"s + num(2) + str("keymap-groupname"), 0);
    const std::string row = rows(left() + right() + dialog());
    const size_t from = row.find(right());
    check(row, str("keyguide-set") + "\1"s + num(1) + "\1"s + num(0) + "\1"s + num(4) + "\1"s, from);
    check(row, "\1"s + label() + "\1"s + num(1) + str("keyguide-icon-wrap"), from);
    check(row, str("KeyGuideButtonWidget") + num(0) + str("KeyGuide.CoinRightKeyGuideButton") + str("CoinRightKeyGuideButton") +
                   str("UIGamePlayControl_Common_KeyGuideButton") + num(0) + "\4\0\6"s + num(0) + str("CoinRightKeyGuide"), from);
}

// --- bad input ---

TEST(small_files_cut_at_every_length) {
    for (const char* path : {kCardPath, kJitgoPath, kDicePath}) checkCut(table(path), 1);
    checkCut(rows(left() + right() + dialog()), 1);
}

TEST(small_files_damaged) {
    const std::string card = table(kCardPath), row = rows(left() + right() + dialog());
    checkDamaged(card, markBytes("rg-duo"), {columnCount(card), card.size()}, 20000);
    checkDamaged(row, kPercentBytes, {row.find(right()) + 48, row.find(str("CoinRightKeyGuide")), row.size()}, 20000);
}

// --- styles ---

TEST(css_is_exactly_this) {   // the game's file may end in the middle of a line, so ours starts with a new one
    CHECK_EQ(extraCss(),
             "\r\n.rg-lit { background-image: textureid(cd_minigame_tujeon_player_message_00); background-blend-mode: multiply; padding-left: 14px; }\r\n"
             ".rg-pct { margin-right: 8px; }\r\n"
             ".rg-check { background-color: #335b90; }\r\n"
             ".rg-call { background-color: #437732; }\r\n"
             ".rg-raise { background-color: #b3570c; }\r\n"
             ".rg-half { background-color: #967722; }\r\n"
             ".rg-allin { background-color: #a03622; }\r\n"
             ".rg-fold { background-color: #5b5b5b; }\r\n"
             ".rg-accuse { background-color: #e00f4b; }\r\n");
}

TEST(common_css_by_its_path) {
    CHECK(isCommonCss("UI/GameMain/Template/TemplateCommon.css"));
    CHECK(isCommonCss("ui/gamemain/template/templatecommon.css"));
    CHECK(isCommonCss("UI\\GameMain\\Template\\TEMPLATECOMMON.CSS"));
    CHECK(isCommonCss("TemplateCommon.css"));
    CHECK(isCommonCss("/TemplateCommon.css"));
    CHECK(!isCommonCss(nullptr));
    CHECK(!isCommonCss(""));
    CHECK(!isCommonCss("Common.css"));
    CHECK(!isCommonCss("emplateCommon.css"));
    CHECK(!isCommonCss("UI/GameMain/Template/OldTemplateCommon.css"));
    CHECK(!isCommonCss("UI/GameMain/Template/TemplateCommon.css2"));
    CHECK(!isCommonCss("UI/GameMain/Template/TemplateCommon_css"));
    CHECK(!isCommonCss("UI/TemplateCommon.css/other.css"));
}

// --- the game's own files ---

TEST(real_tables) {
    for (const RealTable& one : kRealTables) {
        const auto file = gameFile(one.name);
        if (!file) SKIP(kNoFiles);
        CHECK_EQ(file->size(), one.size);
        CHECK_EQ(markupKind(*file), one.kind);
        const auto out = patchMarkup(*file, one.bit);
        if (!CHECK(out)) continue;
        CHECK(*out == inserted(*file, columnCount(*file), markBytes(one.mark)));
        CHECK(!patchMarkup(*out, kAll));
        CHECK(!patchMarkup(*file, static_cast<uint8_t>(~one.bit)));
    }
}

TEST(real_rows) {
    const auto file = gameFile("keyguide_component_game.uibinary");
    if (!file) SKIP(kNoFiles);
    CHECK_EQ(file->size(), 190155);
    CHECK_EQ(markupKind(*file), MarkupKind::Rows);
    const auto out = patchMarkup(*file, kAll);
    if (!CHECK(out)) return;
    CHECK_EQ(out->size(), 190281);
    CHECK(*out == inserted(*file, 0x1003A + 4, kPercentBytes));   // the place that was seen working in the game
    CHECK(!patchMarkup(*out, kAll));
}

TEST(real_files_that_are_not_ours) {   // Risker's Dice, and the files of components that end with a table's path
    const struct { const char* name; size_t size; } all[] = {
        {"sixlominigameview_game.uibinary", 40456}, {"cardminigameview_component_game.uibinary", 24183}, {"diceminigameview_component_game.uibinary", 19645}};
    for (const auto& one : all) {
        const auto file = gameFile(one.name);
        if (!file) SKIP(kNoFiles);
        CHECK_EQ(file->size(), one.size);
        CHECK_EQ(markupKind(*file), MarkupKind::Other);
        CHECK(!patchMarkup(*file, 0xFF));
    }
}

TEST(real_files_cut) {
    for (const char* name : {"cardminigameview_game.uibinary", "jitgottaengminigameview_game.uibinary", "diceminigameview_game.uibinary", "keyguide_component_game.uibinary"}) {
        const auto file = gameFile(name);
        if (!file) SKIP(kNoFiles);
        if (!file->empty()) checkCut(*file, file->size() / 200);
    }
}

TEST(real_files_damaged) {
    for (const RealTable& one : kRealTables) {
        const auto file = gameFile(one.name);
        if (!file) SKIP(kNoFiles);
        if (!file->empty()) checkDamaged(*file, markBytes(one.mark), {columnCount(*file), file->size()}, 2000);
    }
    const auto file = gameFile("keyguide_component_game.uibinary");
    if (file && !file->empty()) checkDamaged(*file, kPercentBytes, {0x1003A, file->find(str("CoinRightKeyGuide")), file->size()}, 2000);
}
