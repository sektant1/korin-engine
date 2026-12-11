#pragma once

#include <cstdio>
#include <type_traits>

// Minimal test framework. Tests register themselves at static-init time into an intrusive list;
// the runner (test_main.cpp) executes them and exits non-zero if any check failed.
//
//   KR_TEST(addsNumbers) {
//       KR_CHECK(1 + 1 == 2);
//       KR_CHECK_EQ(add(2, 3), 5);
//   }
//
// Checks are non-fatal: a failing check records the failure and the test keeps running.
// KR_CHECK_EQ on `const char*` compares pointers, not contents.

namespace kr::test {

using TestFn = void (*)();

/// One registered test. Instances are file-scope statics created by KR_TEST. Not thread-safe.
struct Reg {
    Reg(const char* testName, TestFn testFn, const char* testFile, int testLine);

    const char* name;
    TestFn fn;
    const char* file;
    int line;
    Reg* next = nullptr;
};

/// Records a failed KR_CHECK in the currently running test.
void fail(const char* file, int line, const char* expr);

/// Records a failed KR_CHECK_EQ with both values already formatted.
void failEq(
    const char* file, int line, const char* exprA, const char* exprB, const char* valueA, const char* valueB);

namespace detail {

inline constexpr int kValueBufferSize = 64;

template <typename T>
void formatValue(char (&out)[kValueBufferSize], const T& value) {
    using V = std::remove_cvref_t<T>;
    if constexpr (std::is_same_v<V, bool>) {
        std::snprintf(out, sizeof(out), "%s", value ? "true" : "false");
    } else if constexpr (std::is_same_v<V, char>) {
        std::snprintf(out, sizeof(out), "'%c'", value);
    } else if constexpr (std::is_enum_v<V>) {
        formatValue(out, static_cast<std::underlying_type_t<V>>(value));
    } else if constexpr (std::is_integral_v<V> && std::is_signed_v<V>) {
        std::snprintf(out, sizeof(out), "%lld", static_cast<long long>(value));
    } else if constexpr (std::is_integral_v<V>) {
        std::snprintf(out, sizeof(out), "%llu", static_cast<unsigned long long>(value));
    } else if constexpr (std::is_floating_point_v<V>) {
        std::snprintf(out, sizeof(out), "%.9g", static_cast<double>(value));
    } else if constexpr (std::is_same_v<std::decay_t<V>, const char*> ||
                         std::is_same_v<std::decay_t<V>, char*>) {
        std::snprintf(out, sizeof(out), "\"%s\"", value);
    } else if constexpr (std::is_pointer_v<V> || std::is_null_pointer_v<V>) {
        std::snprintf(out, sizeof(out), "%p", static_cast<const void*>(value));
    } else {
        std::snprintf(out, sizeof(out), "<unprintable>");
    }
}

template <typename A, typename B>
void failEq(const char* file, int line, const char* exprA, const char* exprB, const A& a, const B& b) {
    char valueA[kValueBufferSize] = {};
    char valueB[kValueBufferSize] = {};
    formatValue(valueA, a);
    formatValue(valueB, b);
    ::kr::test::failEq(file, line, exprA, exprB, valueA, valueB);
}

} // namespace detail
} // namespace kr::test

#define KR_TEST(name)                                                                                        \
    static void name();                                                                                      \
    static ::kr::test::Reg name##_krTestReg{#name, &name, __FILE__, __LINE__};                               \
    static void name()

#define KR_CHECK(expr)                                                                                       \
    do {                                                                                                     \
        if (!(expr)) {                                                                                       \
            ::kr::test::fail(__FILE__, __LINE__, #expr);                                                     \
        }                                                                                                    \
    } while (0)

#define KR_CHECK_EQ(a, b)                                                                                    \
    do {                                                                                                     \
        const auto& krCheckA = (a);                                                                          \
        const auto& krCheckB = (b);                                                                          \
        if (!(krCheckA == krCheckB)) {                                                                       \
            ::kr::test::detail::failEq(__FILE__, __LINE__, #a, #b, krCheckA, krCheckB);                      \
        }                                                                                                    \
    } while (0)
