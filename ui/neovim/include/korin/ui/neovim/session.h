#pragma once

#include "korin/ui/text_buffer.h"

#include <memory>

namespace kr::ui::neovim {

struct SessionOptions {
    std::string executable = "nvim";
    int timeout_ms = 1000;
    Palette palette;
};

class Session final : public TextBackend {
  public:
    explicit Session(SessionOptions options = {});
    ~Session() override;
    Session(const Session&) = delete;
    Session& operator=(const Session&) = delete;
    std::shared_ptr<TextBuffer> create_view() override;
    std::shared_ptr<TextBuffer> split_view(const TextBuffer&) override;
    CommandResult focus(TextBuffer&) override;
    CommandResult close(TextBuffer&, bool force = false) override;
    bool poll() override;
    const TextPrompt& prompt() const override;
    const TextPopup& popup() const override;
    const CommandResult& message() const override;
    bool alive() const override;

  private:
    struct Impl;
    std::shared_ptr<Impl> impl_;
};

} // namespace kr::ui::neovim
