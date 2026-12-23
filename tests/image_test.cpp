// The exe in memory and the exe read from a file: tests.exe itself serves as the example.
#include "check.h"
#include "game/image.h"

#include <windows.h>   // after check.h: it defines "near" and "far"

#include <cstring>
#include <fstream>
#include <iterator>
#include <string>

using namespace rg;

static std::wstring ownPath() {
    wchar_t path[MAX_PATH]{};
    GetModuleFileNameW(nullptr, path, MAX_PATH);
    return path;
}
static bool inCode(const Image& image, uint32_t rva) {
    for (const Image::Part& part : image.parts)
        if (part.code && rva >= part.rva && rva - part.rva < part.size) return true;
    return false;
}
static uint32_t rvaOf(const void* p) {
    return static_cast<uint32_t>(reinterpret_cast<uintptr_t>(p) - reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr)));
}
static const char kText[] = "a constant is not code";

TEST(module_parts_tell_code_from_data) {
    const Image image = moduleImage(GetModuleHandleW(nullptr));
    CHECK(image.base == reinterpret_cast<const uint8_t*>(GetModuleHandleW(nullptr)));
    CHECK(image.parts.size() >= 2);
    CHECK(inCode(image, rvaOf(reinterpret_cast<const void*>(&ownPath))));
    CHECK(!inCode(image, rvaOf(kText)));
}

static constexpr DWORD kCode = IMAGE_SCN_MEM_EXECUTE | IMAGE_SCN_MEM_READ;
static IMAGE_SECTION_HEADER section(uint32_t rva, uint32_t size, uint32_t rawSize = 0, uint32_t rawAt = 0, DWORD flags = kCode) {
    IMAGE_SECTION_HEADER header{};
    header.VirtualAddress = rva;
    header.Misc.VirtualSize = size;
    header.SizeOfRawData = rawSize;
    header.PointerToRawData = rawAt;
    header.Characteristics = flags;
    return header;
}

// Writes the headers of an exe with these sections into zeroed memory.
static void putHeaders(uint8_t* base, uint32_t sizeOfImage, const std::vector<IMAGE_SECTION_HEADER>& sections) {
    auto* dos = reinterpret_cast<IMAGE_DOS_HEADER*>(base);
    dos->e_magic = IMAGE_DOS_SIGNATURE;
    dos->e_lfanew = 0x80;
    auto* nt = reinterpret_cast<IMAGE_NT_HEADERS64*>(base + 0x80);
    nt->Signature = IMAGE_NT_SIGNATURE;
    nt->FileHeader.Machine = IMAGE_FILE_MACHINE_AMD64;
    nt->FileHeader.NumberOfSections = static_cast<WORD>(sections.size());
    nt->FileHeader.SizeOfOptionalHeader = sizeof nt->OptionalHeader;
    nt->OptionalHeader.Magic = IMAGE_NT_OPTIONAL_HDR64_MAGIC;
    nt->OptionalHeader.SizeOfImage = sizeOfImage;
    std::memcpy(IMAGE_FIRST_SECTION(nt), sections.data(), sections.size() * sizeof(IMAGE_SECTION_HEADER));
}

static void checkPart(const Image::Part& part, uint32_t rva, uint32_t size, bool code) {
    CHECK_EQ(part.rva, rva);
    CHECK_EQ(part.size, size);
    CHECK_EQ(part.code, code);
}

TEST(module_parts_leave_out_unreadable_pages) {
    // One section covers pages 1 to 5. Page 2 cannot be read, page 4 is a guard page: its first reader gets an exception.
    auto* base = static_cast<uint8_t*>(VirtualAlloc(nullptr, 0x6000, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));
    if (!CHECK(base)) return;
    putHeaders(base, 0x6000, {section(0x1000, 0x4FF0)});
    DWORD old;
    VirtualProtect(base + 0x2000, 0x1000, PAGE_NOACCESS, &old);
    VirtualProtect(base + 0x4000, 0x1000, PAGE_READWRITE | PAGE_GUARD, &old);

    const Image image = moduleImage(base);
    if (CHECK_EQ(image.parts.size(), 3)) {
        checkPart(image.parts[0], 0x1000, 0x1000, true);
        checkPart(image.parts[1], 0x3000, 0x1000, true);
        checkPart(image.parts[2], 0x5000, 0xFF0, true);
    }
    VirtualFree(base, 0, MEM_RELEASE);
}

