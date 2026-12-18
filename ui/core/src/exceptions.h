// Internal: the core builds with and without C++ exceptions (-fno-exceptions). Host
// callbacks (a TextBackend, a command) may throw in an exceptions build; guarded()
// turns that into an error value there and is a plain call otherwise.
#pragma once

#include <charconv>
#include <exception>
#include <optional>
#include <string_view>
#include <system_error>

#if defined(__cpp_exceptions) || defined(__EXCEPTIONS) || defined(_CPPUNWIND)
#define KR_UI_EXCEPTIONS 1
#else
#define KR_UI_EXCEPTIONS 0
#endif

namespace kr::ui::detail {

// f(); an exception from it becomes on_error(what) (both return the same type).
template <class F, class OnError>
decltype(auto) guarded(F&& f, OnError&& on_error) {
#if KR_UI_EXCEPTIONS
    try {
        return f();
    } catch (const std::exception& e) {
        return on_error(e.what());
    }
#else
    (void)on_error;
    return f();
#endif
}

// A whole decimal integer with an optional sign, surrounding spaces allowed;
// nullopt for anything else or out of range. Never throws (unlike std::stoi).
template <class Int>
std::optional<Int> parse_int(std::string_view s) {
    while (!s.empty() && s.front() == ' ') {
        s.remove_prefix(1);
    }
    while (!s.empty() && s.back() == ' ') {
        s.remove_suffix(1);
    }
    if (!s.empty() && s.front() == '+') {
        s.remove_prefix(1);
    }
    if (s.empty()) {
        return std::nullopt;
    }
    Int value{};
    const auto [end, ec] = std::from_chars(s.data(), s.data() + s.size(), value);
    if (ec != std::errc{} || end != s.data() + s.size()) {
        return std::nullopt;
    }
    return value;
}

} // namespace kr::ui::detail
