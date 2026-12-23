#include "game/class_names.h"

#include <cstring>

#include "check.h"

using namespace rg;

namespace {

// A small exe with one class: its functions at 0x110, the locator at 0x200, the type at 0x300. Only 0x100..0x400 can be read.
struct FakeExe {
    alignas(8) uint8_t bytes[0x500];
    const void* object[2] = {bytes + 0x110, nullptr};

    explicit FakeExe(const char* name = ".?AVMiniGamePhaseData_SeotdaBet@gameClientScript@pa@@") {
        std::memset(bytes, 0xCC, sizeof bytes);
        put<const void*>(0x108, bytes + 0x200);
        put<uint32_t>(0x200, 1);
        put<uint32_t>(0x20C, 0x300);
        put<uint32_t>(0x214, 0x200);
        std::strcpy(reinterpret_cast<char*>(bytes) + 0x310, name);
    }
    template <class T>
    void put(size_t offset, T value) { std::memcpy(bytes + offset, &value, sizeof value); }
    RttiNames names() const { return RttiNames({bytes, {{0x100, 0x300, false}}}); }
};

}  // namespace

TEST(name_of_a_class) {
    const FakeExe exe;
    const RttiNames names = exe.names();
    for (int i = 0; i < 2; ++i) CHECK_EQ(names.of(exe.object), ".?AVMiniGamePhaseData_SeotdaBet@gameClientScript@pa@@");
}

TEST(a_known_name_is_not_read_again) {
    FakeExe exe(".?AVFirst@@");
    const RttiNames names = exe.names();
    CHECK_EQ(names.of(exe.object), ".?AVFirst@@");
    exe.put<uint32_t>(0x200, 0);
    CHECK_EQ(names.of(exe.object), ".?AVFirst@@");
}

TEST(not_a_class) {
    const FakeExe good;
    CHECK_EQ(good.names().of(nullptr), "");
    const void* outside[] = {nullptr, good.bytes + 0x20, good.bytes + 0x104, good.bytes + 0x480, reinterpret_cast<const void*>(~uintptr_t{0}), "text"};
    for (const void* functions : outside) CHECK_EQ(good.names().of(&functions), "");

    const auto broken = [](size_t offset, auto value) {
        FakeExe exe;
        exe.put(offset, value);
        return std::string(exe.names().of(exe.object));
    };
    CHECK_EQ(broken(0x108, uint64_t{0}), "");                  // no locator
    CHECK_EQ(broken(0x108, ~uint64_t{0} - 4), "");             // it would go past the end of the memory
    CHECK_EQ(broken(0x200, uint32_t{0}), "");                  // another signature
    CHECK_EQ(broken(0x214, uint32_t{0x208}), "");              // the locator does not know its own place
    CHECK_EQ(broken(0x20C, uint32_t{0x4F0}), "");              // the type is outside
    CHECK_EQ(broken(0x20C, ~uint32_t{0}), "");
    CHECK_EQ(broken(0x20C, uint32_t{0x3E8}), "");              // the name does not end inside
}
