// Our action in the game's map of keys. The real_ test needs the game's own ui/inputmap_common.xml, its path is in RG_KEY_MAP.
#include "game/key_map.h"

#include <cstdlib>
#include <fstream>
#include <iterator>

#include "check.h"
#include "settings.h"

using namespace rg;

namespace {

const std::string kBefore =
    "\xEF\xBB\xBF<GroupLayer>\r\n\t<Action/>\r\n</GroupLayer>\r\n"
    "<InputGroup Name=\"UIHudPanel\" LayerName=\"UIHud_1\">\r\n\t<Input Name=\"Map\">\r\n\t\t<KeyboardMouse Key=\"f\" Method=\"downonce\"/>\r\n\t</>\r\n"
    "</InputGroup>\r\n"
    "<InputGroup Name=\"CardMiniGamePanel\" LayerName=\"GimmickInput\" BlockLowLayer=\"True\">";
const std::string kAfter =
    "\r\n\t<Input Name=\"CardMiniGameButtonA\">\r\n\t\t<GamePad Key=\"buttonA\" Method=\"downonce\"/>\r\n\t\t<KeyboardMouse Key=\"e\" Method=\"downonce\"/>\r\n\t</>\r\n"
    "\t<Input Name=\"CardMiniGamePressLT\">\r\n\t\t<GamePad Key=\"buttonLT\" Method=\"downonce\"/>\r\n\t\t<KeyboardMouse Key=\"s\" Method=\"downonce\"/>\r\n\t</>\r\n"
    "\t<Input Name=\"CardMiniGamePressLSRS\">\r\n\t\t<GamePad Key=\"buttonLS buttonRS\" Method=\"press\"/>\r\n\t</>\r\n"
    "</InputGroup>\r\n"
    "<InputGroup Name=\"CardMiniGamePanel2\">\r\n\t<Input Name=\"Move\">\r\n\t\t<GamePad Key=\"padD\" Method=\"downonce\"/>\r\n\t</>\r\n</InputGroup>\r\n";
const std::string kMap = kBefore + kAfter;

std::string ours(const std::string& key, const std::string& button) {
    return "\r\n\t<Input Name=\"RestlessGamblerAutoplay\">"
           "\r\n\t\t<GamePad Key=\"" + button + "\" Method=\"downonce\"/>\r\n\t\t<GamePad Key=\"" + button + "\" Method=\"release\"/>"
           "\r\n\t\t<KeyboardMouse Key=\"" + key + "\" Method=\"downonce\"/>\r\n\t\t<KeyboardMouse Key=\"" + key + "\" Method=\"release\"/>"
           "\r\n\t</>";
}

std::string without(std::string text, const std::string& part) {
    const size_t at = text.find(part);
    CHECK(at != text.npos);
    return text.erase(at, part.size());
}

bool leftAlone(const std::string& map, std::string_view why, const char* key = "f", const char* button = "padD") {
    const KeyMap result = withOwnAction(map, key, button);
    return CHECK(result.text.empty()) && CHECK(result.why && std::string_view(result.why).find(why) != std::string_view::npos);
}

}  // namespace

TEST(our_action_stands_first_in_the_group_of_the_tables) {
    const KeyMap result = withOwnAction(kMap, "f", "padD");
    CHECK_EQ(result.text, kBefore + ours("f", "padD") + kAfter);   // and the rest is byte for byte as it was
    CHECK(!result.why);
    CHECK_EQ(withOwnAction(kMap, "pagedown", "padR").text, kBefore + ours("pagedown", "padR") + kAfter);
}

TEST(a_map_with_our_action_is_left_alone) { leftAlone(withOwnAction(kMap, "f", "padD").text, "our action already", "g", "padR"); }

TEST(a_changed_group_is_left_alone) {
    leftAlone("", "no keys for the tables");
    leftAlone("<GroupLayer>", "no keys for the tables");
    leftAlone(without(kMap, "CardMiniGamePanel\" "), "no keys for the tables");
    leftAlone(kMap + kMap, "twice");
    leftAlone("<InputGroup Name=\"CardMiniGamePanel\"/>\r\n" + kAfter, "no keys for the tables");
    leftAlone("<InputGroup Name=\"CardMiniGamePanel\" BlockLowLayer=\"True\"", "no keys for the tables");
}

