// Our hook goes on top of another mod's: the real MinHook on functions that somebody has changed before us.
#include "check.h"

#include <MinHook.h>   // after check.h: windows.h defines "near" and "far"

#include <algorithm>
#include <cstring>
#include <initializer_list>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "game/hook.h"

namespace {

using Function = uint64_t (*)(uint64_t a, uint64_t b);

std::string trace;   // who was called, in this order
Function pastOurs = nullptr, pastForeign = nullptr;

uint64_t ours(uint64_t a, uint64_t b) {
    trace += "ours ";
    return pastOurs(a, b);
}
uint64_t foreign(uint64_t a, uint64_t b) {   // the other mod's hook of the whole function
    trace += "foreign ";
    return pastForeign(a, b);
}
void foreignInside() { trace += "foreign "; }   // the other mod's code in the middle of the function
void inner() { trace += "inner "; }             // what the game's function calls there
uint64_t body(uint64_t a, uint64_t b) {         // the rest of the game's function
    trace += "game ";
    return a * 10 + b;
}

// A page for a function of the game and for what the other mod adds.
struct Code {
    uint8_t* const page = static_cast<uint8_t*>(VirtualAlloc(nullptr, 0x1000, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE));
    uint8_t* const relay = page + 0x800;   // the other mod's
    std::vector<uint8_t> whole;            // the start of the function before anybody has changed it

    ~Code() { VirtualFree(page, 0, MEM_RELEASE); }
    Function function() const { return reinterpret_cast<Function>(page); }
    std::vector<uint8_t> start() const { return {page, page + 0x40}; }
};
uint8_t* put(uint8_t* at, std::initializer_list<uint8_t> bytes) { return std::copy(bytes.begin(), bytes.end(), at); }
uint8_t* near32(uint8_t* at, std::initializer_list<uint8_t> opcode, const uint8_t* to) {   // a jump or a call with a 32-bit distance
    at = put(at, opcode);
    const auto by = static_cast<int32_t>(to - (at + 4));
    std::memcpy(at, &by, sizeof by);
    return at + sizeof by;
}
template <class To>
uint8_t* far64(uint8_t* at, To to) {   // jmp [rip+0], and the address behind it
    at = put(at, {0xFF, 0x25, 0, 0, 0, 0});
    std::memcpy(at, &to, sizeof to);
    return at + sizeof to;
}
template <class To>
uint8_t* call(uint8_t* at, To to) {   // mov rax, address; call rax
    at = put(at, {0x48, 0xB8});
    std::memcpy(at, &to, sizeof to);
    return put(at + sizeof to, {0xFF, 0xD0});
}

// The first bytes of the game's SetText: nothing is done without a text.
struct LikeSetText : Code {
    uint8_t* const nothing = page + 0x100;
    LikeSetText() {
        put(nothing, {0x31, 0xC0, 0xC3});                       // return 0
        uint8_t* at = put(page, {0x48, 0x85, 0xD2});            // is the second argument 0?
        at = near32(at, {0x0F, 0x84}, nothing);
        at = call(put(at, {0x48, 0x83, 0xEC, 0x28}), &body);    // +9
        put(at, {0x48, 0x83, 0xC4, 0x28, 0xC3});
        whole = start();
    }
};

// The first bytes of the game's ParseMarkup, up to the call at +1E and the call itself.
struct LikeParseMarkup : Code {
    static constexpr size_t kCall = 0x1E, kAfter = 0x23;
    explicit LikeParseMarkup(Function rest = &body) {
        far64(page + 0x100, &inner);
        uint8_t* at = put(page, {0x48, 0x89, 0x5C, 0x24, 0x10, 0x48, 0x89, 0x6C, 0x24, 0x18, 0x48, 0x89, 0x74, 0x24, 0x20, 0x57, 0x41, 0x56,
                                 0x41, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x4C, 0x8B, 0xFA, 0x48, 0x8B, 0xF1});
        CHECK_EQ(at - page, kCall);
        at = near32(at, {0xE8}, page + 0x100);
        at = call(put(at, {0x48, 0x8B, 0xCE, 0x49, 0x8B, 0xD7}), rest);   // with the arguments it was given
        put(at, {0x48, 0x8B, 0x5C, 0x24, 0x48, 0x48, 0x8B, 0x6C, 0x24, 0x50, 0x48, 0x8B, 0x74, 0x24, 0x58, 0x48, 0x83, 0xC4, 0x20,
                 0x41, 0x5F, 0x41, 0x5E, 0x5F, 0xC3});
        whole = start();
    }
};

// The other mod's own way to the first `size` bytes, which can stand anywhere, and to the rest of the function.
void keepStart(Code& code, size_t size) {
    uint8_t* const kept = code.page + 0x900;
    std::memcpy(kept, code.page, size);
    far64(kept + size, code.page + size);
    pastForeign = reinterpret_cast<Function>(kept);
}

const char* hook(Code& code, Function by = &ours) {
    return rg::createHook(code.page, reinterpret_cast<void*>(by), reinterpret_cast<void**>(&pastOurs));
}

// `before`: who is called before we come. Afterwards the same ones have to be called after us.
// `left`: who is called when the other mod takes its patch away first.
void hookOnTop(Code& code, const std::string& before, const std::string& left) {
    const Function function = code.function();
    const auto calls = [&](const std::string& expected) {
        trace.clear();
        CHECK_EQ(function(3, 4), 34);
        CHECK_EQ(trace, expected);
    };
    calls(before);
    const std::vector<uint8_t> was = code.start();
    if (!CHECK_EQ(MH_Initialize(), MH_OK)) return;
    CHECK_EQ(hook(code), nullptr);
    CHECK_EQ(MH_EnableHook(code.page), MH_OK);
    calls("ours " + before);
    const std::vector<uint8_t> now = code.start();
    CHECK_EQ(now[0], 0xE9);
    CHECK(std::equal(was.begin() + 5, was.end(), now.begin() + 5));   // nothing else is touched, so a patch further on stays

    CHECK_EQ(MH_DisableHook(code.page), MH_OK);
    CHECK(code.start() == was);
    calls(before);

    // It puts its bytes back without looking what stands there now. At the start that ends our hook too, but the game goes on.
    CHECK_EQ(MH_EnableHook(code.page), MH_OK);
    size_t first = 0, last = was.size();
    while (first < last && was[first] == code.whole[first]) ++first;
    while (first < last && was[last - 1] == code.whole[last - 1]) --last;
    std::copy(code.whole.begin() + first, code.whole.begin() + last, code.page + first);
    calls(left);
    CHECK_EQ(MH_Uninitialize(), MH_OK);
}

// Some mods look at the return address and do their work only when the game itself calls.
const void* gameReturn = nullptr;
uint64_t foreignForGame(uint64_t a, uint64_t b) {
    if (__builtin_return_address(0) == gameReturn) trace += "foreign ";
    return pastForeign(a, b);
}
// The second argument points to the text of a file, as in ParseMarkup.
uint64_t readFile(uint64_t a, uint64_t file) {
    trace += *reinterpret_cast<std::string_view*>(file);
    return a * 10;
}
std::optional<uint64_t> takeOurFile(uint64_t a, uint64_t file) {
    std::string_view& text = *reinterpret_cast<std::string_view*>(file);
    if (text != "our file") return {};
    const std::string_view was = text;
    const std::string changed = std::string(text) + " and rows";
    trace += "ours ";
    text = changed;
    const uint64_t result = pastOurs(a, file);
    text = was;
    return result + 1;
}

}  // namespace

