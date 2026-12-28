// The hooks, and what they tell Session. This runs inside other people's games: when anything is missing, the mod does nothing and
// the journal says so.
#include "plugin.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <MinHook.h>

#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdio>
#include <exception>
#include <optional>
#include <string_view>
#include <utility>
#include <vector>

#include "copies.h"
#include "game/addresses.h"
#include "game/class_names.h"
#include "game/game_ui.h"
#include "game/hook.h"
#include "game/image.h"
#include "game/markup.h"
#include "journal.h"
#include "own_key.h"
#include "session.h"
#include "settings_file.h"
#include "words.h"

namespace rg {

namespace {

// ---- The functions of the game that are hooked, see Site. Where a hook has nothing more to do it leaves by a jump, see takeOrPass

struct MarkupReader {   // a file in memory
    void* functions;
    uint64_t unknown[3];
    const char* data;
    uint32_t size, position;
};
static_assert(offsetof(MarkupReader, data) == 0x20 && offsetof(MarkupReader, position) == 0x2C);
struct CssText {
    char* text;
    uint32_t room, size;
};

using ParseMarkupFn = bool (*)(void* document, MarkupReader*);
using CompileCssFn = bool (*)(CssText*, const char* path, void* result, void* zero);
using UpdateTableFn = bool (*)(void* table, float seconds);
using ShowStickFn = uintptr_t (*)(void* allScreens, uint16_t* game, uint32_t order, uint32_t index, const uint8_t* stick, void* text);

struct Originals {
    ParseMarkupFn parseMarkup;
    CompileCssFn compileCss;
    ParseXmlFn parseXml;
    AddRowFn addRow;
    RowsMessageFn clearRows, phaseCards, phaseDice;
    PressFn press;
    UpdateTableFn updateTable;
    ShowStickFn showStick;
} original;

// ---- The mod's state

struct Plugin {
    Journal& journal;
    Addresses found;
    RttiNames names;
    OwnKey key;
    RealUi ui;
    Session session;
    std::atomic<bool> active = false;
    std::atomic<bool> toldCss = false;

