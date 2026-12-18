#pragma once

#include "korin/ui/buffer.h"

#include <optional>

namespace kr::ui {

struct TexturePoint {
    int x, y;
};

class GameView final : public Buffer {
  public:
    GameView() = default;

    GameView(TextureId texture, int width, int height) { set_texture(texture, width, height); }

    void set_texture(TextureId texture, int width, int height);

    void set_playing(bool playing) { playing_ = playing; }

    bool ready() const { return texture_ != kNoTexture && width_ > 0 && height_ > 0; }

    Rect image_rect() const { return image_; }

    std::optional<TexturePoint> to_texture(int x, int y) const;

    std::string title() const override { return "game"; }

    std::string type() const override { return "game"; }

    void draw(Canvas&, Rect, bool) override;
    StatusLine status() const override;

    bool passthrough() const override { return playing_ && ready(); }

    InputTarget input_target() const override { return InputTarget::game; }

  private:
    friend class Editor;
    TextureId texture_ = kNoTexture;
    int width_ = 0, height_ = 0;
    bool playing_ = false;
    Rect image_;
};

} // namespace kr::ui
