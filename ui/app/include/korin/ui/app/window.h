// App helper: SDL3 window with a Vulkan surface, for standalone tools and the sandbox.
// Owns SDL init/quit. Engines that host Korin UI use their own window instead.
#pragma once

#include <string>

struct SDL_Window;

namespace kr::ui::app {

struct WindowDesc {
    std::string title = "korin";
    int width = 1280; // logical (window-manager) size
    int height = 800;
};

class Window {
  public:
    explicit Window(const WindowDesc& desc);
    ~Window();
    Window(const Window&) = delete;
    Window& operator=(const Window&) = delete;

    SDL_Window* sdl() const { return m_window; }

    // Drawable size in physical pixels.
    void pixelSize(int& w, int& h) const;

  private:
    SDL_Window* m_window = nullptr;
};

} // namespace kr::ui::app
