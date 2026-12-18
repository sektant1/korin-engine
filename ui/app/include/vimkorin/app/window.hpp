// App helper: SDL3 window with a Vulkan surface, for standalone tools and the sandbox.
// Owns SDL init/quit. Engines that host vim-korin use their own window instead.
#pragma once

#include <string>

struct SDL_Window;

namespace vimkorin::app {

struct WindowDesc {
    std::string title = "vim-korin";
    int width  = 1280;  // logical (window-manager) size
    int height = 800;
};

class Window {
public:
    explicit Window(const WindowDesc& desc);
    ~Window();
    Window(const Window&) = delete;
    Window& operator=(const Window&) = delete;

    SDL_Window* sdl() const { return window_; }
    // Drawable size in physical pixels.
    void pixel_size(int& w, int& h) const;

private:
    SDL_Window* window_ = nullptr;
};

}  // namespace vimkorin::app