TEST(on_an_untouched_function) {
    LikeSetText text;
    hookOnTop(text, "game ", "ours game ");
    LikeParseMarkup markup;
    hookOnTop(markup, "inner game ", "ours inner game ");
}

TEST(on_a_near_jump_at_the_start) {   // E9 and the rest of the instruction it has cut, as in SetText
    LikeSetText code;
    uint8_t* kept = put(code.page + 0x900, {0x48, 0x85, 0xD2});   // the start again, with the distance from its new place
    far64(near32(kept, {0x0F, 0x84}, code.nothing), code.page + 9);
    pastForeign = reinterpret_cast<Function>(code.page + 0x900);
    far64(code.relay, &foreign);
    put(near32(code.page, {0xE9}, code.relay), {0x90, 0x90, 0x90, 0x90});
    hookOnTop(code, "foreign game ", "game ");
}

TEST(on_a_far_jump_at_the_start) {   // FF 25 00000000 and the address: longer than our own jump
    LikeParseMarkup code;
    keepStart(code, 15);
    put(far64(code.page, &foreign), {0x90});
    hookOnTop(code, "foreign inner game ", "inner game ");
}

TEST(on_a_patch_in_the_middle) {   // +1E, as in ParseMarkup: E8 has become E9
    LikeParseMarkup code;
    far64(call(call(code.relay, &foreignInside), &inner), code.page + LikeParseMarkup::kAfter);
    near32(code.page + LikeParseMarkup::kCall, {0xE9}, code.relay);
    hookOnTop(code, "foreign inner game ", "ours inner game ");
}

TEST(on_a_jump_at_the_start_and_a_patch_in_the_middle) {
    LikeParseMarkup code;
    keepStart(code, 5);
    far64(code.relay, &foreign);
    near32(code.page, {0xE9}, code.relay);
    uint8_t* const inside = code.relay + 0x40;
    far64(call(call(inside, &foreignInside), &inner), code.page + LikeParseMarkup::kAfter);
    near32(code.page + LikeParseMarkup::kCall, {0xE9}, inside);
    hookOnTop(code, "foreign foreign inner game ", "inner game ");
}

