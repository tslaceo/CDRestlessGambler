// Finding the game's functions: on a small exe made of the patterns themselves, and on the real one (its path is in RG_EXE).
#include "game/addresses.h"

#include <cstdlib>
#include <cstring>
#include <set>

#include "../tools/thread_time.h"
#include "check.h"
#include "game/scan.h"
#include "game/sites.h"
#include "rules/types.h"
#include "version.h"

using namespace rg;

constexpr size_t kSites = static_cast<size_t>(Site::Count);
constexpr uint8_t bit(Game game) { return static_cast<uint8_t>(1 << static_cast<int>(game)); }
constexpr uint8_t kDuo = bit(Game::Duo), kFiveCard = bit(Game::FiveCard), kDice = bit(Game::Dice), kAll = kDuo | kFiveCard | kDice;
using Names = std::vector<std::string>;

namespace {

// Every site at 0x1000 + 0x400 * its number; the code that leads to it, if there is any, 0x200 further. Then the guards.
struct FakeExe {
    static constexpr uint32_t kRemoveRows = 0x800, kGuards = 0x5000, kSpare = 0x7000, kData = 0x8000, kSize = 0x9000;
    std::vector<uint8_t> bytes = std::vector<uint8_t>(kSize, 0xCC);

    FakeExe() {
        for (const Rule& rule : rules()) {
            put(at(rule.site), rule.target ? rule.target : rule.code, kRemoveRows);   // only the row handlers have a link of their own
            if (rule.target) put(lead(rule.site), rule.code, at(rule.site));
        }
        for (size_t n = 0; n < guards().size(); ++n) put(guard(n), guards()[n].code, 0);
    }
    static uint32_t at(Site site) { return 0x1000 + 0x400 * static_cast<uint32_t>(site); }
    static uint32_t lead(Site site) { return at(site) + 0x200; }
    static uint32_t guard(size_t n) { return kGuards + 0x100 * static_cast<uint32_t>(n); }

    void put(uint32_t rva, const char* text, uint32_t to) {
        const Pattern p(text);
        for (size_t i = 0; i < p.bytes.size(); ++i) bytes[rva + i] = p.exact[i] ? p.bytes[i] : 0x5A;
        if (p.link >= 0) link(rva + p.link, to);
    }
    void link(uint32_t from, uint32_t to) {
        const uint32_t by = to - (from + 4);
        std::memcpy(&bytes[from], &by, sizeof by);
    }
    void copy(Site site, uint32_t to) { std::memcpy(&bytes[to], &bytes[at(site)], 0x200); }
    void wipe(uint32_t rva) { std::memset(&bytes[rva], 0xCC, 16); }
    Image image() const { return {bytes.data(), {{kRemoveRows, kData - kRemoveRows, true}, {kData, kSize - kData, false}}}; }
    Addresses resolved() const { return resolve(image()); }
};

}  // namespace

static const Rule& ruleOf(Site site) { return rules()[static_cast<size_t>(site)]; }

TEST(rules_and_names_follow_the_sites) {
    if (!CHECK_EQ(rules().size(), kSites)) return;
    for (size_t i = 0; i < kSites; ++i) {
        CHECK_EQ(static_cast<size_t>(rules()[i].site), i);
        CHECK_EQ(Pattern(rules()[i].code).link >= 0, rules()[i].target != nullptr);
    }
    CHECK_EQ(nameOf(Site::ParseMarkup), "ParseMarkup");
    CHECK_EQ(nameOf(Site::UpdateTable), "UpdateTable");
    CHECK_EQ(nameOf(Site::ActionId), "ActionId");
}

TEST(every_site_is_found_once) {
    const Addresses found = FakeExe().resolved();
    for (const Rule& rule : rules()) CHECK_EQ(found.rva[static_cast<size_t>(rule.site)], FakeExe::at(rule.site));
    CHECK(found.usable);
    CHECK_EQ(found.games, kAll);
    CHECK(found.missing.empty());
}

TEST(two_matches_are_none) {
    FakeExe exe;
    exe.copy(Site::Press, FakeExe::kSpare);
    const Addresses found = exe.resolved();
    CHECK_EQ(found.rva[static_cast<size_t>(Site::Press)], 0);
    CHECK(found.missing == Names{"Press"});
    CHECK(!found.usable);
    CHECK_EQ(found.games, 0);
}

