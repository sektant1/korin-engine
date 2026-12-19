#include "korin/ui/game_view.h"

#include <algorithm>

namespace kr::ui {

void GameView::setTexture(TextureId texture, int width, int height) {
    if (m_width != width || m_height != height || texture == kNoTexture) {
        m_image = {};
    }
    m_texture = texture;
    m_width = width;
    m_height = height;
}

void GameView::draw(Canvas& canvas, Rect area, bool) {
    canvas.fill(area, Token::Desk);
    m_image = {};
    if (!ready() || area.empty()) {
        return;
    }
    const int w =
        static_cast<int>(std::clamp<std::int64_t>(std::int64_t(area.h) * m_width / m_height, 1, area.w));
    const int h =
        static_cast<int>(std::clamp<std::int64_t>(std::int64_t(area.w) * m_height / m_width, 1, area.h));
    m_image = {area.x + (area.w - w) / 2, area.y + (area.h - h) / 2, w, h};
    canvas.image(m_image, m_texture);
}

std::optional<TexturePoint> GameView::toTexture(int x, int y) const {
    if (x < m_image.x || x >= m_image.right() || y < m_image.y || y >= m_image.bottom()) {
        return {};
    }
    return TexturePoint{static_cast<int>(std::int64_t(x - m_image.x) * m_width / m_image.w),
                        static_cast<int>(std::int64_t(y - m_image.y) * m_height / m_image.h)};
}

StatusLine GameView::status() const {
    auto s = Buffer::status();
    s.fields = {std::to_string(m_width) + "x" + std::to_string(m_height)};
    return s;
}

} // namespace kr::ui
