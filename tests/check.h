#pragma once
// A tiny test framework: TEST(name) { CHECK(...); }. tests/main.cpp runs the tests from the repository's root folder.
//
// A failed check is printed and counted, and the test goes on. Every check returns bool: if (!CHECK(p)) return;
// CHECK_EQ compares text as text and numbers by value, whatever their types. To have your own struct printed, write
// std::string describe(const T&) next to it. SKIP("why") leaves the test; it works only in the body of a TEST.
#include <cmath>
#include <concepts>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

namespace check {

struct Case {
    const char* file;
    const char* name;
    void (*body)();
};
inline std::vector<Case>& cases() {
    static std::vector<Case> all;
    return all;
}
struct Add {
    Add(const char* file, const char* name, void (*body)()) { cases().push_back({file, name, body}); }
};

inline int failures = 0;       // in the running test
inline std::string skipped;    // why the running test was skipped

inline bool report(bool ok, const char* file, int line, const std::string& text) {
    constexpr int kPrinted = 10;
    if (ok) return true;
    if (++failures <= kPrinted) std::printf("  %s:%d: %s\n", file, line, text.c_str());
    if (failures == kPrinted + 1) std::printf("  ... more failures in this test\n");
    return false;
}

template <class T>
constexpr bool isText = std::is_convertible_v<const T&, std::string_view> && !std::is_null_pointer_v<T>;

template <class T>
constexpr bool isNumber = [] {
    if constexpr (requires(const T& v) { +v; }) return std::is_integral_v<decltype(+std::declval<const T&>())>;
    else return false;
}();

template <class T>
std::string_view text(const T& v) {
    if constexpr (std::is_pointer_v<T>) return v ? std::string_view(v) : std::string_view("(null)");
    else return v;
}

template <class A, class B>
bool same(const A& a, const B& b) {
    if constexpr (isText<A> && isText<B>) return text(a) == text(b);
    else if constexpr (isNumber<A> && isNumber<B>) return std::cmp_equal(+a, +b);
    else return a == b;
}

template <class T>
std::string show(const T& v) {
    if constexpr (requires { { describe(v) } -> std::convertible_to<std::string>; }) return describe(v);
    else if constexpr (isText<T>) return '"' + std::string(text(v)) + '"';
    else if constexpr (std::is_same_v<T, bool>) return v ? "true" : "false";
    else if constexpr (std::is_enum_v<T>) return std::to_string(+static_cast<std::underlying_type_t<T>>(v));
    else if constexpr (std::is_integral_v<T>) return std::to_string(+v);
    else if constexpr (std::is_floating_point_v<T>) {
        char buffer[40];
        std::snprintf(buffer, sizeof buffer, "%.17g", static_cast<double>(v));
        return buffer;
    } else return "(value without describe)";
}

template <class A, class B>
bool equal(const A& a, const B& b, const char* what, const char* file, int line) {
    return same(a, b) || report(false, file, line, std::string(what) + ": " + show(a) + " and " + show(b));
}

inline bool near(double a, double b, double by, const char* what, const char* file, int line) {
    return std::abs(a - b) <= by || report(false, file, line, std::string(what) + ": " + show(a) + " and " + show(b));
}

}  // namespace check

#define TEST(name)                                                       \
    static void test_##name();                                           \
    static const check::Add add_##name{__FILE__, #name, test_##name};    \
    static void test_##name()
#define CHECK(...) check::report(static_cast<bool>(__VA_ARGS__), __FILE__, __LINE__, #__VA_ARGS__)
#define CHECK_EQ(a, b) check::equal((a), (b), #a " == " #b, __FILE__, __LINE__)
#define CHECK_NEAR(a, b, by) check::near((a), (b), (by), #a " ~ " #b, __FILE__, __LINE__)
#define SKIP(why)             \
    do {                      \
        check::skipped = why; \
        return;               \
    } while (false)