    Plugin(Journal& opened, const Settings& settings, uint8_t* exe, const Image& image, Addresses addresses)
        : journal(opened), found(std::move(addresses)), names(image), key(settings, journal), ui(exe, found, key),
          session(ui, ui, names, journal) {}
};
// Never freed: a thread of the game may still be inside a hook when the mod stops or the game exits.
Plugin* plugin = nullptr;

At here() { return {GetTickCount64(), GetCurrentThreadId()}; }

// An exception must not get into the game's code. After one, the mod does nothing any more.
template <class F>
void guarded(F&& tell) {
    if (!plugin->active) return;
    try {
        tell(plugin->session);
    } catch (const std::exception& e) {
        plugin->active = false;
        plugin->journal.line("Stopped after an error: %s", e.what());
    } catch (...) {
        plugin->active = false;
        plugin->journal.line("Stopped after an error");
    }
}

// ---- While the game loads its screens and styles, ours are added

const char* nameOf(MarkupKind kind) {
    switch (kind) {
        case MarkupKind::Duo: return "the screen of Duo";
        case MarkupKind::FiveCard: return "the screen of Five-Card";
        case MarkupKind::Dice: return "the screen of Banker's Dice";
        case MarkupKind::Rows: return "the rows of the key guide";
        case MarkupKind::Other: break;
    }
    return "?";
}

bool wanted(MarkupKind kind) {
    const auto on = [](Game game) { return (plugin->found.games >> static_cast<int>(game) & 1) != 0; };
    switch (kind) {
        case MarkupKind::Duo: return on(Game::Duo);
        case MarkupKind::FiveCard: return on(Game::FiveCard);
        case MarkupKind::Dice: return on(Game::Dice);
        case MarkupKind::Rows: return true;
        case MarkupKind::Other: break;
    }
    return false;
}

std::string patched(std::string_view file, MarkupKind kind) noexcept {   // empty: leave the file alone
    try {
        if (!wanted(kind)) return {};
        std::optional<std::string> result = patchMarkup(file, plugin->found.games);
        if (result) return std::move(*result);
        plugin->journal.line("Markup: %s (%zu bytes): place not found, left alone", nameOf(kind), file.size());
    } catch (...) {
        // Out of memory. The game's own file will do.
    }
    return {};
}

std::optional<bool> onParseMarkup(void* document, MarkupReader* reader) {   // nullopt: the file is left alone, see takeOrPass
    if (!plugin->active || !reader->data || !reader->size) return {};
    const std::string_view file(reader->data, reader->size);
    const MarkupKind kind = markupKind(file);
    const std::string changed = patched(file, kind);
    if (changed.empty()) return {};
    reader->data = changed.data();   // the game copies what it needs
    reader->size = static_cast<uint32_t>(changed.size());
    const bool good = original.parseMarkup(document, reader);
    reader->data = file.data();
    reader->size = static_cast<uint32_t>(file.size());
    plugin->journal.line("Markup: %s, %zu -> %zu bytes%s", nameOf(kind), file.size(), changed.size(), good ? "" : ", THE GAME COULD NOT READ IT");
    return good;
}

std::string withOurStyles(const CssText& css) noexcept {   // empty: leave the text alone
    try {
        std::string text(css.text, css.size);
        while (!text.empty() && !text.back()) text.pop_back();   // the game's text ends with zeros
        return text.append(extraCss());
    } catch (...) {
        return {};
    }
}

std::optional<bool> onCompileCss(CssText* css, const char* path, void* result, void* zero) {
    if (!plugin->active || !css->text || !css->size || !path || !isCommonCss(path)) return {};
    std::string text = withOurStyles(*css);
    if (text.empty()) return {};
    const CssText was = *css;
    css->text = text.data();
    css->size = static_cast<uint32_t>(text.size());
    css->room = css->size + 1;
    const bool good = original.compileCss(css, path, result, zero);
    *css = was;
    if (!good || !plugin->toldCss.exchange(true))   // more than a hundred screens use this file, and each compiles it anew
        plugin->journal.line("Styles: %s, %u -> %zu bytes%s", path, was.size, text.size(), good ? "" : ", THE GAME COULD NOT READ IT");
    return good;
}

// The game reads its key map long before the first table. All its other .xml files come here too, maybe on several threads.
std::optional<void*> onParseXml(void* document, void* result, XmlText* xml, uint8_t flags, void* error) {
    if (!plugin->active) return {};
    return plugin->key.parse(original.parseXml, document, result, xml, flags, error);
}

// ---- The interface's messages. Every one goes to the screens of all mini-games, with the id of the game it is for.

const char* textOf(GameText** text) { return text && *text && (*text)->text ? (*text)->text : ""; }

void onAddRow(void* screen, uint16_t* game, GameText** action, GameText** label, uint64_t off, uint64_t price, uint64_t zero) {
    const uint16_t id = *game;
    if (id != plugin->ui.gameId(screen)) [[clang::musttail]] return original.addRow(screen, game, action, label, off, price, zero);
    guarded([&](Session& s) { s.beforeRow(screen, id, textOf(action), textOf(label), here()); });
    const uint32_t before = RealUi::rowCount(screen);
    original.addRow(screen, game, action, label, off, price, zero);
    if (RealUi::rowCount(screen) <= before) return;   // the game had a reason not to add it
    guarded([&](Session& s) { s.rowAdded(screen, id, textOf(action), textOf(label), static_cast<uint8_t>(off) != 0, here()); });
}

// All three remove the rows of this screen.
template <RowsMessageFn Originals::*message>
void onRowsMessage(void* screen, uint16_t* game, void* c, void* d) {
    const uint16_t id = *game;
    (original.*message)(screen, game, c, d);
    if (id == plugin->ui.gameId(screen)) guarded([&](Session& s) { s.rowsGone(screen, id, here()); });
}

// ---- The table

void onPress(void* table, uint32_t action) {
    guarded([&](Session& s) { s.pressed(table, action, here()); });
    [[clang::musttail]] return original.press(table, action);
}

bool onUpdateTable(void* table, float seconds) {
    guarded([&](Session& s) { s.updating(table, here()); });
    const bool result = original.updateTable(table, seconds);
    guarded([&](Session& s) { s.frame(table, here()); });
    return result;
}

uintptr_t onShowStick(void* allScreens, uint16_t* game, uint32_t order, uint32_t index, const uint8_t* stick, void* text) {
    guarded([&](Session& s) { s.stickShown(*game, order, index, stick, here()); });
    [[clang::musttail]] return original.showStick(allScreens, game, order, index, stick, text);
}

// ---- Start and stop

struct Hook {
    Site site;
    void* ours;
    void** original;   // where the way to the game's function goes
};
template <class F>
Hook hook(Site site, F ours, F* original) { return {site, reinterpret_cast<void*>(ours), reinterpret_cast<void**>(original)}; }

const Hook kHooks[] = {
    hook<ParseMarkupFn>(Site::ParseMarkup, takeOrPass<onParseMarkup, &original.parseMarkup>, &original.parseMarkup),
    hook<CompileCssFn>(Site::CompileCss, takeOrPass<onCompileCss, &original.compileCss>, &original.compileCss),
    hook<AddRowFn>(Site::AddRow, onAddRow, &original.addRow),
    hook<RowsMessageFn>(Site::ClearRows, onRowsMessage<&Originals::clearRows>, &original.clearRows),
    hook<RowsMessageFn>(Site::PhaseCards, onRowsMessage<&Originals::phaseCards>, &original.phaseCards),
    hook<RowsMessageFn>(Site::PhaseDice, onRowsMessage<&Originals::phaseDice>, &original.phaseDice),
    hook<PressFn>(Site::Press, onPress, &original.press),
    hook<UpdateTableFn>(Site::UpdateTable, onUpdateTable, &original.updateTable),
    hook<ShowStickFn>(Site::ShowStick, onShowStick, &original.showStick),
};

// Other mods look for their places while the game starts. Some remember the first bytes there, prepare, and give up if the bytes have
// changed by then: our jump in ParseMarkup took the map away from Map Overlays Framework. So they go first, and our hooks go on top.
// There is time: the game reads its key map 7 seconds after the start or later, its styles and screens after 11.
constexpr DWORD kOthersFirst = 3000;   // milliseconds

// All or none. What only one game needs may be missing: that game is off then.
bool setHooks(uint8_t* exe) {
    const auto failed = [](const char* what, const char* why) {
        plugin->journal.line("Nothing is changed: %s: %s", what, why);
        return false;
    };
    if (const MH_STATUS status = MH_Initialize(); status != MH_OK) return failed("MinHook", MH_StatusToString(status));
    for (const Hook& hook : kHooks) {
        const uint32_t rva = plugin->found.rva[static_cast<size_t>(hook.site)];
        if (!rva) continue;
        const char* const why = createHook(exe + rva, hook.ours, hook.original);
        if (!why) continue;
        MH_Uninitialize();   // none of them is on yet
        return failed(nameOf(hook.site), why);
    }
    plugin->ui.addRowFn = original.addRow;
    plugin->ui.clearRowsFn = original.clearRows;
    plugin->ui.pressFn = original.press;
    plugin->active = true;
    if (const MH_STATUS status = MH_EnableHook(MH_ALL_HOOKS); status != MH_OK) {
        plugin->active = false;
        MH_DisableHook(MH_ALL_HOOKS);
        return failed("setting the hooks", MH_StatusToString(status));
    }
    return true;
}

// Apart from the others: without this one only autoplay has another key.
void hookKeyMap(uint8_t* exe) {
    const uint32_t rva = plugin->found.rva[static_cast<size_t>(Site::ParseXml)];
    if (!rva) return plugin->key.missing("the place where the game reads its key map was not found");
    const ParseXmlFn ours = takeOrPass<onParseXml, &original.parseXml>;
    const char* why = createHook(exe + rva, reinterpret_cast<void*>(ours), reinterpret_cast<void**>(&original.parseXml));
    if (!why)
        if (const MH_STATUS status = MH_EnableHook(exe + rva); status != MH_OK) why = MH_StatusToString(status);
    if (why) plugin->key.missing(why);
}

std::wstring fileOf(HMODULE module) {
    std::wstring path(32768, L'\0');   // room for the longest path Windows has
    path.resize(GetModuleFileNameW(module, path.data(), static_cast<DWORD>(path.size())));
    return path;
}

std::string versionOf(const std::wstring& file) {
    std::vector<uint8_t> info(GetFileVersionInfoSizeW(file.c_str(), nullptr));
    VS_FIXEDFILEINFO* fixed = nullptr;
    UINT size = 0;
    if (info.empty() || !GetFileVersionInfoW(file.c_str(), 0, static_cast<DWORD>(info.size()), info.data()) ||
        !VerQueryValueW(info.data(), L"\\", reinterpret_cast<void**>(&fixed), &size) || size < sizeof *fixed)
        return "unknown";
    char text[48];
    std::snprintf(text, sizeof text, "%u.%u.%u.%u", unsigned{HIWORD(fixed->dwFileVersionMS)}, unsigned{LOWORD(fixed->dwFileVersionMS)},
                  unsigned{HIWORD(fixed->dwFileVersionLS)}, unsigned{LOWORD(fixed->dwFileVersionLS)});
    return text;
}

std::string utf8(std::wstring_view text) {
    const int length = static_cast<int>(text.size());
    std::string result(WideCharToMultiByte(CP_UTF8, 0, text.data(), length, nullptr, 0, nullptr, nullptr), '\0');
    WideCharToMultiByte(CP_UTF8, 0, text.data(), length, result.data(), static_cast<int>(result.size()), nullptr, nullptr);
    return result;
}

// Today's date, for the times in the other lines, and which build this is: the name of its file, without the folder, and its time.
void tellBuild(Journal& journal) {
    HMODULE own = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCWSTR>(&plugin), &own);
    const std::wstring path = fileOf(own);
    WIN32_FILE_ATTRIBUTE_DATA file{};
    SYSTEMTIME now{}, utc{}, built{};
    GetLocalTime(&now);
    if (GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &file) && FileTimeToSystemTime(&file.ftLastWriteTime, &utc))
        SystemTimeToTzSpecificLocalTime(nullptr, &utc, &built);
    journal.line("%04d-%02d-%02d. %s of %04d-%02d-%02d %02d:%02d:%02d", now.wYear, now.wMonth, now.wDay,
                 utf8(std::wstring_view(path).substr(path.rfind(L'\\') + 1)).c_str(), built.wYear, built.wMonth, built.wDay, built.wHour,
                 built.wMinute, built.wSecond);
}

