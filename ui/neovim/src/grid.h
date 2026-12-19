#pragma once

#include "korin/ui/text_buffer.h"

#include "rpc.h"

namespace kr::ui::neovim {

class Redraw {
  public:
    explicit Redraw(Palette palette = {}) : m_palette(palette) {}

    void apply(std::string_view name, const msgpack::object& args);
    void batch(const msgpack::object& events);
    std::map<int, TextState> states;
    std::map<int, int> windows;
    TextPrompt prompt;
    TextPopup popup;
    CommandResult message;
    std::uint64_t revision = 0;

  private:
    Token token(int rgb, Token fallback) const;
    Palette m_palette;
    std::map<int, TextState> m_pending;
    std::map<int, TextCell> m_highlights;
    TextPrompt m_promptPending;
    TextPopup m_popupPending;
    Mode m_mode = Mode::Normal;
};

} // namespace kr::ui::neovim
