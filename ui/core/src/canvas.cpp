#include "korin/ui/canvas.h"

#include <algorithm>

namespace kr::ui {

void Canvas::fill(Rect r, Token color) {
    if (r.empty()) {
        return;
    }
    out_.cmds.emplace_back(FillCmd{r, color});
}

void Canvas::image(Rect r, TextureId texture, UvRect uv) {
    if (r.empty() || texture == kNoTexture) {
        return;
    }
    out_.cmds.emplace_back(ImageCmd{r, texture, uv});
}

void Canvas::line(
    int x, int y, int length, int width_logical, Token color, LineStyle style, bool horizontal) {
    const int thick = m_.px(width_logical);
    if (length <= 0 || thick <= 0) {
        return;
    }
    auto seg = [&](int start, int len) {
        if (horizontal) {
            fill({x + start, y, len, thick}, color);
        } else {
            fill({x, y + start, thick, len}, color);
        }
    };
    if (style == LineStyle::solid) {
        seg(0, length);
        return;
    }
    const int on = m_.px(theme_.lines.dash_on);
    const int off = m_.px(theme_.lines.dash_off);
    for (int p = 0; p < length; p += on + off) {
        seg(p, std::min(on, length - p));
    }
}

void Canvas::hline(int x, int y, int length, int width_logical, Token color, LineStyle style) {
    line(x, y, length, width_logical, color, style, true);
}

void Canvas::vline(int x, int y, int length, int width_logical, Token color, LineStyle style) {
    line(x, y, length, width_logical, color, style, false);
}

void Canvas::outline(Rect r, int width_logical, Token color) {
    const int t = m_.px(width_logical);
    hline(r.x, r.y, r.w, width_logical, color);
    hline(r.x, r.bottom() - t, r.w, width_logical, color);
    vline(r.x, r.y + t, r.h - 2 * t, width_logical, color);
    vline(r.right() - t, r.y + t, r.h - 2 * t, width_logical, color);
}

int Canvas::text(int x, int y, int box_h, FontRole role, Token color, const std::string& utf8, bool bold) {
    const int adv = m_.font(role).advance;
    const int end = x + codepoint_count(utf8) * adv;
    if (!utf8.empty()) {
        out_.cmds.emplace_back(TextCmd{x, y, box_h, role, bold, color, utf8});
    }
    return end;
}

void Canvas::cluster(Rect cell, Token color, const std::string& utf8, bool bold) {
    if (!cell.empty() && !utf8.empty()) {
        out_.cmds.emplace_back(
            TextCmd{cell.x, cell.y, cell.h, FontRole::grid, bold, color, utf8, cell, true});
    }
}

void Canvas::grid_run(Rect run, Token color, const std::string& utf8, bool bold) {
    if (!run.empty() && !utf8.empty()) {
        out_.cmds.emplace_back(TextCmd{run.x, run.y, run.h, FontRole::grid, bold, color, utf8, run, false});
    }
}

} // namespace kr::ui
