#include "game/class_names.h"

#include <cstring>

namespace rg {

namespace {

template <class T>
T at(const void* place) {
    T value;
    std::memcpy(&value, place, sizeof value);
    return value;
}

// What the pointer before a table of virtual functions leads to (the "complete object locator" of 64-bit MSVC). The numbers count
// from the start of the exe.
struct Locator {
    uint32_t signature;   // 1
    uint32_t offset, constructorOffset;
    uint32_t type;        // -> two pointers, then the name
    uint32_t hierarchy;
    uint32_t self;        // the locator itself
};

}  // namespace

RttiNames::RttiNames(Image exe) : exe_(std::move(exe)) {}

std::string_view RttiNames::of(const void* object) const {
    if (!object) return {};
    const void* const functions = at<const void*>(object);
    if (const auto found = known_.find(functions); found != known_.end()) return found->second;
    const std::string_view name = read(functions);
    if (!name.empty()) known_.emplace(functions, name);
    return name;
}

std::string_view RttiNames::read(const void* functions) const {
    const uint8_t* const slot = inside(static_cast<const uint8_t*>(functions) - sizeof(void*), sizeof(void*));
    const uint8_t* const place = slot ? inside(at<const void*>(slot), sizeof(Locator)) : nullptr;
    if (!place) return {};
    const auto locator = at<Locator>(place);
    if (locator.signature != 1 || exe_.base + locator.self != place) return {};
    constexpr size_t kLongest = 256;
    const auto* const name = reinterpret_cast<const char*>(inside(exe_.base + locator.type + 2 * sizeof(void*), 1));
    if (!name) return {};
    for (size_t size = 0; size < kLongest && inside(name + size, 1); ++size)
        if (!name[size]) return {name, size};
    return {};
}

const uint8_t* RttiNames::inside(const void* place, size_t size) const {
    const uintptr_t start = reinterpret_cast<uintptr_t>(place), base = reinterpret_cast<uintptr_t>(exe_.base);
    for (const Image::Part& part : exe_.parts)
        if (start >= base + part.rva && start - (base + part.rva) < part.size && part.size - (start - (base + part.rva)) >= size)
            return static_cast<const uint8_t*>(place);
    return nullptr;
}

}  // namespace rg
