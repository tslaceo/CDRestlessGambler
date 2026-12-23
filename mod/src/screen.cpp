#include "screen.h"

#include <algorithm>
#include <cstdio>
#include <iterator>

namespace rg {

namespace {

// Milliseconds. The game removes the rows several times in a row, up to 31 ms apart: our row would blink if it came back at once.
constexpr uint64_t kQuiet = 80;

constexpr const char* kLit = "rg-lit";           // the brush stroke
constexpr const char* kHidden = "!cpp-none";     // the game's own class; the exclamation mark belongs to the name
constexpr const char* kPercent = ".rg-pct";      // our place for the percent in a row
constexpr const char* kMark = ".rg-mark";        // our mark in the screens of the three games

constexpr struct {
    Key key;
    const char* css;
} kColours[] = {{Key::Check, "rg-check"}, {Key::Call, "rg-call"},   {Key::Raise, "rg-raise"},  {Key::Half, "rg-half"},
                {Key::AllIn, "rg-allin"}, {Key::Fold, "rg-fold"},   {Key::Accuse, "rg-accuse"}};

const char* colourOf(Key key) {   // null: this key is never lit
    for (const auto& colour : kColours)
        if (colour.key == key) return colour.css;
    return nullptr;
}

const char* labelOf(bool autoplay) { return autoplay ? "Stop Autoplay" : "Autoplay"; }
const char* orEmpty(const char* text) { return text ? text : ""; }

}  // namespace

Screen::Screen(GameUi& ui) : ui_(ui) {}

// --- messages from the game ---

void Screen::rowsGone(void* view) {
    if (!marked(view)) {
        if (view == view_) forget();
        return;
    }
    take(view);
    lit_ = ownRow_ = nullptr;
    ownRowDue_ = justGone_ = true;
    // The next row with this key may be Kliff's own cheating or an honest opponent: only the caller can tell.
    if (wanted_ == Key::Accuse) wanted_ = Key::None;
    if (rows_.empty()) return;   // the second of two messages: before_ still holds the last real set
    before_.clear();
    std::ranges::transform(rows_, std::back_inserter(before_), &Row::key);
    rows_.clear();
    changed();
}

void Screen::beforeRow(void* view) {
    if (ours(view) && ownRowDue_) addOwnRow();
}

void Screen::rowAdded(void* view, const char* action, const char* label, bool off) {
    if (!ours(view)) return;
    const bool turn = std::ranges::find(rows_, Key::Check, &Row::key) != rows_.end();
    const Key key = keyOf(orEmpty(action), turn);
    if (key == Key::Autoplay) return;   // our own row, if the plugin reports it too
    void* const widget = ui_.lastRow(view);
    wipe(widget);
    rows_.push_back({key, off, widget, orEmpty(action), orEmpty(label)});
    changed();
    if (!before_.empty() && std::ranges::find(before_, key) == before_.end()) dark();   // not the rows the light was for
    lightUp();
}

void Screen::frame(uint64_t now) {
    now_ = now;
    if (fresh_) since_ = now;
    if (hidden()) {
        if (ownRow_) ui_.clearRows(view_);   // the game has no row there now, so ours is the only one
        ownRow_ = nullptr;
        ownRowDue_ = justGone_ = true;       // the quiet begins when the game shows its keys again
    }
    if (justGone_) goneAt_ = now;
    fresh_ = justGone_ = false;
    if (ownRowDue_ && now >= goneAt_ + kQuiet) addOwnRow();
}

void Screen::forget() {
    view_ = ownRow_ = lit_ = nullptr;
    game_ = 0;
    ownRowDue_ = autoplay_ = false;
    wanted_ = Key::None;
    before_.clear();
    if (rows_.empty()) return;
    rows_.clear();
    changed();
}

bool Screen::marked(void* view) {
    void* const root = view ? ui_.root(view) : nullptr;
    return root && ui_.find(root, kMark);
}

// A row may be the first thing we hear of a screen. Our own row then waits until the game removes the rows: an old one may still be there.
bool Screen::ours(void* view) {
    if (view_ && view == view_) return true;
    if (!marked(view)) return false;
    take(view);
    return true;
}

void Screen::take(void* view) {
    if (view_ && view != view_) forget();   // another table
    view_ = view;
    game_ = ui_.gameId(view);
}

void Screen::changed() {
    ++stamp_;
    since_ = now_;
    fresh_ = true;
}

// --- our own row ---

void Screen::addOwnRow() {
    ownRowDue_ = false;
    ui_.addRow(view_, actionOf(Key::Autoplay), labelOf(autoplay_));
    ownRow_ = ui_.lastRow(view_);
    wipe(ownRow_);
}

void Screen::setAutoplay(bool on) {
    if (on == autoplay_) return;
    autoplay_ = on;
    if (ownRow_) ui_.relabel(ownRow_, labelOf(on));
}

// --- the light ---

void Screen::light(Key key, int percent) {
    if (key == wanted_ && percent == percent_) return;
    dark();
    if (!colourOf(key)) return;
    wanted_ = key;
    percent_ = percent;
    before_.clear();
    lightUp();
}

void Screen::dark() {
    if (lit_) paint(false);
    lit_ = nullptr;
    wanted_ = Key::None;
}

void Screen::lightUp() {
    if (lit_ || wanted_ == Key::None) return;
    const auto row = std::ranges::find_if(rows_, [this](const Row& r) { return r.key == wanted_ && !r.off && r.widget; });
    if (row == rows_.end()) return;
    lit_ = row->widget;
    paint(true);
}

void Screen::paint(bool on) {
    void* const element = ui_.root(lit_);
    if (!element) return;
    ui_.setClass(element, kLit, on);
    ui_.setClass(element, colourOf(wanted_), on);
    if (percent_ < 0) return;
    void* const place = ui_.find(element, kPercent);
    if (!place) return;
    if (on) {
        char text[16];
        std::snprintf(text, sizeof text, "%d%%", percent_);
        ui_.setText(place, text);
    }
    ui_.setClass(place, kHidden, !on);
}

// The game may give a new row a widget that was lit before.
void Screen::wipe(void* widget) {
    void* const element = widget ? ui_.root(widget) : nullptr;
    if (!element) return;
    ui_.setClass(element, kLit, false);
    for (const auto& colour : kColours) ui_.setClass(element, colour.css, false);
    if (void* const place = ui_.find(element, kPercent)) ui_.setClass(place, kHidden, true);
}

// --- what others read ---

const std::vector<Row>& Screen::rows() const { return rows_; }
unsigned Screen::stamp() const { return stamp_; }
uint64_t Screen::since() const { return since_; }
uint16_t Screen::gameId() const { return game_; }
bool Screen::hidden() const { return view_ && rows_.empty() && !ui_.playersShown(view_); }

}  // namespace rg