std::string joined(const std::vector<std::string>& names) {
    std::string all;
    for (const std::string& name : names) all += (all.empty() ? "" : ", ") + name;
    return all;
}

void tellFound(long long ms, const std::string& exeVersion) {
    const Addresses& found = plugin->found;
    std::string places;
    for (size_t i = 0; i < found.rva.size(); ++i) {
        char one[48];
        std::snprintf(one, sizeof one, " %s %X", nameOf(static_cast<Site>(i)), found.rva[i]);
        if (found.rva[i]) places += one;
    }
    plugin->journal.line("Searched the exe for %lld ms. Found:%s", ms, places.empty() ? " nothing" : places.c_str());
    if (!found.fromFile.empty())
        plugin->journal.line("Changed by another mod: %s. Taken from the game's file instead", joined(found.fromFile).c_str());
    if (!found.missing.empty()) {
        plugin->journal.line("Not found: %s", joined(found.missing).c_str());
        plugin->journal.line("%s", whyMissing(exeVersion, found.file).c_str());
    }
    if (!found.usable) return plugin->journal.line("Nothing is changed: the game runs as without the mod");
    std::string on, off;
    for (const Game game : {Game::Duo, Game::FiveCard, Game::Dice}) {
        std::string& list = found.games >> static_cast<int>(game) & 1 ? on : off;
        list += (list.empty() ? "" : ", ") + std::string(nameOf(game));
    }
    plugin->journal.line("Games: %s%s%s", on.c_str(), off.empty() ? "" : ". Off: ", off.c_str());
}

}  // namespace

