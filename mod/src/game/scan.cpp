#include "game/scan.h"

#include <emmintrin.h>

#include <algorithm>
#include <array>
#include <bit>
#include <cstring>

namespace rg {
namespace {

int digit(char c) { return c <= '9' ? c - '0' : (c | 0x20) - 'a' + 10; }

bool same(const uint8_t* at, const Pattern& p) {
    for (size_t i = 0; i < p.bytes.size(); ++i)
        if ((at[i] ^ p.bytes[i]) & p.exact[i]) return false;
    return true;
}

// Two bytes of the pattern that are rare in this code: only where both match is the whole pattern compared.
struct Anchor {
    size_t first = 0, second = 0;
};
Anchor anchorOf(const Pattern& p, const std::array<uint32_t, 256>& count) {
    std::vector<size_t> places;
    for (size_t i = 0; i < p.bytes.size(); ++i)
        if (p.exact[i]) places.push_back(i);
    if (places.empty()) return {};
    std::ranges::stable_sort(places, {}, [&](size_t i) { return count[p.bytes[i]]; });
    return {places[0], places[places.size() > 1]};
}

// The matches that begin in [from, to), where to + the pattern's length is still inside the part.
void search(const uint8_t* base, uint32_t from, uint32_t to, const Pattern& p, Anchor anchor, std::vector<uint32_t>& found) {
    const uint8_t* at = base + from;
    const uint8_t* const end = base + to;
    const __m128i first = _mm_set1_epi8(static_cast<char>(p.bytes[anchor.first]));
    const __m128i second = _mm_set1_epi8(static_cast<char>(p.bytes[anchor.second]));
    for (; end - at >= 16; at += 16) {
        const __m128i a = _mm_cmpeq_epi8(_mm_loadu_si128(reinterpret_cast<const __m128i*>(at + anchor.first)), first);
        const __m128i b = _mm_cmpeq_epi8(_mm_loadu_si128(reinterpret_cast<const __m128i*>(at + anchor.second)), second);
        for (auto bits = static_cast<unsigned>(_mm_movemask_epi8(_mm_and_si128(a, b))); bits; bits &= bits - 1) {
            const uint8_t* match = at + std::countr_zero(bits);
            if (same(match, p)) found.push_back(static_cast<uint32_t>(match - base));
        }
    }
    for (; at < end; ++at)
        if (same(at, p)) found.push_back(static_cast<uint32_t>(at - base));
}

}  // namespace

Pattern::Pattern(const char* text) {
    for (; *text; text += text[2] ? 3 : 2) {   // two characters and a space
        if (*text == '@' && link < 0) link = static_cast<int>(bytes.size());
        const bool any = *text == '?' || *text == '@';
        bytes.push_back(any ? 0 : static_cast<uint8_t>(digit(text[0]) << 4 | digit(text[1])));
        exact.push_back(any ? 0 : 0xFF);
    }
}

std::vector<std::vector<uint32_t>> scan(const Image& image, std::span<const Pattern> patterns) {
    constexpr uint32_t kSample = 1 << 20;   // enough to see which bytes are rare
    constexpr uint32_t kBlock = 1 << 14;    // stays in the processor's fastest cache while every pattern goes over it
    std::vector<std::vector<uint32_t>> found(patterns.size());
    std::vector<Anchor> anchors(patterns.size());
    for (const Image::Part& part : image.parts) {
        if (!part.code) continue;
        const uint8_t* code = image.base + part.rva;
        std::array<uint32_t, 256> count{};
        for (uint32_t i = 0; i < std::min(part.size, kSample); ++i) ++count[code[i]];
        for (size_t n = 0; n < patterns.size(); ++n) anchors[n] = anchorOf(patterns[n], count);

        for (uint32_t from = 0; from < part.size; from += std::min(kBlock, part.size - from))
            for (size_t n = 0; n < patterns.size(); ++n) {
                const auto length = static_cast<uint32_t>(patterns[n].bytes.size());
                if (part.size < length) continue;
                const uint32_t to = std::min(from + std::min(kBlock, part.size - from), part.size - length + 1);
                if (from < to) search(image.base, part.rva + from, part.rva + to, patterns[n], anchors[n], found[n]);
            }
    }
    for (auto& places : found) std::ranges::sort(places);   // the parts may come in any order
    return found;
}

bool inCode(const Image& image, uint32_t rva, size_t size) {
    return std::ranges::any_of(image.parts, [&](const Image::Part& part) {
        return part.code && rva >= part.rva && size <= part.size && rva - part.rva <= part.size - size;
    });
}

bool matches(const Image& image, uint32_t rva, const Pattern& p) {
    return inCode(image, rva, p.bytes.size()) && same(image.base + rva, p);
}

std::optional<uint32_t> linked(const Image& image, uint32_t rva, const Pattern& p) {
    if (p.link < 0 || !inCode(image, rva, p.bytes.size())) return {};
    int32_t by;
    std::memcpy(&by, image.base + rva + p.link, sizeof by);
    const int64_t to = int64_t{rva} + p.link + 4 + by;
    if (to < 0 || to > UINT32_MAX) return {};
    return static_cast<uint32_t>(to);
}

}  // namespace rg
