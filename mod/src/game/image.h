#pragma once
// The game's exe as it lies in memory: the running module, or the file laid out by sections without running it.
#include <cstdint>
#include <vector>

namespace rg {

struct Image {
    const uint8_t* base = nullptr;
    struct Part {
        uint32_t rva, size;
        bool code;
    };
    std::vector<Part> parts;
};

Image moduleImage(void* module);
bool fileImage(const wchar_t* path, std::vector<uint8_t>& storage, Image&);

}  // namespace rg
