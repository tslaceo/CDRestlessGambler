#pragma once
// The key of autoplay. It is an action of our own in the game's key map, on the keys from the settings. Until the game has read a map with
// it, and when it never does, autoplay is on an action that the game itself has at the tables: S / L2.
#include <atomic>
#include <cstdint>
#include <optional>

#include "game/key_map.h"
#include "settings.h"

namespace rg {

class Journal;

// The game's parser of .xml files, see Site::ParseXml. It cuts the text up where it lies, and the tree it makes points into the text.
struct XmlText {
    char* text;
    uint32_t room, size;
};
using ParseXmlFn = void* (*)(void* document, void* result, XmlText*, uint8_t flags, void* error);

class OwnKey {
public:
    OwnKey(const Settings&, Journal&);
    OwnKey(const OwnKey&) = delete;
    OwnKey& operator=(const OwnKey&) = delete;

    // The action for our row at the next table; null: autoplay is removed.
    const char* action();
    void missing(const char* why);   // autoplay cannot have its own key; the journal is told once

    // On any thread, in place of the game's parser: gives it a key map with our action. nullopt: nothing has changed, the call goes on to
    // the parser, see takeOrPass.
    std::optional<void*> parse(ParseXmlFn parser, void* document, void* result, XmlText*, uint8_t flags, void* error);

private:
    void tell(const char* how, const char* why);
    KeyMap* changed(const char* map, uint8_t flags) noexcept;   // null: leave the map alone

    const Settings settings_, defaults_;
    Journal& journal_;
    std::atomic<const char*> action_;
    std::atomic<bool> told_ = false;   // why it is not ours
};

}  // namespace rg
