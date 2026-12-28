#pragma once
// The game's own functions for its interface and its tables. Needs the running game, so there are no tests for this file: keep it thin.
#include <cstdint>

#include "game/addresses.h"
#include "own_key.h"
#include "screen.h"
#include "session.h"

namespace rg {

// A text as the game passes it around. A negative number of users: the game never frees it.
struct GameText {
    const char* text;
    uint32_t length = ~0u, hash = ~0u;   // not counted yet
    int32_t users = INT32_MIN;
    int32_t unused = 0;
};

// Functions of the game that are hooked and also called by us, see Site.
using AddRowFn = void (*)(void* screen, uint16_t* game, GameText** action, GameText** label, uint64_t off, uint64_t price, uint64_t zero);
using RowsMessageFn = void (*)(void* screen, uint16_t* game, void*, void*);   // "remove the rows" and "the phase has changed"
using PressFn = void (*)(void* table, uint32_t action);

class RealUi : public GameUi, public GameSide {
public:
    RealUi(uint8_t* exe, const Addresses&, OwnKey&);
    // The way past our own hooks; has to be set before the first message.
    AddRowFn addRowFn = nullptr;
    RowsMessageFn clearRowsFn = nullptr;
    PressFn pressFn = nullptr;

    static uint32_t rowCount(void* view);

    // GameUi. A screen and the widget of a row both have their element at the same place.
    void* root(void* view) override;
    uint16_t gameId(void* view) override;
    void* lastRow(void* view) override;
    void* find(void* element, const char* selector) override;
    void setClass(void* element, const char* name, bool on) override;
    void setText(void* element, const char* text) override;
    void addRow(void* view, const char* action, const char* label) override;
    void relabel(void* widget, const char* label) override;
    uint32_t playersShown(void* view) override;
    void clearRows(void* view) override;
    const char* autoplayAction() override;

    // GameSide
    uint32_t actionId(const char* action) override;
    void press(void* table, uint32_t action) override;
    void noteRows(void* view) override;
    bool rowsAsNoted() override;

private:
    struct Rows {   // a screen and its list of rows; the game changes the list only to add a row or to remove all
        const void *view = nullptr, *functions = nullptr, *root = nullptr, *list = nullptr, *last = nullptr;
        uint32_t count = 0;
        uint16_t game = 0;
        bool operator==(const Rows&) const = default;
    };
    static Rows look(const void* view);
    template <class F>
    F at(Site site) const { return reinterpret_cast<F>(exe_ + rva_[static_cast<size_t>(site)]); }

    uint8_t* exe_;
    decltype(Addresses::rva) rva_;
    OwnKey& key_;
    Rows noted_;
};

}  // namespace rg
