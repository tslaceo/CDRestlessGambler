// Autoplay's own key: what the game's parser gets instead of its key map, and which action our row has afterwards.
#include "own_key.h"

#include <algorithm>
#include <cstring>
#include <thread>
#include <vector>

#include "check.h"
#include "game/key_map.h"
#include "scratch.h"

using namespace rg;

namespace {

const std::string kMap = "\xEF\xBB\xBF<GroupLayer></>\r\n<InputGroup Name=\"CardMiniGamePanel\">\r\n\t<Input Name=\"A\"/>\r\n</InputGroup>\r\n";
constexpr const char* kStays = "Autoplay stays on S / L2: ";

// The game's parser: it writes into the text and keeps pointers to it.
struct Parsed {
    std::string text;
    uint32_t room, size;
    const char* at;
};
std::vector<Parsed> parsed;
bool canRead(const std::string&) { return true; }
bool (*good)(const std::string&) = canRead;
int answer;

void* parser(void* document, void* result, XmlText* xml, uint8_t flags, void* error) {
    CHECK(document && error && !flags);
    parsed.push_back({xml->text, xml->room, xml->size, xml->text});
    const bool read = good(xml->text);
    for (char* c = xml->text; *c; ++c)
        if (*c == '"') *c = '\0';
    void* const first = read ? xml->text : nullptr;
    std::memcpy(result, &first, sizeof first);
    return &answer;
}

struct Game {
    TestJournal log;
    OwnKey key;
    std::string text;
    XmlText xml{};
    void* result[5]{};

    explicit Game(const std::string& name, const std::string& settings = "") : log("own-key-" + name), key(readSettings(settings), log.journal) {
        parsed.clear();
        good = canRead;
    }
    std::optional<void*> read(const std::string& file, uint8_t flags = 0) {
        text = file;
        xml = {text.data(), 0, static_cast<uint32_t>(text.size())};
        int document = 0, error = 0;
        const std::optional<void*> back = key.parse(parser, &document, result, &xml, flags, &error);
        CHECK(text == file);   // the game's own text is whole, and its pointer is back
        CHECK(xml.text == text.data());
        CHECK_EQ(xml.room, 0);
        CHECK_EQ(xml.size, text.size());
        return back;
    }
};

}  // namespace

TEST(the_game_reads_a_map_with_our_action) {
    Game g("good", "AutoplayKey=G\nAutoplayButton=RS");
    const auto back = g.read(kMap);
    CHECK(back && *back == &answer);
    if (!CHECK_EQ(parsed.size(), 1)) return;
    CHECK_EQ(parsed[0].text, withOwnAction(kMap, "g", "buttonRS").text);
    CHECK_EQ(parsed[0].size, parsed[0].text.size());
    CHECK_EQ(parsed[0].room, parsed[0].size + 1);
    CHECK_EQ(g.key.action(), kOwnAction);
    CHECK(g.result[0] == parsed[0].at);
    CHECK_EQ(g.log.lines().size(), 1);
    CHECK_EQ(g.log.last(), "Key map: " + std::to_string(kMap.size()) + " -> " + std::to_string(parsed[0].size) + " bytes, autoplay on G and RS");
}

