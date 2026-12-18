#include "vimkorin/error.hpp"

#include "exceptions.hpp"

#include <cstdio>
#include <cstdlib>
#include <stdexcept>

namespace vimkorin {

namespace {
FatalHandler g_handler = nullptr;
}

FatalHandler set_fatal_handler(FatalHandler handler) {
    const FatalHandler previous = g_handler;
    g_handler = handler;
    return previous;
}

void fatal(const std::string& message) {
    if (g_handler) g_handler(message.c_str());
#if VIMKORIN_EXCEPTIONS
    else throw std::runtime_error(message);
#endif
    std::fprintf(stderr, "vimkorin: fatal: %s\n", message.c_str());
    std::abort();
}

}  // namespace vimkorin
