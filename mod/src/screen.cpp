#include "screen.h"

#include <algorithm>
#include <cstdio>
#include <iterator>
#include <string_view>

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

constexpr const char* kLabels[][2] = {   // in the order of Language: autoplay is off, on
    {"Autoplay", "Stop Autoplay"},
    {"Автоплей", "Выключить автоплей"},
    {"자동 플레이", "자동 플레이 끄기"},
};
const char* labelOf(Language language, bool autoplay) { return kLabels[static_cast<size_t>(language)][autoplay]; }

// Of the game's languages only Russian has Cyrillic letters and only Korean has Hangul. The label is UTF-8; the first such letter decides,
// and bytes that make no letter are passed over.
Language languageOf(const char* label) {
    const auto more = [](uint8_t byte) { return (byte & 0xC0) == 0x80; };   // false for the zero at the end: nothing is read behind it
    for (auto p = reinterpret_cast<const uint8_t*>(label); *p; ++p) {
        if (*p >= 0xD0 && *p <= 0xD3 && more(p[1])) return Language::Russian;   // U+0400 to 04FF
        if (*p < 0xEA || *p > 0xED || !more(p[1]) || !more(p[2])) continue;
        const int letter = (p[0] & 0xF) << 12 | (p[1] & 0x3F) << 6 | (p[2] & 0x3F);
        if (letter >= 0xAC00 && letter <= 0xD7A3) return Language::Korean;
    }
    return Language::English;
}

const char* orEmpty(const char* text) { return text ? text : ""; }

}  // namespace

Screen::Screen(GameUi& ui) : ui_(ui) {}

// --- messages from the game ---

void Screen::rowsGone(void* view) {
    if (!marked(view)) {
        if (view == view_) forget();
        return;
    }
    take(view, true);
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

void Screen::beforeRow(void* view, const char* action, const char* label) {
    if (!ours(view)) return;
    hear(orEmpty(label));
    if (ownRowDue_ && keyOf(orEmpty(action), false) != Key::Start) addOwnRow();   // after Start: the keys to hold, with a frame, stay together
}

void Screen::rowAdded(void* view, const char* action, const char* label, bool off) {
    if (!ours(view)) return;
    const bool turn = std::ranges::find(rows_, Key::Check, &Row::key) != rows_.end();
    if (action_ && orEmpty(action) == std::string_view(action_)) return;   // our own row, if the plugin reports it too
    const Key key = keyOf(orEmpty(action), turn);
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
    ownRowDue_ = autoplay_ = sure_ = false;   // the player can change the language before the next table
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
    take(view, false);
    return true;
}

// `empty`: the game has just removed the rows. Otherwise a row of ours may still be there, and its action has to stay ours.
void Screen::take(void* view, bool empty) {
    if (view_ && view != view_) forget();   // another table
    if (!chosen_ || (!view_ && empty)) action_ = ui_.autoplayAction();
    chosen_ = true;
    view_ = view;
    game_ = ui_.gameId(view);
}

void Screen::changed() {
    ++stamp_;
    since_ = now_;
    fresh_ = true;
}

// --- our own row ---

// A number or the name of a key looks like English, so it does not undo what another label at this table has told.
void Screen::hear(const char* label) {
    const Language heard = languageOf(label);
    if (heard == Language::English && sure_) return;
    sure_ = heard != Language::English;
    if (heard == language_) return;
    language_ = heard;
    if (ownRow_) ui_.relabel(ownRow_, labelOf(language_, autoplay_));
}

void Screen::addOwnRow() {
    ownRowDue_ = false;
    if (!action_) return;
    ui_.addRow(view_, action_, labelOf(language_, autoplay_));
    ownRow_ = ui_.lastRow(view_);
    wipe(ownRow_);
}

void Screen::setAutoplay(bool on) {
    if (on == autoplay_) return;
    autoplay_ = on;
    if (ownRow_) ui_.relabel(ownRow_, labelOf(language_, on));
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
const char* Screen::autoplayAction() const { return action_; }
bool Screen::hidden() const { return view_ && rows_.empty() && !ui_.playersShown(view_); }

}  // namespace rg