TEST(a_call_we_do_not_take_comes_from_the_game) {
    LikeParseMarkup code(&readFile);
    keepStart(code, 15);
    put(far64(code.page, &foreignForGame), {0x90});
    uint8_t* const loader = code.page + 0x200;   // the game's function with the only call of this one
    uint8_t* const after = near32(put(loader, {0x48, 0x83, 0xEC, 0x28}), {0xE8}, code.page);
    put(after, {0x48, 0x83, 0xC4, 0x28, 0xC3});
    gameReturn = after;

    std::string_view file;
    const auto load = [&](std::string_view text) {
        trace.clear();
        file = text;
        return reinterpret_cast<Function>(loader)(3, reinterpret_cast<uint64_t>(&file));
    };
    CHECK_EQ(load("a file"), 30);
    CHECK_EQ(trace, "foreign inner a file");
    if (!CHECK_EQ(MH_Initialize(), MH_OK)) return;
    CHECK_EQ(hook(code, rg::takeOrPass<takeOurFile, &pastOurs>), nullptr);
    CHECK_EQ(MH_EnableHook(code.page), MH_OK);

    CHECK_EQ(load("a file"), 30);
    CHECK_EQ(trace, "foreign inner a file");   // as without us
    CHECK_EQ(file, "a file");

    CHECK_EQ(load("our file"), 31);
    CHECK_EQ(trace, "ours inner our file and rows");   // this call is ours, and the other mod sees that
    CHECK_EQ(file, "our file");
    CHECK_EQ(MH_Uninitialize(), MH_OK);
}

// Like the game's parser of .xml files: the fifth argument lies on the stack, in the caller's part of it.
using Five = uint64_t (*)(uint64_t a, uint64_t b, uint64_t c, uint8_t d, uint64_t e);
uint64_t theirFive(uint64_t a, uint64_t b, uint64_t c, uint8_t d, uint64_t e) {
    trace += __builtin_return_address(0) == gameReturn ? "game " : "somebody ";
    return a * 10000 + b * 1000 + c * 100 + d * 10 + e;
}
Five pastFive = theirFive;
std::optional<uint64_t> takeFive(uint64_t a, uint64_t b, uint64_t c, uint8_t d, uint64_t e) {
    if (e != 9) return {};
    trace += "ours ";
    return pastFive(a, b, c, d, e - 1) + 100000;
}

TEST(a_call_with_five_arguments) {
    Code code;
    // sub rsp, 38; mov rax, [rsp+60]; mov [rsp+20], rax; call; add rsp, 38; ret
    uint8_t* const at = put(code.page, {0x48, 0x83, 0xEC, 0x38, 0x48, 0x8B, 0x44, 0x24, 0x60, 0x48, 0x89, 0x44, 0x24, 0x20});
    uint8_t* const after = near32(at, {0xE8}, code.relay);
    put(after, {0x48, 0x83, 0xC4, 0x38, 0xC3});
    gameReturn = after;
    const auto game = reinterpret_cast<Five>(code.page);

    far64(code.relay, &theirFive);
    trace.clear();
    CHECK_EQ(game(1, 2, 3, 4, 5), 12345);
    CHECK_EQ(trace, "game ");
    const Five ours = rg::takeOrPass<takeFive, &pastFive>;
    far64(code.relay, ours);
    trace.clear();
    CHECK_EQ(game(1, 2, 3, 4, 5), 12345);   // passed on, as without us
    CHECK_EQ(trace, "game ");
    trace.clear();
    CHECK_EQ(game(1, 2, 3, 4, 9), 112348);   // taken, and ours is the one that calls
    CHECK_EQ(trace, "ours somebody ");
}

// The other mod waits for the exception at this very address. MinHook would move the breakpoint to its own memory, where nobody expects
// it, and the game would crash.
TEST(not_on_a_breakpoint_at_the_start) {
    LikeSetText code;
    code.page[0] = 0xCC;
    const std::vector<uint8_t> was = code.start();
    if (!CHECK_EQ(MH_Initialize(), MH_OK)) return;
    const char* const why = hook(code);
    CHECK(why && std::string_view(why).find("breakpoint") != std::string_view::npos);
    MH_EnableHook(MH_ALL_HOOKS);
    CHECK(code.start() == was);

    code.page[0] = code.whole[0];   // MinHook's own refusals have their names
    CHECK_EQ(hook(code), nullptr);
    CHECK_EQ(hook(code), "MH_ERROR_ALREADY_CREATED");
    CHECK_EQ(MH_Uninitialize(), MH_OK);
}
