#include "korin/ui/game_view.h"

#include <algorithm>

namespace kr::ui {

void GameView::set_texture(TextureId texture, int width, int height) {
    if (width_ != width || height_ != height || texture == kNoTexture) {
        image_ = {};
    }
    texture_ = texture;
    width_ = width;
    height_ = height;
}

void GameView::draw(Canvas& canvas, Rect area, bool) {
    canvas.fill(area, Token::desk);
    image_ = {};
    if (!ready() || area.empty()) {
        return;
    }
    const int w =
        static_cast<int>(std::clamp<std::int64_t>(std::int64_t(area.h) * width_ / height_, 1, area.w));
    const int h =
        static_cast<int>(std::clamp<std::int64_t>(std::int64_t(area.w) * height_ / width_, 1, area.h));
    image_ = {area.x + (area.w - w) / 2, area.y + (area.h - h) / 2, w, h};
    canvas.image(image_, texture_);
}

std::optional<TexturePoint> GameView::to_texture(int x, int y) const {
    if (x < image_.x || x >= image_.right() || y < image_.y || y >= image_.bottom()) {
        return {};
    }
    return TexturePoint{static_cast<int>(std::int64_t(x - image_.x) * width_ / image_.w),
                        static_cast<int>(std::int64_t(y - image_.y) * height_ / image_.h)};
}

StatusLine GameView::status() const {
    auto s = Buffer::status();
    s.fields = {std::to_string(width_) + "x" + std::to_string(height_)};
    return s;
}

} // namespace kr::ui