bool startPlugin(const std::wstring& dir) {
    if (plugin) return false;   // once in the life of this module
    const std::wstring exeFile = fileOf(nullptr);
    const std::string exeVersion = versionOf(exeFile);
    Journal& journal = *new Journal;        // stays as long as Plugin
    journal.open(dir, exeVersion);   // before anything that can go wrong; the mod works without a journal too
    tellBuild(journal);
    const Settings settings = loadSettings(dir, journal);

    auto* const exe = reinterpret_cast<uint8_t*>(GetModuleHandleW(nullptr));
    const auto start = std::chrono::steady_clock::now();
    const Image image = moduleImage(exe);
    Addresses found = resolve(image, [&](std::vector<uint8_t>& storage, Image& file) { return fileImage(exeFile.c_str(), storage, file); });
    const auto took = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start);

    plugin = new Plugin(journal, settings, exe, image, std::move(found));
    tellFound(took.count(), exeVersion);
    if (!plugin->found.usable) return false;
    Sleep(kOthersFirst);
    if (oldCopy()) {   // it has come while this one was waiting. One that comes later finds our hooks, and turns itself off
        journal.line("Nothing is changed: 1.0.0 of this mod is in the game too. Remove it: only one copy can work");
        return false;
    }
    if (!setHooks(exe)) return false;
    if (settings.autoplay) hookKeyMap(exe);
    plugin->journal.line("The hooks are set");
    return true;
}

// Threads of the game may be inside a hook right now. They finish there: neither this module nor the ways to the game's functions
// are ever freed.
void stopPlugin() {
    if (!plugin || !plugin->active.exchange(false)) return;
    const MH_STATUS status = MH_DisableHook(MH_ALL_HOOKS);
    plugin->journal.line("Stopped, the hooks are off: %s", MH_StatusToString(status));
}

}  // namespace rg