TEST(the_journal_names_the_likely_cause) {   // a hook of another mod at the beginning of a function hides it as well as an update does
    const std::string known = whyMissing(RG_GAME_EXE), other = whyMissing("1.0.0.4100"), none = whyMissing("unknown");
    CHECK(known.starts_with("Another mod has probably changed"));
    for (const std::string& text : {other, none}) CHECK(text.starts_with("The game has probably been updated"));
    for (const std::string& text : {known, other, none}) CHECK(text.find("another mod") != std::string::npos || text.find("Another mod") != std::string::npos);
    CHECK(other.find(RG_GAME_EXE) != std::string::npos);
}

TEST(a_copy_in_the_data_does_not_count) {
    FakeExe exe;
    exe.copy(Site::Press, FakeExe::kData);
    CHECK(exe.resolved().usable);
    CHECK(exe.resolved().missing.empty());
}

TEST(a_common_site_is_needed_by_all_games) {
    for (const Rule& rule : rules()) {
        if (rule.site == Site::PhaseCards || rule.site == Site::PhaseDice || rule.site == Site::ShowStick) continue;
        FakeExe exe;
        exe.wipe(FakeExe::at(rule.site));
        const Addresses found = exe.resolved();
        CHECK(!found.usable);
        CHECK_EQ(found.games, 0);
        CHECK(found.missing == Names{nameOf(rule.site)});
    }
}

TEST(a_site_of_one_game_turns_off_that_game) {
    const auto without = [](Site site) {
        FakeExe exe;
        exe.wipe(FakeExe::at(site));
        const Addresses found = exe.resolved();
        CHECK(found.usable);
        CHECK(found.missing == Names{nameOf(site)});
        for (const Rule& rule : rules())
            CHECK_EQ(found.rva[static_cast<size_t>(rule.site)], rule.site == site ? 0 : FakeExe::at(rule.site));
        return found.games;
    };
    CHECK_EQ(without(Site::PhaseDice), kAll & ~kDice);
    CHECK_EQ(without(Site::PhaseCards), kDice);
    CHECK_EQ(without(Site::ShowStick), kAll & ~kFiveCard);
}

TEST(without_any_game_there_is_nothing_to_do) {
    FakeExe exe;
    exe.wipe(FakeExe::at(Site::PhaseCards));
    exe.wipe(FakeExe::at(Site::PhaseDice));
    const Addresses found = exe.resolved();
    CHECK(!found.usable);
    CHECK_EQ(found.games, 0);
}

TEST(a_link_to_something_else_does_not_count) {
    for (const Site site : {Site::ParseMarkup, Site::ClearRows, Site::PhaseCards, Site::PhaseDice}) {
        const uint32_t place = FakeExe::lead(site) + static_cast<uint32_t>(Pattern(ruleOf(site).code).link);
        for (const uint32_t wrong : {FakeExe::at(site) + 1, FakeExe::kData, FakeExe::kSize - 1, 0x7FFFFFF0u, 0xFFFFFFF0u}) {
            FakeExe exe;
            exe.link(place, wrong);
            CHECK(exe.resolved().missing == Names{nameOf(site)});
        }
    }
}

TEST(two_unknown_places_are_not_the_same) {   // the phases and the jump all lead out of the exe
    FakeExe exe;
    constexpr uint32_t kBefore = 0u - 0x1000;
    for (const Site site : {Site::ClearRows, Site::PhaseCards, Site::PhaseDice})
        exe.link(FakeExe::at(site) + static_cast<uint32_t>(Pattern(ruleOf(site).target).link), kBefore);
    CHECK(exe.resolved().missing == Names{"ClearRows"});
}

TEST(more_code_of_the_same_shape_does_no_harm) {   // many screens subscribe to messages in the same way
    FakeExe exe;
    exe.put(FakeExe::kSpare, ruleOf(Site::PhaseCards).code, FakeExe::at(Site::Press));
    exe.put(FakeExe::kSpare + 0x200, ruleOf(Site::ClearRows).code, FakeExe::at(Site::Press));
    CHECK(exe.resolved().missing.empty());
    exe.put(FakeExe::kSpare, ruleOf(Site::PhaseCards).code, FakeExe::at(Site::PhaseCards));
    CHECK(exe.resolved().missing == Names{"PhaseCards"});
}

TEST(clear_rows_is_the_jump_the_phases_call) {   // other handlers are bare jumps, too
    FakeExe exe;
    exe.link(FakeExe::at(Site::ClearRows) + 1, FakeExe::kRemoveRows + 0x20);
    const Addresses found = exe.resolved();
    CHECK(found.missing == Names{"ClearRows"});
    CHECK(!found.usable);
}

