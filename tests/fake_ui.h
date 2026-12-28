#pragma once
// A fake game interface: the game's side of the key guide, for the tests of Screen and of what stands on it.
//
//   FakeUi ui; Screen screen(ui); ui.screen = &screen;
//   FakeView& duo = ui.view(0x0009);        // a table's screen; ui.view(id, false) is another mini-game's, without our mark
//   ui.clear(duo); ui.turn(duo);            // the game removes its rows, then adds the six rows of a turn; Screen hears of it
//   CHECK_EQ(see(duo), "Autoplay, ...");    // what the player sees
//
// Every call that Screen makes is written to `calls`. A call with a removed row, a closed screen or any unknown pointer fails the test.
#include <memory>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "check.h"
#include "screen.h"

struct FakeElement {
    std::set<std::string> classes;
    std::string text;
    FakeElement* inner = nullptr;   // a screen's mark, or a row's place for the percent; null: there is none
};
struct FakeWidget {
    std::string action, label;
    bool off = false;
    FakeElement* root = nullptr;
};
struct FakeView {
    uint16_t game = 0;
    FakeElement* root = nullptr;
    std::vector<FakeWidget*> rows;
    uint32_t players = 2;   // in the list on the screen. 0: the game has taken it away, and its constant row "View Hands" with it
};

class FakeUi : public rg::GameUi {
public:
    rg::Screen* screen = nullptr;     // hears what the game does, the way the plugin tells it
    std::vector<std::string> calls;
    bool percentPlace = true;         // false: rows without .rg-pct, as if the markup had not been changed
    bool usedWidgets = false;         // true: a new row is a widget that was lit before
    bool ownRowsReported = false;     // true: rows added through GameUi are reported to Screen as well, like the game's own
    const char* ownAction = "RestlessGamblerAutoplay";   // of our row at the next table; null: autoplay is removed

    // --- the game's side ---
    FakeView& view(uint16_t game, bool marked = true) {
        views_.push_back(std::make_unique<FakeView>());
        FakeView& v = *views_.back();
        v.game = game;
        v.root = element();
        if (marked) v.root->inner = element();
        alive_.insert(&v);
        return v;
    }
    void clear(FakeView& v) {   // "remove the rows" and "the phase has changed" both look like this
        removeRows(v);
        if (screen) screen->rowsGone(&v);
    }
    void row(FakeView& v, std::string action, std::string label, bool off = false) {
        if (screen) screen->beforeRow(&v, action.c_str(), label.c_str());
        append(v, action, label, off);
        if (screen) screen->rowAdded(&v, action.c_str(), label.c_str(), off);
        action.assign(action.size(), '?');   // the game's strings do not outlive the message
        label.assign(label.size(), '?');
    }
    void turn(FakeView& v, bool check = true, bool call = false) {   // the rows of Kliff's turn, in the game's order
        row(v, "CardMiniGameButtonRB", "Check", !check);
        row(v, "CardMiniGameButtonRT", "All-in");
        row(v, "CardMiniGameButtonX", "Half-Pot");
        row(v, "CardMiniGameButtonY", "Raise");
        row(v, "CardMiniGameButtonA", "Call", !call);
        row(v, "CardMiniGameButtonB", "Fold");
    }
    void ready(FakeView& v, bool start = true) {   // the rows between two rounds
        row(v, "CardMiniGameButtonAPress", "Start", !start);
        row(v, "CardMiniGameButtonB", "Back");
    }
    void close(FakeView& v) {   // the screen is destroyed, and nobody tells Screen
        removeRows(v);
        alive_.erase(&v);
        kill(v.root);
    }
    int count(std::string_view start) const {   // calls that begin with this text
        int n = 0;
        for (const std::string& call : calls) n += call.starts_with(start);
        return n;
    }

