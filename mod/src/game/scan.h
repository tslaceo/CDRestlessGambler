#pragma once
// Byte patterns, and the search for all of them in one pass over the exe's code.
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "game/image.h"

namespace rg {

// "48 8B ?? E8 @@ @@ @@ @@": ?? is any byte; @@ is a 32-bit displacement (of a call, a jump or a lea) that leads to
// another place, counted from the byte after it.
struct Pattern {
    explicit Pattern(const char* text);
    std::vector<uint8_t> bytes, exact;   // exact: 0xFF for a byte that has to match, 0 for any
    int link = -1;                       // where @@ begins
};

// Where each pattern matches, in ascending order. Only parts with code are searched.
std::vector<std::vector<uint32_t>> scan(const Image&, std::span<const Pattern>);

bool inCode(const Image&, uint32_t rva, size_t size);
bool matches(const Image&, uint32_t rva, const Pattern&);                      // also false outside of the code
std::optional<uint32_t> linked(const Image&, uint32_t rva, const Pattern&);    // where the match at rva leads to

}  // namespace rg