TEST(a_lost_guard_turns_off_the_games_that_need_it) {
    CHECK(!guards().empty());
    for (size_t n = 0; n < guards().size(); ++n) {
        const Guard& guard = guards()[n];
        CHECK(guard.games && !(guard.games & ~kAll));
        CHECK(Pattern(guard.code).bytes.size() <= 0x100);   // else the fake exe has no room for it
        const auto check = [&](const FakeExe& exe) {
            const Addresses found = exe.resolved();
            CHECK(found.missing == Names{guard.name});
            CHECK_EQ(found.games, kAll & ~guard.games);
            CHECK_EQ(found.usable, guard.games != kAll);
            CHECK_EQ(found.rva[static_cast<size_t>(Site::Press)], FakeExe::at(Site::Press));   // the sites are still told
        };
        FakeExe without, twice;
        without.wipe(FakeExe::guard(n));
        check(without);
        std::memcpy(&twice.bytes[FakeExe::kSpare], &twice.bytes[FakeExe::guard(n)], 0x100);
        check(twice);
    }
}

TEST(places_of_the_guards) {
    const FakeExe exe;
    std::vector<Place> places;
    locate(exe.image(), &places);
    if (!CHECK_EQ(places.size(), guards().size())) return;
    for (size_t n = 0; n < places.size(); ++n) {
        CHECK_EQ(places[n].rva, FakeExe::guard(n));
        CHECK_EQ(places[n].matches, 1);
    }
}

TEST(nothing_in_an_empty_exe) {
    const Addresses found = resolve({});
    CHECK(!found.usable);
    CHECK_EQ(found.games, 0);
    CHECK_EQ(found.missing.size(), kSites + guards().size());
}

// Exe 1.0.0.4090 (game 2.07.03). After a game update these numbers change, the patterns should not.
static constexpr std::pair<Site, uint32_t> kKnown[] = {
    {Site::ParseMarkup, 0x441B2F0}, {Site::CompileCss, 0x43DF740}, {Site::AddRow, 0x12BF340},      {Site::ClearRows, 0x12D0F80},
    {Site::PhaseCards, 0x12D1300},  {Site::PhaseDice, 0x12D13E0},  {Site::Press, 0x8C7FB0},        {Site::UpdateTable, 0x8C7D20},
    {Site::ShowStick, 0x8D6590},    {Site::FindElement, 0x424BCB0}, {Site::SetText, 0x4407290},    {Site::AddClass, 0x3AA1A80},
    {Site::RemoveClass, 0x3AA1AD0}, {Site::ClassId, 0x1595F80},    {Site::SetRowLabel, 0xEFC020}, {Site::ActionId, 0x3292E30},
};