    // --- GameUi ---
    void* root(void* owner) override {
        note("root");
        if (!alive(owner, "root")) return nullptr;
        for (const auto& w : widgets_)
            if (w.get() == owner) return w->root;
        for (const auto& v : views_)
            if (v.get() == owner) return v->root;
        CHECK(!"root: neither a screen nor a row");
        return nullptr;
    }
    uint16_t gameId(void* view) override {
        note("gameId");
        const FakeView* v = known(view, "gameId");
        return v ? v->game : 0;
    }
    void* lastRow(void* view) override {
        note("lastRow");
        const FakeView* v = known(view, "lastRow");
        return v && !v->rows.empty() ? v->rows.back() : nullptr;
    }
    void* find(void* element, const char* selector) override {
        note("find " + std::string(selector));
        if (!alive(element, "find")) return nullptr;
        for (const auto& v : views_)
            if (v->root == element) return CHECK_EQ(selector, ".rg-mark") ? v->root->inner : nullptr;
        return CHECK_EQ(selector, ".rg-pct") ? static_cast<FakeElement*>(element)->inner : nullptr;
    }
    void setClass(void* element, const char* name, bool on) override {
        note((on ? "+" : "-") + std::string(name));
        if (!alive(element, "setClass")) return;
        auto& classes = static_cast<FakeElement*>(element)->classes;
        if (on) classes.insert(name);
        else classes.erase(name);
    }
    void setText(void* element, const char* text) override {
        note("text " + std::string(text));
        if (alive(element, "setText")) static_cast<FakeElement*>(element)->text = text;
    }
    void addRow(void* view, const char* action, const char* label) override {
        note("addRow " + std::string(label));
        FakeView* v = known(view, "addRow");
        if (!v) return;
        if (ownRowsReported) row(*v, action, label);
        else append(*v, action, label, false);
    }
    uint32_t playersShown(void* view) override {   // looked at in every frame: not among the calls
        const FakeView* v = known(view, "playersShown");
        return v ? v->players : 0;
    }
    void clearRows(void* view) override {
        note("clearRows");
        if (FakeView* v = known(view, "clearRows")) removeRows(*v);
    }
    const char* autoplayAction() override { return ownAction; }
    void relabel(void* widget, const char* label) override {
        note("relabel " + std::string(label));
        if (alive(widget, "relabel")) static_cast<FakeWidget*>(widget)->label = label;
    }

private:
    void note(std::string call) { calls.push_back(std::move(call)); }
    bool alive(const void* p, const char* call) const {
        if (alive_.contains(p)) return true;
        return check::report(false, __FILE__, __LINE__, std::string(call) + ": the pointer is null, dead or unknown");
    }
    FakeView* known(void* view, const char* call) const {
        if (!alive(view, call)) return nullptr;
        for (const auto& v : views_)
            if (v.get() == view) return v.get();
        CHECK(!"not a screen");
        return nullptr;
    }
    FakeElement* element() {
        elements_.push_back(std::make_unique<FakeElement>());
        alive_.insert(elements_.back().get());
        return elements_.back().get();
    }
    void append(FakeView& v, const std::string& action, const std::string& label, bool off) {
        widgets_.push_back(std::make_unique<FakeWidget>(FakeWidget{action, label, off, element()}));
        FakeWidget& w = *widgets_.back();
        w.root->classes = {"keyguide-set"};
        if (usedWidgets) w.root->classes.insert({"rg-lit", "rg-allin"});
        if (percentPlace) {
            w.root->inner = element();
            w.root->inner->classes = {"keyguide-label"};
            if (usedWidgets) w.root->inner->text = "88%";
            else w.root->inner->classes.insert("!cpp-none");
        }
        alive_.insert(&w);
        v.rows.push_back(&w);
    }
    void kill(FakeElement* e) {
        if (e->inner) alive_.erase(e->inner);
        alive_.erase(e);
    }
    void removeRows(FakeView& v) {
        for (FakeWidget* w : v.rows) {
            kill(w->root);
            alive_.erase(w);
        }
        v.rows.clear();
    }

    // Nothing is freed before the end of the test, so a dead pointer is always recognised.
    std::vector<std::unique_ptr<FakeView>> views_;
    std::vector<std::unique_ptr<FakeWidget>> widgets_;
    std::vector<std::unique_ptr<FakeElement>> elements_;
    std::set<const void*> alive_;
};

// The rows as the player sees them: "Autoplay, Check (off), Raise [rg-lit rg-raise 33%], Fold".
inline std::string see(const FakeView& v) {
    std::string all;
    for (const FakeWidget* w : v.rows) {
        std::string marks;
        const auto mark = [&](const std::string& text) { marks += (marks.empty() ? "" : " ") + text; };
        for (const std::string& name : w->root->classes)
            if (name.starts_with("rg-")) mark(name);
        const FakeElement* percent = w->root->inner;
        if (percent && !percent->classes.contains("!cpp-none")) mark(percent->text);
        all += (all.empty() ? "" : ", ") + w->label + (w->off ? " (off)" : "") + (marks.empty() ? "" : " [" + marks + "]");
    }
    return all;
}
