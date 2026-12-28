#include "own_key.h"

#include <cstring>
#include <utility>

#include "journal.h"

namespace rg {

OwnKey::OwnKey(const Settings& settings, Journal& journal)
    : settings_(settings), journal_(journal), action_(settings.autoplay ? kHatAction : nullptr) {}

const char* OwnKey::action() {
    const char* const now = action_;   // the game may be reading the map on another thread
    // If nothing has been told by now, no map has come by: the mod was late, or the map does not begin as we know it.
    if (now == kHatAction) tell("stays on", "the game has read its key map without the mod");
    return now;
}

void OwnKey::missing(const char* why) {
    if (!settings_.autoplay) return;
    const bool had = action_.exchange(kHatAction) == kOwnAction;
    tell(had ? "goes back to" : "stays on", why);
}

void OwnKey::tell(const char* how, const char* why) {
    if (!told_.exchange(true)) journal_.line("Autoplay %s S / L2: %s", how, why);
}

std::optional<void*> OwnKey::parse(ParseXmlFn parser, void* document, void* result, XmlText* xml, uint8_t flags, void* error) {
    if (!settings_.autoplay || !xml || !result || !isKeyMap(xml->text)) return {};
    KeyMap* const ours = changed(xml->text, flags);
    if (!ours) return {};
    // Never freed: the game's tree points into it, and we cannot know when the game is done with the tree. Two threads may even read the map
    // at the same time. It is as big as the map, 355 KB, and the map is read rarely.
    const XmlText was = *xml;
    const auto size = static_cast<uint32_t>(ours->text.size());
    *xml = {ours->text.data(), size + 1, size};
    void* const back = parser(document, result, xml, flags, error);
    *xml = was;   // the game frees its own
    void* first;   // element of the tree; null: the text could not be read
    std::memcpy(&first, result, sizeof first);
    if (!first) {   // the game's own text is still whole: only our copy was cut up
        missing("the game could not read its key map with our action in it");
        return {};
    }
    action_ = kOwnAction;
    told_ = false;
    const auto used = [this](bool other, const char* setting, const std::string& chosen, const std::string& instead) {
        if (!other) return chosen.c_str();
        journal_.line("Settings: %s=%s has another action at the tables, %s is used instead", setting, chosen.c_str(), instead.c_str());
        return instead.c_str();
    };
    const char* const key = used(ours->otherKey, "AutoplayKey", settings_.keyName, defaults_.keyName);
    const char* const button = used(ours->otherButton, "AutoplayButton", settings_.buttonName, defaults_.buttonName);
    journal_.line("Key map: %zu -> %u bytes, autoplay on %s and %s", std::strlen(was.text), size, key, button);
    return back;
}

KeyMap* OwnKey::changed(const char* map, uint8_t flags) noexcept {
    // With a flag the game also looks for places in the text afterwards. It has never read the key map like that.
    const char* why = "the game reads its key map in another way than before";
    if (!flags) {
        try {
            KeyMap result = withOwnAction(map, settings_.key, settings_.button);
            why = result.why;
            if (!why) return new KeyMap(std::move(result));
        } catch (...) {
            why = "out of memory";
        }
    }
    missing(why);
    return nullptr;
}

}  // namespace rg
