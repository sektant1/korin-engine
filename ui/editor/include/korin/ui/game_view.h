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

    GameView(TextureId texture, int width, int height) { setTexture(texture, width, height); }

    void setTexture(TextureId texture, int width, int height);

    void setPlaying(bool playing) { m_playing = playing; }

    bool ready() const { return m_texture != kNoTexture && m_width > 0 && m_height > 0; }

    Rect imageRect() const { return m_image; }

    std::optional<TexturePoint> toTexture(int x, int y) const;

    std::string title() const override { return "game"; }

    std::string type() const override { return "game"; }

    void draw(Canvas&, Rect, bool) override;
    StatusLine status() const override;

    bool passthrough() const override { return m_playing && ready(); }

    InputTarget inputTarget() const override { return InputTarget::Game; }

  private:
    friend class Editor;
    TextureId m_texture = kNoTexture;
    int m_width = 0, m_height = 0;
    bool m_playing = false;
    Rect m_image;
};

} // namespace kr::ui