// The game has been updated, or another mod was here first. "own" is what our action has then.
TEST(a_key_with_another_action_is_not_used) {
    const auto own = [](const std::string& map, const char* key, const char* button) {
        const KeyMap result = withOwnAction(map, key, button);
        for (const char* const k : {"f", "g", "h", "s"})
            for (const char* const b : {"padD", "padR", "buttonLS", "buttonRS", "buttonLT"})
                if (result.text.find(ours(k, b)) != std::string::npos)
                    return std::string(k) + (result.otherKey ? "! " : " ") + b + (result.otherButton ? "!" : "");
        return std::string(result.why ? result.why : "no reason");
    };
    const auto with = [](const std::string& input) { return kBefore + input + kAfter; };
    const auto action = [](const std::string& keys) { return "\r\n\t<Input Name=\"Theirs\">\r\n\t\t<KeyboardMouse Key=" + keys + " Method=\"press\"/>\r\n\t</>"; };

    // Each device for itself: the one goes to its default, the other has what was chosen.
    CHECK_EQ(own(kMap, "g", "padR"), "g padR");
    CHECK_EQ(own(with(action("\"g\"")), "g", "padR"), "f! padR");
    CHECK_EQ(own(with(action("\"padR\"")), "g", "padR"), "g padD!");
    CHECK_EQ(own(with(action("\"g\"") + action("\"padR\"")), "g", "padR"), "f! padD!");
    CHECK_EQ(own(with(action("\"g\"")), "h", "padR"), "h padR");   // nobody has chosen it

    // The default has another action as well.
    const std::string none = "neither the chosen key nor the default one is free at the tables";
    CHECK_EQ(own(with(action("\"f\"")), "f", "padR"), none);
    CHECK_EQ(own(with(action("\"padD\"")), "g", "padD"), none);
    CHECK_EQ(own(with(action("\"f\"") + action("\"g\"")), "g", "padR"), none);
    CHECK_EQ(own(with(action("\"padD\"") + action("\"padR\"")), "g", "padR"), none);
    CHECK_EQ(own(with(action("\"f\"")), "g", "padR"), "g padR");

    // However it is written: single quotes, one of two that are pressed together, other letter case.
    for (const char* keys : {"'g'", "\"g mouseL\"", "\"mouseL g\"", "'lshift g mouseL'", "\"G\"", " \"g\""})
        if (!CHECK_EQ(own(with(action(keys)), "g", "padD"), "f! padD")) std::printf("  ^ %s\n", keys);
    CHECK_EQ(own(with("<Input Name=\"it's > that\" Other='\"'><KeyboardMouse Method = \"press\" Key = \"g\"/></>"), "g", "padD"), "f! padD");
    for (const char* keys : {"\"gg\"", "\"num g1\"", "\"h\" Other=\"g\"", "\"h\" OtherKey=\"g\"", "\"h\"/><!-- <KeyboardMouse Key=\"g\"/> --><GamePad Key=\"h\""})
        if (!CHECK_EQ(own(with(action(keys)), "g", "padD"), "g padD")) std::printf("  ^ %s\n", keys);
}