TEST(code_that_can_be_written_is_not_searched) {   // the packer's own section
    std::vector<uint8_t> bytes(0x5000);
    putHeaders(bytes.data(), 0x5000, {section(0x1000, 0x1000), section(0x2000, 0x1000, 0, 0, kCode | IMAGE_SCN_MEM_WRITE),
                                      section(0x3000, 0x1000, 0, 0, IMAGE_SCN_MEM_READ | IMAGE_SCN_MEM_WRITE)});
    const Image image = moduleImage(bytes.data());
    if (!CHECK_EQ(image.parts.size(), 3)) return;
    checkPart(image.parts[0], 0x1000, 0x1000, true);
    checkPart(image.parts[1], 0x2000, 0x1000, false);
    checkPart(image.parts[2], 0x3000, 0x1000, false);
}

TEST(sections_of_odd_sizes) {
    std::vector<uint8_t> bytes(0x5000);
    putHeaders(bytes.data(), 0x5000, {section(0x1000, 0, 0x300), section(0x2000, 0, 0), section(0x3000, 0x9000), section(0x5000, 0x1000)});
    const Image image = moduleImage(bytes.data());
    if (!CHECK_EQ(image.parts.size(), 2)) return;
    checkPart(image.parts[0], 0x1000, 0x300, true);    // without a size of its own it is as long as its data in the file
    checkPart(image.parts[1], 0x3000, 0x2000, true);   // ends with the exe
}

TEST(file_sections_of_odd_sizes) {
    constexpr uint32_t kRaw = 0x400, kSize = 0x4000;
    std::vector<uint8_t> bytes(kRaw + 0x3000, 0xAA);
    std::memset(bytes.data(), 0, kRaw);
    putHeaders(bytes.data(), kSize, {section(0x1000, 0x100, 0x200, kRaw), section(0x2000, 0, 0x200, kRaw), section(0x3000, 0x3000, 0x3000, kRaw)});
    const wchar_t* path = L"out/odd.exe";
    std::ofstream(path, std::ios::binary).write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    std::vector<uint8_t> storage;
    Image image;
    if (CHECK(fileImage(path, storage, image)) && CHECK_EQ(image.parts.size(), 3) && CHECK_EQ(storage.size(), kSize)) {
        checkPart(image.parts[0], 0x1000, 0x100, true);
        CHECK_EQ(storage[0x10FF], 0xAA);
        CHECK_EQ(storage[0x1100], 0);                    // the rest of its data only fills up the file
        checkPart(image.parts[1], 0x2000, 0x200, true);
        CHECK_EQ(storage[0x21FF], 0xAA);
        CHECK_EQ(storage[0x2200], 0);
        checkPart(image.parts[2], 0x3000, 0x1000, true);
        CHECK_EQ(storage[kSize - 1], 0xAA);
    }
    _wremove(path);
}

TEST(module_without_headers_has_no_parts) {
    static const uint8_t junk[4096]{};
    CHECK(moduleImage(const_cast<uint8_t*>(junk)).parts.empty());
    CHECK(moduleImage(nullptr).parts.empty());
}

TEST(file_is_laid_out_like_the_module) {
    std::vector<uint8_t> storage;
    Image file;
    if (!CHECK(fileImage(ownPath().c_str(), storage, file))) return;
    const Image module = moduleImage(GetModuleHandleW(nullptr));
    CHECK(file.base == storage.data());
    if (!CHECK_EQ(file.parts.size(), module.parts.size())) return;
    for (size_t i = 0; i < file.parts.size(); ++i) {
        CHECK_EQ(file.parts[i].rva, module.parts[i].rva);
        CHECK_EQ(file.parts[i].size, module.parts[i].size);
        CHECK_EQ(file.parts[i].code, module.parts[i].code);
    }
    CHECK(!std::memcmp(file.base + rvaOf(kText), kText, sizeof kText));
}

TEST(broken_files_are_refused) {
    std::ifstream self(ownPath().c_str(), std::ios::binary);
    const std::string whole((std::istreambuf_iterator<char>(self)), {});
    const wchar_t* path = L"out/broken.exe";
    std::vector<uint8_t> storage;
    Image image;
    const auto opens = [&](const std::string& bytes) {
        std::ofstream(path, std::ios::binary).write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
        return fileImage(path, storage, image);
    };
    CHECK(opens(whole));
    CHECK(!opens(""));
    CHECK(!opens("not an exe"));
    CHECK(!opens(std::string(1 << 20, 'M')));
    for (const size_t length : {size_t{1}, size_t{63}, size_t{64}, size_t{200}, size_t{600}, size_t{4096}, whole.size() / 2})
        CHECK(!opens(whole.substr(0, length)));
    std::string distant = whole;
    distant[0x3C] = distant[0x3D] = distant[0x3E] = '\xFF';   // the headers are said to lie far behind the end of the file
    CHECK(!opens(distant));
    CHECK(!fileImage(L"out/no such file.exe", storage, image));
    _wremove(path);
}
