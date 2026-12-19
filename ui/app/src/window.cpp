#include "korin/ui/app/window.h"

#include <SDL3/SDL.h>
#include <SDL3/SDL_vulkan.h>
#include <stdexcept>

namespace kr::ui::app {

Window::Window(const WindowDesc& desc) {
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        throw std::runtime_error(std::string("SDL_Init: ") + SDL_GetError());
    }
    m_window = SDL_CreateWindow(desc.title.c_str(),
                                desc.width,
                                desc.height,
                                SDL_WINDOW_VULKAN | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY);
    if (!m_window) {
        SDL_Quit();
        throw std::runtime_error(std::string("SDL_CreateWindow: ") + SDL_GetError());
    }
}

Window::~Window() {
    if (m_window) {
        SDL_DestroyWindow(m_window);
    }
    SDL_Quit();
}

void Window::pixelSize(int& w, int& h) const {
    SDL_GetWindowSizeInPixels(m_window, &w, &h);
}

} // namespace kr::ui::app