TEST(the_keys_of_the_hat_and_of_both_sticks) {
    const std::string chosen = kBefore + ours("s", "buttonLT") + kAfter;
    CHECK_EQ(withOwnAction(kMap, "s", "buttonLT").text, chosen);   // the hat's own action is no reason: the player has read about it
    const auto used = [](const std::string& map, const char* button = "buttonLT") {
        const KeyMap result = withOwnAction(map, "s", button);
        CHECK(!result.why);
        return std::string(result.otherKey ? "F " : "S ") + (result.otherButton ? "DpadDown" : "chosen");
    };
    CHECK_EQ(used(kMap), "S chosen");
    // A move on the same keys is one, before the hat's action and after it.
    const std::string move = "\r\n\t<Input Name=\"Move\"><KeyboardMouse Key=\"s\" Method=\"press\"/></>";
    const std::string trigger = "\r\n\t<Input Name=\"Move\"><GamePad Key=\"buttonLT buttonRT\" Method=\"press\"/></Input>";
    CHECK_EQ(used(kBefore + move + kAfter), "F chosen");
    CHECK_EQ(used(kBefore + trigger + kAfter), "S DpadDown");
    std::string after = kMap;
    after.insert(after.find("\r\n</InputGroup>\r\n<InputGroup Name=\"CardMiniGamePanel2\""), move + trigger);
    CHECK_EQ(used(after), "F DpadDown");
    CHECK_EQ(used(kBefore + "\r\n\t<Input Name=\"CardMiniGamePressLT\"/>" + move + kAfter), "F chosen");

    // L3 and R3 together are an action of the game. Alone they are free, but not when somebody else has them, together or not.
    for (const char* stick : {"buttonLS", "buttonRS"}) {
        CHECK_EQ(used(kMap, stick), "S chosen");
        for (const char* const keys : {"buttonLS buttonRS", "buttonRS buttonLS buttonA"})
            CHECK_EQ(used(kBefore + "\r\n\t<Input Name=\"Theirs\"><GamePad Key=\"" + keys + "\"/></>" + kAfter, stick), "S DpadDown");
        std::string alone = kMap;
        CHECK_EQ(used(alone.replace(alone.find("buttonLS buttonRS"), 17, stick), stick), "S DpadDown");
    }
}

TEST(only_the_group_of_the_tables_counts) {   // F and the D-pad are taken in the groups around it
    CHECK(kBefore.find("Key=\"f\"") != kBefore.npos && kAfter.find("Key=\"padD\"") != kAfter.npos);
    for (std::string end : {"</InputGroup>", "</>", "</ >"}) {
        std::string map = kMap;
        const size_t at = map.find("</InputGroup>\r\n<InputGroup Name=\"CardMiniGamePanel2\"");
        map.replace(at, 13, end);
        const KeyMap result = withOwnAction(map, "f", "padD");
        CHECK(!result.why && !result.otherKey && !result.otherButton);
    }
    // One that never ends, a tag that is cut off, a quote or a comment without an end: no harm.
    for (const char* rest : {"", "\r\n<Input Name=\"A\">", "<Input Name=\"A", "<", "<Input Name='", "<!-- ", "<Input Name=\"A\"><GamePad Key=\"", "</", "=\"\"<=''>"})
        CHECK(!withOwnAction(kBefore + rest, "f", "padD").text.empty());
}

TEST(only_the_map_of_keys_is_one) {
    CHECK(isKeyMap(kMap.c_str()));
    CHECK(isKeyMap("<GroupLayer>"));
    CHECK(isKeyMap("\xEF\xBB\xBF\r\n <GroupLayer>\n<Action/>"));
    for (const char* text : {"", "\xEF", "\xEF\xBB\xBF", " \r\n", "<", "<GroupLayer", "<GroupLayers>", "<Option BaseGroups=\"CameraMove\"/><GroupLayer>", "GroupLayer"})
        CHECK(!isKeyMap(text));
    CHECK(!isKeyMap(nullptr));
}

TEST(real_map_with_every_key) {
    const char* path = std::getenv("RG_KEY_MAP");
    if (!path || !*path) SKIP("RG_KEY_MAP is not set");
    std::ifstream file(path, std::ios::binary);
    const std::string map((std::istreambuf_iterator<char>(file)), {});
    CHECK(isKeyMap(map.c_str()));
    for (const KeyName& key : keyboardNames())
        for (const KeyName& button : gamepadNames()) {
            const KeyMap result = withOwnAction(map, key.game, button.game);
            CHECK(!result.why && !result.otherKey && !result.otherButton);
            const std::string& text = result.text;
            if (!CHECK_EQ(text.size(), map.size() + ours(key.game, button.game).size())) return;
            if (!CHECK(without(text, ours(key.game, button.game)) == map)) return;
        }
    // The keys that the settings do not offer because the game has them at the tables.
    for (const char* key : {"e", "escape", "t", "space", "w", "d", "q", "z", "x"}) CHECK(withOwnAction(map, key, "padD").otherKey);
    for (const char* button : {"buttonA", "buttonB", "buttonX", "buttonY", "buttonRB", "buttonRT", "buttonLB", "padL", "padU"})
        CHECK(withOwnAction(map, "f", button).otherButton);
}
