// Fatal errors: the few the core cannot report as a CommandResult (a font that does
// not load in the FontAtlas constructor). Builds with and without C++ exceptions.
#pragma once

#include <string>

namespace vimkorin {

// Called with the message. It must not return: throw, longjmp or abort. If it
// returns, the program aborts.
using FatalHandler = void (*)(const char* message);

// Replaces the handler (null: the default) and returns the previous one. Default:
// throws std::runtime_error when built with exceptions, else prints the message to
// stderr and aborts.
FatalHandler set_fatal_handler(FatalHandler handler);

[[noreturn]] void fatal(const std::string& message);

}  // namespace vimkorin
