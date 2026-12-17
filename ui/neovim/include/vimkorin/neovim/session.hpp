#pragma once

#include "vimkorin/text_buffer.hpp"
#include <memory>

namespace vimkorin::neovim {

struct SessionOptions {
    std::string executable = "nvim";
    int timeout_ms = 1000;
    Palette palette;
};

class Session {
public:
    explicit Session(SessionOptions options = {});
    ~Session();
    Session(const Session&) = delete;
    Session& operator=(const Session&) = delete;
    std::shared_ptr<TextBuffer> create_view();
    std::shared_ptr<TextBuffer> split_view(const TextBuffer&);
    CommandResult focus(TextBuffer&);
    CommandResult close(TextBuffer&, bool force = false);
    bool poll();
    const TextPrompt& prompt() const;
    const TextPopup& popup() const;
    const CommandResult& message() const;
    bool alive() const;
private:
    struct Impl;
    std::shared_ptr<Impl> impl_;
};

}
