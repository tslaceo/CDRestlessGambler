#pragma once
// The table's key guide on screen: knows the rows, lights the advised one and keeps our Autoplay row there.
#include <cstdint>
#include <vector>

#include "keys.h"

namespace rg {

// What Screen needs from the game's interface; the tests use a fake one.
struct GameUi {
    virtual ~GameUi() = default;
    virtual void* root(void* view) = 0;
    virtual uint16_t gameId(void* view) = 0;
    virtual void* lastRow(void* view) = 0;
    virtual void* find(void* element, const char* selector) = 0;
    virtual void setClass(void* element, const char* name, bool on) = 0;
    virtual void setText(void* element, const char* text) = 0;
    virtual void addRow(void* view, const char* action, const char* label) = 0;
    virtual void relabel(void* widget, const char* label) = 0;
    // How many players the screen lists. 0: the game has taken the list away, and with it "View Hands", its row that is always there.
    virtual uint32_t playersShown(void* view) = 0;
    virtual void clearRows(void* view) = 0;   // removes all of them, ours too; rowsGone() is not called for it
    virtual const char* autoplayAction() = 0;   // for our row at the next table; null: autoplay is removed, there is no such row
};

enum class Language : uint8_t { English, Russian, Korean };   // of our row; English stands for all the others too

// What the caller must do:
// - Filter the messages by game id. All 16 mini-game screens get every message; only the screen whose id is in the message may reach us.
// - Each frame: frame() first, then light() or dark(), then Autoplay::step().
// - Call dark() when Kliff's move is made or his turn is over. The light of a move comes back by itself when the same rows are built again
//   (the help, another controller), and a new turn has the same rows.
// - Call light(Key::Accuse, -1) only while an opponent can be caught right now, every frame, and dark() as soon as he cannot. That light
//   never comes back by itself: the same key is also Kliff's own cheating ("Change Dice", "Hide Hand") and the next, honest opponent.
// - When the table is lost, call forget() before anything else, setAutoplay(false) and dark() included: they would touch dead rows.
class Screen {
public:
    explicit Screen(GameUi&);
    void rowsGone(void* view);    // after the game has removed the rows
    void beforeRow(void* view, const char* action, const char* label);   // just before the game adds a row; its label tells the language
    void rowAdded(void* view, const char* action, const char* label, bool off);   // just after
    void frame(uint64_t now);
    void forget();   // the table is gone, no pointer is used any more
    void setAutoplay(bool on);
    void light(Key, int percent);   // percent < 0: no number; a move or Accuse, any other key is the same as dark()
    void dark();
    const std::vector<Row>& rows() const;   // the game's own, without our Autoplay row
    unsigned stamp() const;                 // another number after every change of the rows
    uint64_t since() const;                 // when they changed: the time of the first frame that saw it
    uint16_t gameId() const;                // 0: no table
    // The game shows no keys at all, as in the scene after an accusation. Our row is not there either, so its key must do nothing.
    bool hidden() const;
    // What our row at this table does when its key is pressed. It stays the same as long as the row can be on the screen. Null: there is
    // no row, and no key turns autoplay on.
    const char* autoplayAction() const;

private:
    bool marked(void* view);
    bool ours(void* view);
    void take(void* view, bool empty);
    void changed();
    void hear(const char* label);
    void addOwnRow();
    void wipe(void* widget);
    void paint(bool on);
    void lightUp();

    GameUi& ui_;
    void* view_ = nullptr;   // the table's screen; null: not known yet, or forgotten
    uint16_t game_ = 0;
    std::vector<Row> rows_;   // the game's own rows; our Autoplay row is not among them
    unsigned stamp_ = 0;
    uint64_t now_ = 0, since_ = 0;
    bool fresh_ = false;   // the rows changed after the last frame

    const char* action_ = nullptr;   // of our row
    bool chosen_ = false;            // action_ is set
    bool autoplay_ = false;
    bool ownRowDue_ = false;    // the game removed the rows, ours has to come back
    bool justGone_ = false;     // they were removed after the last frame
    uint64_t goneAt_ = 0;       // the first frame after the last removal
    void* ownRow_ = nullptr;    // its widget
    Language language_ = Language::English;
    bool sure_ = false;         // a label at this table was in language_; else it is the one of the last table

    Key wanted_ = Key::None;    // what to light; the row may be grey or not there yet
    int percent_ = -1;
    void* lit_ = nullptr;       // the widget that is lit now
    std::vector<Key> before_;   // the set the light belongs to, once its rows are gone; empty: the set on screen or the next one
};

}  // namespace rg
