#include "game/image.h"

#include <windows.h>

#include <algorithm>
#include <cstdio>
#include <memory>

namespace rg {
namespace {

constexpr uint32_t kHeaderRoom = 0x1000;      // more than any linker needs
constexpr uint32_t kMaxImage = 0x40000000;    // 1 GB; the game takes 0.3

const IMAGE_NT_HEADERS64* headers(const uint8_t* base, size_t readable) {
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    if (readable < sizeof *dos || dos->e_magic != IMAGE_DOS_SIGNATURE) return nullptr;
    const auto at = static_cast<uint32_t>(dos->e_lfanew);
    if (at >= readable || readable - at < sizeof(IMAGE_NT_HEADERS64)) return nullptr;
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + at);
    if (nt->Signature != IMAGE_NT_SIGNATURE || nt->OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC) return nullptr;
    const size_t table = reinterpret_cast<const uint8_t*>(IMAGE_FIRST_SECTION(nt)) - base;
    return table + nt->FileHeader.NumberOfSections * sizeof(IMAGE_SECTION_HEADER) <= readable ? nt : nullptr;
}

// The sections' names mean nothing in the game's exe (it is packed), their flags do. Code that can also be written is the packer's:
// it may close or change its pages at any moment, and it holds nothing the mod looks for.
bool isCode(DWORD flags) { return (flags & IMAGE_SCN_MEM_EXECUTE) && !(flags & IMAGE_SCN_MEM_WRITE); }

std::vector<Image::Part> partsOf(const IMAGE_NT_HEADERS64* nt) {
    std::vector<Image::Part> parts;
    const uint32_t end = nt->OptionalHeader.SizeOfImage;
    const IMAGE_SECTION_HEADER* section = IMAGE_FIRST_SECTION(nt);
    for (int i = 0; i < nt->FileHeader.NumberOfSections; ++i, ++section) {
        const uint32_t rva = section->VirtualAddress;
        const uint32_t size = section->Misc.VirtualSize ? section->Misc.VirtualSize : section->SizeOfRawData;
        if (rva < end && size) parts.push_back({rva, std::min(size, end - rva), isCode(section->Characteristics)});
    }
    return parts;
}

bool canRead(const MEMORY_BASIC_INFORMATION& m) {
    constexpr DWORD kRead = PAGE_READONLY | PAGE_READWRITE | PAGE_WRITECOPY | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY;
    return m.State == MEM_COMMIT && (m.Protect & kRead) && !(m.Protect & PAGE_GUARD);
}

// Calls use(first, last) for every run of readable memory in [from, to).
template <class F>
void readableRuns(const uint8_t* from, const uint8_t* to, F use) {
    const uint8_t* start = nullptr;
    while (from < to) {
        MEMORY_BASIC_INFORMATION m;
        if (!VirtualQuery(from, &m, sizeof m)) break;
        if (canRead(m)) start = start ? start : from;
        else if (start) use(start, from), start = nullptr;
        from = static_cast<const uint8_t*>(m.BaseAddress) + m.RegionSize;
    }
    if (start) use(start, std::min(from, to));
}

}  // namespace

Image moduleImage(void* module) {
    Image image;
    image.base = static_cast<const uint8_t*>(module);
    MEMORY_BASIC_INFORMATION m;
    if (!module || !VirtualQuery(module, &m, sizeof m) || !canRead(m)) return image;
    const size_t readable = static_cast<const uint8_t*>(m.BaseAddress) + m.RegionSize - image.base;
    const IMAGE_NT_HEADERS64* nt = headers(image.base, readable);
    if (!nt) return image;
    for (const Image::Part& part : partsOf(nt))   // a page the packer has closed would crash the search
        readableRuns(image.base + part.rva, image.base + part.rva + part.size, [&](const uint8_t* from, const uint8_t* to) {
            image.parts.push_back({static_cast<uint32_t>(from - image.base), static_cast<uint32_t>(to - from), part.code});
        });
    return image;
}

bool fileImage(const wchar_t* path, std::vector<uint8_t>& storage, Image& image) {
    image = {};
    const std::unique_ptr<FILE, int (*)(FILE*)> file(_wfopen(path, L"rb"), [](FILE* f) { return f ? std::fclose(f) : 0; });
    if (!file) return false;
    storage.assign(kHeaderRoom, 0);
    const size_t got = std::fread(storage.data(), 1, kHeaderRoom, file.get());
    const IMAGE_NT_HEADERS64* nt = headers(storage.data(), got);
    if (!nt || nt->OptionalHeader.SizeOfImage < kHeaderRoom || nt->OptionalHeader.SizeOfImage > kMaxImage) return false;

    storage.resize(nt->OptionalHeader.SizeOfImage);   // moves the headers with the rest
    nt = headers(storage.data(), got);
    const std::vector<Image::Part> parts = partsOf(nt);
    const std::vector<IMAGE_SECTION_HEADER> sections(IMAGE_FIRST_SECTION(nt), IMAGE_FIRST_SECTION(nt) + nt->FileHeader.NumberOfSections);
    for (const IMAGE_SECTION_HEADER& section : sections) {
        if (!section.SizeOfRawData || section.VirtualAddress >= storage.size()) continue;
        size_t size = std::min<size_t>(section.SizeOfRawData, storage.size() - section.VirtualAddress);
        if (section.Misc.VirtualSize) size = std::min<size_t>(size, section.Misc.VirtualSize);
        if (_fseeki64(file.get(), section.PointerToRawData, SEEK_SET) || std::fread(storage.data() + section.VirtualAddress, 1, size, file.get()) != size)
            return false;
    }
    image.base = storage.data();
    image.parts = parts;
    return true;
}

}  // namespace rg
