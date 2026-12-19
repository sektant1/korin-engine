#include "korin/ui/canvas.h"

#include <algorithm>

namespace kr::ui {

void Canvas::fill(Rect r, Token color) {
    if (r.empty()) {
        return;
    }
    m_out.cmds.emplace_back(FillCmd{r, color});
}

void Canvas::image(Rect r, TextureId texture, UvRect uv) {
    if (r.empty() || texture == kNoTexture) {
        return;
    }
    m_out.cmds.emplace_back(ImageCmd{r, texture, uv});
}

void Canvas::line(int x, int y, int length, int widthLogical, Token color, LineStyle style, bool horizontal) {
    const int thick = m__.px(widthLogical);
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
    if (style == LineStyle::Solid) {
        seg(0, length);
        return;
    }
    const int on = m__.px(m_theme.lines.dashOn);
    const int off = m__.px(m_theme.lines.dashOff);
    for (int p = 0; p < length; p += on + off) {
        seg(p, std::min(on, length - p));
    }
}

void Canvas::hline(int x, int y, int length, int widthLogical, Token color, LineStyle style) {
    line(x, y, length, widthLogical, color, style, true);
}

void Canvas::vline(int x, int y, int length, int widthLogical, Token color, LineStyle style) {
    line(x, y, length, widthLogical, color, style, false);
}

void Canvas::outline(Rect r, int widthLogical, Token color) {
    const int t = m__.px(widthLogical);
    hline(r.x, r.y, r.w, widthLogical, color);
    hline(r.x, r.bottom() - t, r.w, widthLogical, color);
    vline(r.x, r.y + t, r.h - 2 * t, widthLogical, color);
    vline(r.right() - t, r.y + t, r.h - 2 * t, widthLogical, color);
}

int Canvas::text(int x, int y, int boxH, FontRole role, Token color, const std::string& utf8, bool bold) {
    const int adv = m__.font(role).advance;
    const int end = x + codepointCount(utf8) * adv;
    if (!utf8.empty()) {
        m_out.cmds.emplace_back(TextCmd{x, y, boxH, role, bold, color, utf8});
    }
    return end;
}

void Canvas::cluster(Rect cell, Token color, const std::string& utf8, bool bold) {
    if (!cell.empty() && !utf8.empty()) {
        m_out.cmds.emplace_back(
            TextCmd{cell.x, cell.y, cell.h, FontRole::Grid, bold, color, utf8, cell, true});
    }
}

void Canvas::gridRun(Rect run, Token color, const std::string& utf8, bool bold) {
    if (!run.empty() && !utf8.empty()) {
        m_out.cmds.emplace_back(TextCmd{run.x, run.y, run.h, FontRole::Grid, bold, color, utf8, run, false});
    }
}

} // namespace kr::ui