// The guards there, and for each function or guard the offsets in its code that the mod relies on: where they stand, what they are.
struct Held {
    const char* name;
    uint8_t games;
    uint32_t rva;
    std::vector<std::pair<uint32_t, uint32_t>> offsets;
};
static const Held kHeldBySites[] = {
    {"ParseMarkup", kAll, 0, {{0x4418AC6, 0x88}, {0x4418ACF, 0xA8}, {0x4418AD6, 0xB0}, {0x4418ADA, 0xB4}, {0x4418ADE, 0x88}}},
    {"CompileCss", kAll, 0, {{0x43DF7B5, 0xC}}},
    {"AddRow", kAll, 0, {{0x12BF355, 0x30}, {0x12BF365, 0x158}, {0x12BF3A2, 0x170}, {0x12BF3B0, 0x178}, {0x12BF3D1, 0x8}, {0x12BF3D5, 0x20}}},
    {"PhaseCards", kDuo | kFiveCard, 0, {{0x12D1316, 0x158}}},
    {"PhaseDice", kDice, 0, {{0x12D13F6, 0x158}}},
    {"Press", kAll, 0, {{0x8C7FB9, 0x90}, {0x8C7FC8, 0x20}, {0x8C7FD3, 0x18}, {0x8C8005, 0x4}, {0x8C8024, 0x88}, {0x8C8032, 0x8}}},
    {"UpdateTable", kAll, 0, {{0x8C7D9B, 0xEC}}},
    {"ShowStick", kFiveCard, 0, {{0x8D6623, 0x1}, {0x8D662A, 0x2}, {0x8D6631, 0x3}}},
    {"FindElement", kAll, 0, {{0x424BCDB, 0x8}, {0x424BCE8, 0x8}, {0x424BD01, 0x19}}},
};
static const Held kHeldByGuards[] = {
    {"key guide fields (a new row)", kAll, 0x12BF582, {{0x12BF587, 0x90}, {0x12BF5AB, 0x88}, {0x12BF603, 0x80}, {0x12BF619, 0x180},
     {0x12BF61F, 0x8}}},
    {"key guide fields (View Hands, cards)", kDuo | kFiveCard, 0x12C4506, {{0x12C451D, 0x1D8}, {0x12C4541, 0x20}}},
    {"key guide fields (View Hands, dice)", kDice, 0x12C76F9, {{0x12C7710, 0x1D8}, {0x12C7734, 0x20}}},
    {"table fields (a new phase)", kAll, 0x8C7EE9, {{0x8C7EF2, 0xD0}, {0x8C7EF8, 0xC8}, {0x8C7EFF, 0x90}, {0x8C7F05, 0xFC}}},
    {"table fields (the end of the bets)", kAll, 0x8CDC00, {{0x8CDC19, 0x38}, {0x8CDC29, 0x40}, {0x8CDC48, 0x28}, {0x8CDC65, 0x18},
     {0x8CDC6B, 0x1E}, {0x8CDC71, 0x48}, {0x8CDC78, 0x28}, {0x8CDC81, 0xD4}, {0x8CDC90, 0x30}, {0x8CDCBC, 0xE0}, {0x8CDCDE, 0xC0}}},
    {"table fields (an opponent's mistakes)", kAll, 0x8CDB8E, {{0x8CDB91, 0x40}, {0x8CDBBF, 0x105}}},
    {"table fields (the winner takes the pot)", kAll, 0x152D475, {{0x152D47B, 0xCC}, {0x152D481, 0x40}, {0x152D48E, 0x38},
     {0x152D4A4, 0x40}, {0x152D4AE, 0x38}, {0x152D4B9, 0xCC}, {0x152D4C1, 0x18}, {0x152D4C7, 0x1E}, {0x152D4CE, 0x28}, {0x152D4D2, 0x28},
     {0x152D4DE, 0xB8}, {0x152D4E5, 0x30}, {0x152D4FC, 0xB8}, {0x152D503, 0x30}, {0x152D518, 0xA8}}},
    {"table fields (the players after a round)", kAll, 0x152D5DD, {{0x152D5E0, 0x3C}, {0x152D5EC, 0x30}, {0x152D5F8, 0xD0},
     {0x152D610, 0x1E}}},
    {"table fields (judging an accusation)", kDuo | kFiveCard, 0x152AF76, {{0x152AF7C, 0x102}, {0x152AF8A, 0x5D}, {0x152AF9E, 0x30},
     {0x152AFA2, 0x28}}},
    {"Duo fields (dealing)", kDuo, 0x152E22F, {{0x152E236, 0xC8}, {0x152E23D, 0x40}, {0x152E24A, 0x38}, {0x152E252, 0xA8},
     {0x152E26F, 0xD0}, {0x152E2A9, 0x151}, {0x152E2EC, 0x10}}},
    {"Duo fields (the first stick is opened)", kDuo, 0x152F62B, {{0x152F62E, 0x38}, {0x152F63F, 0x18}, {0x152F64A, 0x1E}, {0x152F658, 0x8},
     {0x152F65C, 0x10}, {0x152F67B, 0x1}, {0x152F6A7, 0x88}, {0x152F6AE, 0x8}, {0x152F6C8, 0x3C}}},
    {"Duo fields (the value of a hand)", kDuo, 0x8CECC0, {{0x8CECD0, 0x8}, {0x8CECE3, 0x8}, {0x8CECE7, 0x8}, {0x8CECF9, 0x2},
     {0x8CED05, 0x2}}},
    {"Duo fields (opening the hands)", kDuo, 0x1530417, {{0x1530419, 0xC8}, {0x1530420, 0x40}, {0x153042D, 0x38}, {0x1530443, 0x18},
     {0x1530449, 0x1E}, {0x153044F, 0x21}}},
    {"Five-Card fields (dealing)", kFiveCard, 0x153CAC1, {{0x153CAC4, 0xC8}, {0x153CACB, 0x40}, {0x153CAD9, 0x38}, {0x153CAE1, 0xA8},
     {0x153CB00, 0xD0}, {0x153CB3B, 0x150}, {0x153CB6E, 0x10}}},
    {"Five-Card fields (a dealt stick)", kFiveCard, 0x153CBC5, {{0x153CBDB, 0x1}, {0x153CBE4, 0x2}, {0x153CBED, 0x3}, {0x153CBFF, 0x8},
     {0x153CC16, 0x10}, {0x153CC35, 0x8}, {0x153CC4F, 0x10}}},
    {"Five-Card fields (the deck)", kFiveCard, 0x1540A70, {{0x1540A84, 0x20}, {0x1540A88, 0x21}, {0x1540A8C, 0x4}, {0x1540A93, 0x22},
     {0x1540A9C, 0x23}}},
    {"Five-Card fields (opening the hands)", kFiveCard, 0x153EB28, {{0x153EB2B, 0xC8}, {0x153EB32, 0x40}, {0x153EB3F, 0x38},
     {0x153EB52, 0x18}, {0x153EB58, 0x1E}, {0x153EB5E, 0x21}}},
    {"Five-Card fields (all hands are laid down)", kFiveCard, 0x8C984C, {{0x8C9858, 0x10B}}},
    {"dice fields (throwing)", kDice, 0x1538A20, {{0x1538A23, 0x8}, {0x1538A26, 0x10}, {0x1538A51, 0x2}}},
    {"dice fields (a look under the cup)", kDice, 0x1537A60, {{0x1537A6F, 0x144}, {0x1537AA8, 0x18}, {0x1537AB3, 0x140}}},
};

