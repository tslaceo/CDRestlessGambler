#include "session.h"

#include <algorithm>
#include <cstring>

#include "journal.h"
#include "table/codes.h"
#include "words.h"

namespace rg {

namespace {

// The game tells when a table ends: the phase GameEnd, or Kliff's seat is empty. When a save is loaded at a table, nobody tells
// anything: its frames stop, and whatever comes next may come on another thread. So, after this many milliseconds without a frame:
constexpr uint64_t kSilence = 2000;   // a message on any thread is heard and tells the interface's thread, and another table takes over
constexpr uint64_t kPause = 10'000;   // autoplay goes off
// Some phases take up to 5.1 s to begin, so a round that simply goes on loses nothing. Anything else at the old address, also the same
// table between two rounds, counts as a new one: it cannot be told from a new sitting, and there autoplay must not press Start.
constexpr uint64_t kOdd = 1000;       // the rows and the table's list change within a frame or two of each other

// The two places in a table that are the same for all kinds of tables, or are needed before it can be read.
uint16_t gameIdOf(const void* table) {   // +88 -> the game this table belongs to, its id is at +8
    const char* game;
    std::memcpy(&game, static_cast<const char*>(table) + 0x88, sizeof game);
    uint16_t id = 0;
    if (game) std::memcpy(&id, game + 0x8, sizeof id);
    return id;
}
bool handsOnTable(const void* table) { return static_cast<const uint8_t*>(table)[0x10B] != 0; }   // the players lay all their sticks down

// Kliff has the order 0. At the end of the game the table lives on for a while.
bool kliffPlays(const TableView& view) {
    return view.me >= 0 && view.seats[view.me].here && view.seats[view.me].order == 0 && view.phase != Phase::GameEnd;
}

const ListedAction* find(const std::vector<ListedAction>& actions, uint32_t action) {
    const auto found = std::ranges::find(actions, action, &ListedAction::action);
    return found == actions.end() ? nullptr : &*found;
}

}  // namespace

Session::Session(GameUi& ui, GameSide& game, const ClassNames& names, Journal& journal)
    : ui_(ui), game_(game), names_(names), journal_(journal), screen_(ui) {}

// ---- The interface's messages

void Session::rowsGone(void* view, uint16_t game, At at) {
    if (!heard(view, game, at)) return;
    screen_.rowsGone(view);
    note(view, game);
}

void Session::beforeRow(void* view, uint16_t game, const char* action, const char* label, At at) {
    if (!heard(view, game, at)) return;
    dropDeadRows();
    screen_.beforeRow(view, action, label);
    note(view, game);
}

void Session::rowAdded(void* view, uint16_t game, const char* action, const char* label, bool off, At at) {
    if (!heard(view, game, at)) return;
    screen_.rowAdded(view, action, label, off);
    note(view, game);
}

bool Session::heard(void* view, uint16_t game, At at) {
    if (!view || ui_.gameId(view) != game) return false;
    const uint64_t silence = silentFor(at);
    if (!table_ || silence > kSilence) thread_ = at.thread;
    if (silence > kPause && autoplay_.on()) stop();
    return ownThread(at);
}

uint64_t Session::silentFor(At at) const {
    const uint64_t last = lastFrame_;
    return table_ && at.ms > last ? at.ms - last : 0;   // another thread may have read the clock before the last frame
}

// The table and the interface have always run on one thread. If that changes, nothing here may be touched from the other one.
bool Session::ownThread(At at) {
    const uint32_t own = thread_;
    if (at.thread == own) return true;
    if (own && !toldThread_.exchange(true)) journal_.line("Called on thread %u, but the interface is on thread %u: nothing is done there", at.thread, own);
    return false;
}

void Session::note(void* view, uint16_t game) {
    if (screen_.gameId() != game) return;   // Screen did not want it: a screen without our mark
    view_ = view;
    game_.noteRows(view);
}

void Session::dropDeadRows() {
    if (screen_.gameId() && !game_.rowsAsNoted()) screen_.forget();
}

// ---- The table

void Session::updating(void* table, At at) {
    if (table_ && table == table_ && at.thread == thread_) updating_ = true;
}

// During the bets of Five-Card the game picks one stick of each opponent and shows it. The same function also shows all the hands
// when they are laid down, the folded ones too.
void Session::stickShown(uint16_t game, uint32_t order, uint32_t index, const uint8_t* stick, At at) {
    if (at.thread != thread_ || !updating_ || last_.game != Game::FiveCard || last_.phase != Phase::Bet || game != screen_.gameId()) return;
    if (!handsOnTable(table_)) sticks_.show(order, index, stick);
}

void Session::frame(void* table, At at) {
    if (!thread_ || !ownThread(at)) return;
    updating_ = false;
    const uint64_t silence = silentFor(at);
    if (table != table_) {   // some table in the world
        if (!screen_.gameId() || gameIdOf(table) != screen_.gameId()) return;
        if (table_ && silence <= kSilence) return;   // Kliff sits at another one
    }
    TableView view;
    CheatMarks marks;
    if (!readTable(table, names_, view, marks)) return;   // not one of our games, or the table is not ready yet
    if (!kliffPlays(view)) {
        if (table != table_) return;
        screen_.forget();
        return lost(view.phase == Phase::GameEnd ? "the game is over" : "Kliff has left");
    }
    // The rows stay if they are still on the screen: if this is a new table, its first ones are already there.
    if (table_ && (table != table_ || (silence > kSilence && !sameRound(last_, view)))) {
        lost("it has stopped");
        if (view.gameId != screen_.gameId()) return;
    }
    if (table_ && silence > kSilence) {
        journal_.line("The table was silent for %.1f s", static_cast<double>(silence) / 1000);
        if (silence > kPause) stop();
    }
    dropDeadRows();
    if (!table_) sitDown(table);
    lastFrame_ = at.ms;
    // A new round, or a tie: the sticks of the last deal are gone, and the orders may be handed out anew.
    if (view.phase != last_.phase && (view.phase == Phase::Ready || view.phase == Phase::Deal || view.phase == Phase::Regame)) sticks_.clear();
    last_ = view;
    sticks_.fill(view);

    const Key key = player_->frame(view, marks, pressable(at.ms), at.ms);
    if (screen_.gameId()) game_.noteRows(view_);   // our own row may have been added
    tellAutoplay();
    if (key != Key::None) press(key);
}

void Session::sitDown(void* table) {
    table_ = table;
    oddSince_ = 0;
    player_.emplace(screen_, autoplay_, journal_);
}

// What is known of the round stays, and so do the rows if they are still there: the same round may go on.
void Session::stop() {
    autoplay_.tableGone();
    tellAutoplay();
    dropDeadRows();
    screen_.setAutoplay(false);
}

// Does not touch the screen: its rows may be gone together with the table.
void Session::lost(const char* why) {
    journal_.line("Left the table: %s", why);
    table_ = nullptr;
    player_.reset();
    sticks_.clear();
    autoplay_.tableGone();
    tellAutoplay();
}

// ---- The presses

// What a press can do now. Empty while the table does not yet take what the screen offers, or not any more: autoplay then waits
// instead of pressing something that the game would ignore.
std::vector<ListedAction> Session::pressable(uint64_t now) {
    std::vector<ListedAction> actions;
    for (const ListedAction& action : listed(table_))
        if (!find(actions, action.action)) actions.push_back(action);   // the game takes the first one with this number
    for (const Row& row : screen_.rows()) {
        if (row.off || row.key == Key::Other || find(actions, idOf(row.key))) continue;
        if (!oddSince_) oddSince_ = now;
        if (now - oddSince_ > kOdd && toldOdd_ != screen_.stamp()) {
            toldOdd_ = screen_.stamp();
            journal_.line("The table does not take %s, though the row is there: nothing is pressed", nameOf(row.key));
        }
        return {};
    }
    oddSince_ = 0;
    return actions;
}

// Reads the table once more: a false accusation costs all the money, and the game itself does not check anything.
void Session::press(Key key) {
    const uint32_t id = idOf(key);
    const std::vector<ListedAction> actions = listed(table_);
    const ListedAction* const entry = find(actions, id);
    TableView view;
    CheatMarks marks;
    bool good = entry && entry->code != kOwnCheatCode && readTable(table_, names_, view, marks);
    if (good && key == Key::Accuse) good = entry->code == kAccuseCode && accusable(view, marks) >= 0;
    if (!good) return journal_.line("Autoplay wanted %s, but it is too late", nameOf(key));
    journal_.line("Autoplay presses %s", nameOf(key));
    if (key == Key::Accuse) player_->accused();
    screen_.dark();
    game_.press(table_, id);
}

void Session::pressed(void* table, uint32_t action, At at) {
    if (!table_ || table != table_ || !ownThread(at)) return;
    if (const char* const own = screen_.autoplayAction(); own && action == game_.actionId(own)) {
        dropDeadRows();
        if (screen_.hidden()) return;   // the player does not see our row, so this key is not for us
        autoplay_.toggle(at.ms);
        return tellAutoplay();
    }
    const std::vector<ListedAction> actions = listed(table);
    const ListedAction* const entry = find(actions, action);
    if (!entry) return;   // the game does nothing with it either
    for (const Key key : {Key::Check, Key::Call, Key::Raise, Key::Half, Key::AllIn, Key::Fold, Key::Start, Key::Accuse}) {
        if (idOf(key) != action) continue;
        const Key what = key == Key::Fold && last_.phase != Phase::Bet ? Key::Back : key;   // one key for both
        journal_.line("The player presses %s", entry->code == kOwnCheatCode ? "Change Dice or Hide Hand" : nameOf(what));
        dropDeadRows();
        screen_.dark();
        if (entry->code == kAccuseCode) player_->accused();
        autoplay_.playerPressed(what);
        return tellAutoplay();
    }
}

uint32_t Session::idOf(Key key) {
    uint32_t& id = ids_[static_cast<size_t>(key)];
    if (!id) id = game_.actionId(actionOf(key));
    return id;
}

void Session::tellAutoplay() {
    if (autoplay_.on() == toldAutoplay_) return;
    toldAutoplay_ = autoplay_.on();
    if (toldAutoplay_) journal_.line("Autoplay is on");
    else journal_.line("Autoplay is off: %s", autoplay_.reason());
}

}  // namespace rg
