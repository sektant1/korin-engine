// The host's system clipboard, like ImGui's GetClipboardTextFn / SetClipboardTextFn.
// Platform backends make one (vimkorin::sdl3::clipboard, vimkorin::glfw::clipboard);
// Workspace::set_clipboard installs it.
#pragma once

#include <functional>
#include <string>
#include <string_view>

namespace vimkorin {

struct Clipboard {
    std::function<std::string()> get;            // UTF-8; empty when there is nothing
    std::function<void(std::string_view)> set;   // UTF-8
};

}  // namespace vimkorin