// The same exe, but only the pages around these places are searched: that takes no time.
static Image around(const Image& image, const std::vector<uint32_t>& places) {
    constexpr uint32_t kPage = 0x1000;
    std::set<uint32_t> pages;
    for (const uint32_t rva : places) pages.insert({rva / kPage, rva / kPage + 1});
    Image result{image.base, {}};
    for (const uint32_t page : pages) {
        if (!result.parts.empty() && result.parts.back().rva + result.parts.back().size == page * kPage) result.parts.back().size += kPage;
        else result.parts.push_back({page * kPage, kPage, true});
    }
    return result;
}

TEST(real_exe) {
    const wchar_t* path = _wgetenv(L"RG_EXE");
    if (!path || !*path) SKIP("RG_EXE is not set");
    std::vector<uint8_t> storage;
    Image image;
    if (!CHECK(fileImage(path, storage, image))) return;

    const ThreadTimer timer;
    const Addresses found = resolve(image);
    CHECK(timer.ms() < 2000);
    CHECK(found.usable);
    CHECK_EQ(found.games, kAll);
    CHECK(found.missing.empty());
    static_assert(std::size(kKnown) == kSites);
    for (const auto& [site, rva] : kKnown)
        if (!CHECK_EQ(found.rva[static_cast<size_t>(site)], rva)) std::printf("  ^ %s\n", nameOf(site));

    // An update that changes one function: it is reported, and nothing else is taken for it.
    for (const auto& [site, rva] : kKnown) {
        uint8_t was[8];
        std::memcpy(was, &storage[rva], sizeof was);
        std::memset(&storage[rva], 0xCC, sizeof was);
        const Addresses changed = resolve(image);
        std::memcpy(&storage[rva], was, sizeof was);
        CHECK(changed.missing == Names{nameOf(site)});
        CHECK_EQ(changed.rva[static_cast<size_t>(site)], 0);
    }

    std::vector<Place> places;
    locate(image, &places);
    if (!CHECK_EQ(places.size(), std::size(kHeldByGuards))) return;
    for (size_t n = 0; n < places.size(); ++n) {
        CHECK_EQ(guards()[n].name, kHeldByGuards[n].name);
        CHECK_EQ(places[n].rva, kHeldByGuards[n].rva);
    }
    // An update that moves one field: whoever holds its offset is reported.
    std::vector<uint32_t> known;
    for (const auto& [site, rva] : kKnown) known.push_back(rva);
    for (const Held& held : kHeldByGuards) known.push_back(held.rva);
    for (const Rule& rule : rules()) {   // and the code that leads to the functions
        if (!rule.target) continue;
        const Pattern code(rule.code);
        const auto leads = scan(image, {&code, 1});
        known.insert(known.end(), leads[0].begin(), leads[0].end());
    }
    const Image small = around(image, known);
    CHECK(resolve(small).missing.empty());
    const auto moveEach = [&](const Held& held) {
        for (const auto& [rva, offset] : held.offsets) {
            if (!CHECK_EQ(storage[rva], offset & 0xFF)) std::printf("  ^ %s, 0x%X\n", held.name, rva);
            storage[rva] += 8;
            const Addresses changed = resolve(small);
            storage[rva] -= 8;
            if (!CHECK(changed.missing == Names{held.name})) std::printf("  ^ %s, 0x%X\n", held.name, rva);
            CHECK_EQ(changed.games, kAll & ~held.games);
        }
    };
    for (const Held& held : kHeldBySites) moveEach(held);
    for (const Held& held : kHeldByGuards) moveEach(held);
}
