#include <cstdio>
#include <cstring>

#include "test.h"

// Usage: korin_tests [--list] [filter...]
// A test runs if its name contains any filter substring (all tests when no filter is given).
// Exit code: 0 = all selected tests passed, 1 = a check failed or no test matched the filters.

namespace kr::test {
namespace {

// Zero-initialized before any dynamic initialization, so Reg constructors in other TUs may use them.
Reg* g_head = nullptr;
Reg* g_tail = nullptr;
int g_currentFailures = 0;

bool matchesFilters(const char* name, int filterCount, char** filters) {
    if (filterCount == 0) {
        return true;
    }
    for (int i = 0; i < filterCount; ++i) {
        if (std::strstr(name, filters[i]) != nullptr) {
            return true;
        }
    }
    return false;
}

} // namespace

Reg::Reg(const char* testName, TestFn testFn, const char* testFile, int testLine)
    : name(testName), fn(testFn), file(testFile), line(testLine) {
    if (g_tail == nullptr) {
        g_head = this;
    } else {
        g_tail->next = this;
    }
    g_tail = this;
}

void fail(const char* file, int line, const char* expr) {
    ++g_currentFailures;
    std::fprintf(stderr, "%s:%d: check failed: %s\n", file, line, expr);
}

void failEq(const char* file,
            int line,
            const char* exprA,
            const char* exprB,
            const char* valueA,
            const char* valueB) {
    ++g_currentFailures;
    std::fprintf(stderr,
                 "%s:%d: check failed: %s == %s\n    left:  %s\n    right: %s\n",
                 file,
                 line,
                 exprA,
                 exprB,
                 valueA,
                 valueB);
}

} // namespace kr::test

int main(int argc, char** argv) {
    using kr::test::Reg;

    bool listOnly = false;
    int filterCount = 0;
    char** filters = argv + 1;
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--list") == 0) {
            listOnly = true;
        } else {
            filters[filterCount++] = argv[i];
        }
    }

    int ran = 0;
    int failed = 0;
    for (Reg* reg = kr::test::g_head; reg != nullptr; reg = reg->next) {
        if (!kr::test::matchesFilters(reg->name, filterCount, filters)) {
            continue;
        }
        if (listOnly) {
            std::printf("%s\n", reg->name);
            continue;
        }

        std::printf("[ RUN      ] %s\n", reg->name);
        std::fflush(stdout);
        kr::test::g_currentFailures = 0;
        reg->fn();
        ++ran;
        if (kr::test::g_currentFailures == 0) {
            std::printf("[       OK ] %s\n", reg->name);
        } else {
            ++failed;
            std::printf("[  FAILED  ] %s (%s:%d)\n", reg->name, reg->file, reg->line);
        }
        std::fflush(stdout);
    }

    if (listOnly) {
        return 0;
    }
    if (ran == 0) {
        std::fprintf(stderr, "no tests matched\n");
        return 1;
    }
    std::printf("%d test(s) ran, %d passed, %d failed\n", ran, ran - failed, failed);
    return failed == 0 ? 0 : 1;
}
