#pragma once
// Everything between the hooks and the player: which of the world's tables is Kliff's, when it is gone, and who presses what.
// The hooks in plugin.cpp only hand over what the game does; nothing here knows an address in the exe.
#include <array>
#include <atomic>
#include <cstdint>
#include <optional>
#include <vector>

#include "autoplay.h"
#include "player.h"
#include "screen.h"
#include "table/reader.h"

namespace rg {

class Journal;

// What Session needs from the game besides GameUi and ClassNames; the tests use a fake one.
struct GameSide {
    virtual ~GameSide() = default;
    virtual uint32_t actionId(const char* action) = 0;       // the number the table knows an action by
    virtual void press(void* table, uint32_t action) = 0;    // like a press of the key, but past our own hook
    // The game can remove a screen's rows, or the whole screen, without the message we listen to.
    virtual void noteRows(void* view) = 0;                   // remember the rows as they are now
    virtual bool rowsAsNoted() = 0;                          // false: something has changed since. Safe with a screen that is no more
};

struct At {   // when and where something happens
    uint64_t ms;
    uint32_t thread;
};

class Session {
public:
    Session(GameUi&, GameSide&, const ClassNames&, Journal&);

    // Messages to a mini-game's screen. All 16 screens get every message; `game` is the id in the message.
    void rowsGone(void* view, uint16_t game, At);     // after the game has removed the rows
    void beforeRow(void* view, uint16_t game, const char* action, const char* label, At);
    void rowAdded(void* view, uint16_t game, const char* action, const char* label, bool off, At);

    // Every frame, for every table in the world.
    void updating(void* table, At);                   // before the game updates the table
    void stickShown(uint16_t game, uint32_t order, uint32_t index, const uint8_t* stick, At);
    void frame(void* table, At);                      // after

    void pressed(void* table, uint32_t action, At);   // before the game gets the player's key

private:
    bool ownThread(At);
    bool heard(void* view, uint16_t game, At);
    uint64_t silentFor(At) const;
    void note(void* view, uint16_t game);
    void dropDeadRows();
    void sitDown(void* table);
    void stop();
    void lost(const char* why);
    std::vector<ListedAction> pressable(uint64_t now);
    void press(Key);
    uint32_t idOf(Key);
    void tellAutoplay();

    GameUi& ui_;
    GameSide& game_;
    const ClassNames& names_;
    Journal& journal_;
    Screen screen_;
    Autoplay autoplay_;
    ShownSticks sticks_;
    std::optional<Player> player_;           // for table_
    void* view_ = nullptr;                   // the screen that Screen has taken. Only handed back to GameSide

    std::atomic<void*> table_ = nullptr;     // Kliff's table. Read only while the game itself is busy with it
    bool updating_ = false;                  // the game is updating it right now
    std::atomic<uint64_t> lastFrame_ = 0;    // of table_
    TableView last_{};                       // and what it showed then

    std::atomic<uint32_t> thread_ = 0;       // the one that brings the messages; 0: none yet
    std::atomic<bool> toldThread_ = false;
    std::array<uint32_t, static_cast<size_t>(Key::Other)> ids_{};
    bool toldAutoplay_ = false;              // on or off, as the journal has it
    uint64_t oddSince_ = 0;                  // since when the rows and the table's list have not matched; 0: they do
    unsigned toldOdd_ = 0;                   // the rows for which the journal already says so
};

}  // namespace rg
