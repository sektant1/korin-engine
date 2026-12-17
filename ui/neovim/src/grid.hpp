#pragma once

#include "rpc.hpp"
#include "vimkorin/text_buffer.hpp"

namespace vimkorin::neovim {

class Redraw {
public:
    explicit Redraw(Palette palette = {}) : palette_(palette) {}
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
    Palette palette_;
    std::map<int, TextState> pending_;
    std::map<int, TextCell> highlights_;
    TextPrompt prompt_pending_;
    TextPopup popup_pending_;
    Mode mode_ = Mode::normal;
};

}