// The game's tree points into them, and a second reading may come while the first tree is still in use.
TEST(our_copies_are_never_freed) {
    const std::string map = kMap + "<!--" + std::string(350'000, '-') + "-->";   // as big as the game's: the heap gives a small free block out by chance
    std::string cut = withOwnAction(map, "f", "padD").text;
    const size_t size = cut.size();
    std::ranges::replace(cut, '"', '\0');
    Game g("copies");
    CHECK(g.read(map));
    CHECK(g.read(map));
    std::vector<std::string> others;   // they would get the place of a copy that is free
    for (int i = 0; i < 50; ++i) others.emplace_back(size, 'x');
    if (!CHECK_EQ(parsed.size(), 2)) return;
    for (const Parsed& one : parsed) CHECK(std::string_view(one.at, size) == cut);
}

TEST(until_then_it_is_the_hats_key) {
    Game g("late");
    CHECK(g.log.lines().empty());   // not yet: the map may still come
    CHECK_EQ(g.key.action(), kHatAction);
    CHECK_EQ(g.key.action(), kHatAction);
    CHECK_EQ(g.log.lines().size(), 1);
    CHECK_EQ(g.log.last(), kStays + std::string("the game has read its key map without the mod"));
    g.read(kMap);   // and here it is
    CHECK_EQ(g.key.action(), kOwnAction);
}

TEST(other_files_go_past) {
    Game g("others");
    for (const char* file : {"", "<Option/>", "<InputGroup Name=\"CardMiniGamePanel\">"}) CHECK(!g.read(file));
    XmlText none{};
    CHECK(!g.key.parse(parser, &none, g.result, &none, 0, &none));
    CHECK(!g.key.parse(parser, &none, g.result, nullptr, 0, &none));
    CHECK(parsed.empty());
    CHECK(g.log.lines().empty());
}

TEST(a_map_that_is_not_as_we_know_it) {
    Game g("changed");
    CHECK(!g.read("<GroupLayer></>"));
    CHECK(!g.read("<GroupLayer></>"));
    CHECK(parsed.empty());   // the parser is called by the jump, not by us
    CHECK_EQ(g.key.action(), kHatAction);
    CHECK_EQ(g.log.lines().size(), 1);
    CHECK_EQ(g.log.last(), kStays + std::string("the game's key map has no keys for the tables"));

    Game other("flags");
    CHECK(!other.read(kMap, 1));
    CHECK(parsed.empty());
    CHECK_EQ(other.key.action(), kHatAction);
    CHECK_EQ(other.log.count(kStays), 1);
}

TEST(a_map_that_the_game_cannot_read_with_our_action) {   // it gets its own, as without the mod
    Game g("bad");
    good = [](const std::string& text) { return text.find(kOwnAction) == text.npos; };
    CHECK(!g.read(kMap));
    CHECK_EQ(parsed.size(), 1);
    CHECK_EQ(g.key.action(), kHatAction);
    CHECK_EQ(g.log.lines().size(), 1);
    CHECK_EQ(g.log.last(), kStays + std::string("the game could not read its key map with our action in it"));
}

TEST(the_map_is_read_again) {
    Game g("again");
    CHECK(g.read(kMap));
    CHECK(g.read(kMap));
    CHECK_EQ(parsed.size(), 2);
    CHECK_EQ(parsed[1].text, parsed[0].text);
    CHECK_EQ(g.key.action(), kOwnAction);
    CHECK_EQ(g.log.count("Key map: "), 2);

    CHECK(!g.read("<GroupLayer></>"));   // now without the tables: our action is gone from the game
    CHECK_EQ(g.key.action(), kHatAction);
    CHECK_EQ(g.log.last(), "Autoplay goes back to S / L2: the game's key map has no keys for the tables");
    CHECK(g.read(kMap));
    CHECK_EQ(g.key.action(), kOwnAction);
    g.key.missing("a test");
    CHECK_EQ(g.log.last(), "Autoplay goes back to S / L2: a test");
}

// The hat has S and L2, so autoplay does not go there as long as the default is free.
TEST(a_chosen_key_that_has_another_action) {
    std::string map = kMap;
    map.insert(map.find("\r\n</InputGroup>"), "\r\n\t<Input Name=\"B\"><KeyboardMouse Key=\"g\"/><GamePad Key=\"buttonRS\"/></>");
    const auto last = [](const std::vector<std::string>& lines) {
        std::string all;
        for (const std::string& line : lines) all += (all.empty() ? "" : " | ") + line.substr(line.find("bytes, ") == line.npos ? 0 : line.find("bytes, ") + 7);
        return all;
    };
    Game key("taken-key", "AutoplayKey=G\nAutoplayButton=DpadRight");
    CHECK(key.read(map));
    CHECK_EQ(key.key.action(), kOwnAction);
    CHECK(parsed.at(0).text.find("<KeyboardMouse Key=\"f\" Method=\"downonce\"/>") != map.npos);
    CHECK(parsed.at(0).text.find("<GamePad Key=\"padR\" Method=\"downonce\"/>") != map.npos);
    CHECK_EQ(last(key.log.lines()), "Settings: AutoplayKey=G has another action at the tables, F is used instead | autoplay on F and DpadRight");

    Game button("taken-button", "AutoplayKey=H\nAutoplayButton=RS");
    CHECK(button.read(map));
    CHECK_EQ(last(button.log.lines()), "Settings: AutoplayButton=RS has another action at the tables, DpadDown is used instead | autoplay on H and DpadDown");

    Game both("taken-both", "AutoplayKey=G");
    map.insert(map.find("Key=\"g\""), "Key=\"f\"/><KeyboardMouse ");
    CHECK(!both.read(map));
    CHECK_EQ(both.key.action(), kHatAction);
    CHECK_EQ(last(both.log.lines()), kStays + std::string("neither the chosen key nor the default one is free at the tables"));
}

// Its hook lies under ours, on the same function, and gives the game a text of its own.
TEST(another_mod_has_hooked_the_parser_too) {
    static std::string theirs;
    const ParseXmlFn foreign = [](void* document, void* result, XmlText* xml, uint8_t flags, void* error) {
        theirs = std::string(xml->text) + "<!-- theirs -->";
        const XmlText was = *xml;
        *xml = {theirs.data(), 0, static_cast<uint32_t>(theirs.size())};
        void* const back = parser(document, result, xml, flags, error);
        *xml = was;
        return back;
    };
    Game g("foreign");
    std::string text = kMap;
    XmlText xml{text.data(), 7, 5};
    CHECK(g.key.parse(foreign, &xml, g.result, &xml, 0, &xml));
    CHECK(text == kMap && xml.text == text.data() && xml.room == 7 && xml.size == 5);
    if (!CHECK_EQ(parsed.size(), 1)) return;
    CHECK_EQ(parsed[0].text, withOwnAction(kMap, "f", "padD").text + "<!-- theirs -->");
    CHECK_EQ(g.key.action(), kOwnAction);
}

TEST(autoplay_removed_leaves_the_map_alone) {
    Game g("removed", "Autoplay=0");
    CHECK(!g.key.action());
    CHECK(!g.read(kMap));
    g.key.missing("nobody asks");
    CHECK(!g.key.action());
    CHECK(parsed.empty());
    CHECK(g.log.lines().empty());
}

TEST(the_reason_is_told_once_from_two_threads) {
    Game g("threads");
    {
        std::jthread one([&] { for (int i = 0; i < 1000; ++i) g.key.missing("one"); });
        std::jthread two([&] { for (int i = 0; i < 1000; ++i) g.key.action(); });
    }
    CHECK_EQ(g.log.lines().size(), 1);
}
