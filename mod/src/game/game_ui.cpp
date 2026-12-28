#include "game/game_ui.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <cstddef>
#include <cstring>

namespace rg {

namespace {

// A mini-game's screen.
constexpr size_t kRoot = 0x8;         // -> its element; also in the widget of a row
constexpr size_t kGame = 0x158;       // the id of its game, 16 bits
constexpr size_t kRows = 0x180;       // -> pointers to the widgets of the rows
constexpr size_t kRowCount = 0x188;
constexpr size_t kPlayerCount = 0x1D8;   // of the list of the players

constexpr size_t kClasses = 0x20;     // in an element: -> its list of css classes

template <class T>
T read(const void* object, size_t offset) {
    T value;
    std::memcpy(&value, static_cast<const uint8_t*>(object) + offset, sizeof value);
    return value;
}

// Fails instead of crashing when the memory is no more.
bool readSafely(const void* from, void* to, size_t size) {
    SIZE_T got = 0;
    return ReadProcessMemory(GetCurrentProcess(), from, to, size, &got) && got == size;
}

// What the search for an element by its css selector takes and gives back.
struct Query {
    void* root;
    GameText* selector;
    uint64_t one = 1;
    uint8_t firstOnly = 1, flag = 1;
    uint8_t unused[6]{};
};
static_assert(offsetof(Query, flag) == 0x19);
struct Found {
    void** elements;
    uint32_t count = 0, room = 10;
    void* own[10]{};
};

}  // namespace

RealUi::RealUi(uint8_t* exe, const Addresses& addresses, OwnKey& key) : exe_(exe), rva_(addresses.rva), key_(key) {}

uint32_t RealUi::rowCount(void* view) { return read<uint32_t>(view, kRowCount); }

void* RealUi::root(void* view) { return read<void*>(view, kRoot); }

uint16_t RealUi::gameId(void* view) { return read<uint16_t>(view, kGame); }

void* RealUi::lastRow(void* view) {
    const auto rows = read<void**>(view, kRows);
    const uint32_t count = rowCount(view);
    return rows && count ? rows[count - 1] : nullptr;
}

void* RealUi::find(void* element, const char* selector) {
    GameText text{selector};
    Query query{element, &text};
    Found found{};
    found.elements = found.own;
    at<void (*)(Query*, Found*)>(Site::FindElement)(&query, &found);
    return found.count ? found.elements[0] : nullptr;
}

void RealUi::setClass(void* element, const char* name, bool on) {
    void* const classes = read<void*>(element, kClasses);
    if (!classes) return;
    uint32_t id = 0;
    at<void* (*)(uint32_t*, const char*, uint32_t, uint32_t)>(Site::ClassId)(&id, name, 1, 0x2FFFF);   // the same numbers as in the game
    at<void (*)(void*, uint32_t*)>(on ? Site::AddClass : Site::RemoveClass)(classes, &id);
}

void RealUi::setText(void* element, const char* text) {
    at<void (*)(void*, const char*, uint8_t, uint8_t)>(Site::SetText)(element, text, 0, 6);
}

void RealUi::addRow(void* view, const char* action, const char* label) {
    uint16_t game = gameId(view);
    GameText actionText{action}, labelText{label};   // the game copies both
    GameText *actionAt = &actionText, *labelAt = &labelText;
    constexpr uint64_t kNoPrice = ~uint64_t{0};      // 0 would show a coin and "0"
    addRowFn(view, &game, &actionAt, &labelAt, 0, kNoPrice, 0);
}

void RealUi::relabel(void* widget, const char* label) { at<void (*)(void*, const char*)>(Site::SetRowLabel)(widget, label); }

uint32_t RealUi::playersShown(void* view) { return read<uint32_t>(view, kPlayerCount); }

void RealUi::clearRows(void* view) {
    uint16_t game = gameId(view);
    clearRowsFn(view, &game, nullptr, nullptr);
}

const char* RealUi::autoplayAction() { return key_.action(); }

uint32_t RealUi::actionId(const char* action) { return at<uint32_t (*)(const char*)>(Site::ActionId)(action); }

void RealUi::press(void* table, uint32_t action) { pressFn(table, action); }

RealUi::Rows RealUi::look(const void* view) {
    uint8_t screen[kRowCount + sizeof(uint32_t)];
    if (!view || !readSafely(view, screen, sizeof screen)) return {};
    Rows rows{view, read<const void*>(screen, 0), read<const void*>(screen, kRoot), read<const void*>(screen, kRows), nullptr,
              read<uint32_t>(screen, kRowCount), read<uint16_t>(screen, kGame)};
    if (rows.count && !readSafely(static_cast<void* const*>(rows.list) + (rows.count - 1), &rows.last, sizeof rows.last)) return {};
    return rows;
}

void RealUi::noteRows(void* view) { noted_ = look(view); }

bool RealUi::rowsAsNoted() { return noted_.view && look(noted_.view) == noted_; }

}  // namespace rg
