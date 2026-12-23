// The search by byte patterns, compared with the simplest search there is.
#include "check.h"
#include "game/scan.h"
#include "rules/types.h"

#include <windows.h>   // after check.h: it defines "near" and "far"

using namespace rg;

static Image imageOf(const std::vector<uint8_t>& bytes, std::vector<Image::Part> parts) { return {bytes.data(), std::move(parts)}; }

TEST(pattern_text) {
    const Pattern p("48 8b ?? E8 @@ @@ @@ @@ c3");
    CHECK(p.bytes == std::vector<uint8_t>({0x48, 0x8B, 0, 0xE8, 0, 0, 0, 0, 0xC3}));
    CHECK(p.exact == std::vector<uint8_t>({0xFF, 0xFF, 0, 0xFF, 0, 0, 0, 0, 0xFF}));
    CHECK_EQ(p.link, 4);
    CHECK_EQ(Pattern("90 ?? 90").link, -1);
}

TEST(scan_finds_what_the_simplest_search_finds) {
    Rng rng{7};
    const std::vector<Pattern> patterns{Pattern("01 02"), Pattern("01 ?? 03"), Pattern("00 00 00"), Pattern("03 ?? ?? ?? ?? ?? ?? ?? ?? ?? ?? ?? ?? ?? ?? ?? ?? ?? ?? 01 02"), Pattern("02")};
    for (const uint32_t size : {1u, 2u, 15u, 16u, 17u, 18u, 40u, 5000u, 70000u}) {
        std::vector<uint8_t> bytes(size);
        for (uint8_t& b : bytes) b = static_cast<uint8_t>(rng.below(4));
        const Image image = imageOf(bytes, {{0, size, true}});
        const auto found = scan(image, patterns);
        if (!CHECK_EQ(found.size(), patterns.size())) return;
        for (size_t n = 0; n < patterns.size(); ++n) {
            const Pattern& p = patterns[n];
            std::vector<uint32_t> expected;
            for (uint32_t at = 0; at + p.bytes.size() <= size; ++at) {
                bool same = true;
                for (size_t i = 0; i < p.bytes.size(); ++i) same = same && (!p.exact[i] || p.bytes[i] == bytes[at + i]);
                if (same) expected.push_back(at);
            }
            CHECK(found[n] == expected);
        }
    }
}

TEST(scan_looks_only_inside_code) {
    std::vector<uint8_t> bytes(400);
    for (const size_t at : {size_t{50}, size_t{99}, size_t{150}, size_t{250}, size_t{398}}) bytes[at] = 0xAA, bytes[at + 1] = 0xBB;
    const Pattern pattern("AA BB");
    const Image image = imageOf(bytes, {{0, 100, true}, {100, 100, false}, {200, 100, true}, {300, 100, true}});
    CHECK(scan(image, {&pattern, 1})[0] == std::vector<uint32_t>({50, 250, 398}));   // 99 lies across the border
    CHECK(matches(image, 250, pattern));
    CHECK(!matches(image, 251, pattern));
    CHECK(!matches(image, 150, pattern));
    CHECK(!matches(image, 99, pattern));
    CHECK(!matches(image, 400, pattern));
    CHECK(!matches(image, 0xFFFFFFFF, pattern));
}

TEST(scan_reads_nothing_behind_the_code) {   // the page after it is closed: reading there would crash
    constexpr uint32_t kPage = 0x1000;
    auto* memory = static_cast<uint8_t*>(VirtualAlloc(nullptr, 2 * kPage, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));
    if (!CHECK(memory)) return;
    memory[kPage - 2] = 0xAA, memory[kPage - 1] = 0xBB;
    DWORD old;
    VirtualProtect(memory + kPage, kPage, PAGE_NOACCESS, &old);
    const std::vector<Pattern> patterns{Pattern("AA BB"), Pattern("AA BB 00"), Pattern("AA ?? ?? ?? ?? ?? ?? ?? BB")};
    for (uint32_t size = 1; size <= 80; ++size) {
        const uint32_t from = kPage - size;
        const auto found = scan({memory, {{from, size, true}}}, patterns);
        CHECK(found[0] == (size < 2 ? std::vector<uint32_t>{} : std::vector<uint32_t>{kPage - 2}));
        CHECK(found[1].empty() && found[2].empty());
        CHECK(!matches({memory, {{from, size, true}}}, kPage - 2, patterns[1]));
    }
    VirtualFree(memory, 0, MEM_RELEASE);
}

TEST(linked_follows_the_displacement) {
    const Pattern jump("E9 @@ @@ @@ @@");
    std::vector<uint8_t> bytes(64);
    const auto put = [&](size_t at, int32_t by) {
        bytes[at] = 0xE9;
        for (int i = 0; i < 4; ++i) bytes[at + 1 + i] = static_cast<uint8_t>(static_cast<uint32_t>(by) >> 8 * i);
    };
    put(10, 20);
    put(30, -25);
    put(40, -100);
    const Image image = imageOf(bytes, {{0, 64, true}});
    CHECK_EQ(linked(image, 10, jump).value_or(0), 35);
    CHECK_EQ(linked(image, 30, jump).value_or(0), 10);
    CHECK(!linked(image, 40, jump));                       // before the start of the exe
    CHECK(!linked(image, 62, jump));                       // the displacement itself is outside
    CHECK(!linked(image, 10, Pattern("E9 ?? ?? ?? ??")));   // nothing to follow
}
