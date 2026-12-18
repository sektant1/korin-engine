// The render_check test card and its pixel checks, shared by every renderer backend's
// check tool (render_check for Vulkan, gl_check for OpenGL): the same card must read
// back the same way on each.
#pragma once

#include "korin/ui/canvas.h"
#include "korin/ui/cell_metrics.h"
#include "korin/ui/draw_list.h"
#include "korin/ui/theme.h"

#include <algorithm>
#include <array>
#include <cstdio>
#include <string>
#include <vector>

namespace card {

struct Probe {
    const std::vector<std::uint8_t>& rgba; // top row first
    int width = 0, height = 0;

    kr::ui::Rgb8 at(int x, int y) const {
        const auto* p = &rgba[(std::size_t(y) * std::size_t(width) + std::size_t(x)) * 4];
        return {p[0], p[1], p[2]};
    }
};

inline int failures = 0;

inline void report(bool ok, const std::string& what) {
    std::printf("%s %s\n", ok ? "ok:   " : "error:", what.c_str());
    if (!ok) {
        ++failures;
    }
}

inline std::string hex(kr::ui::Rgb8 c) {
    char b[8];
    std::snprintf(b, sizeof b, "#%02X%02X%02X", c.r, c.g, c.b);
    return b;
}

// The 2x2 host image: accent, text / muted, line. RGBA8, top row first.
inline std::array<kr::ui::Rgb8, 4> image_texels(const kr::ui::Theme& theme) {
    using kr::ui::Token;
    return {theme[Token::accent], theme[Token::text], theme[Token::muted], theme[Token::line]};
}

inline std::array<std::uint8_t, 16> image_rgba(const kr::ui::Theme& theme) {
    std::array<std::uint8_t, 16> rgba{};
    const auto t = image_texels(theme);
    for (std::size_t i = 0; i < 4; ++i) {
        rgba[i * 4 + 0] = t[i].r;
        rgba[i * 4 + 1] = t[i].g;
        rgba[i * 4 + 2] = t[i].b;
        rgba[i * 4 + 3] = 255;
    }
    return rgba;
}

struct Card {
    kr::ui::DrawList windows; // the editor rect, text and lines
    kr::ui::DrawList images;  // drawn on top: the host image and the swatches
    kr::ui::Rect editor, img;
    std::string sample;
    int line_y = 0, dash_y = 0, edge_y = 0, line_len = 0;
};

// The warm-up list: a few glyphs drawn a frame before the card, so the card's other
// glyphs arrive through an incremental atlas upload.
inline kr::ui::DrawList warm_up(const kr::ui::Theme& theme, const kr::ui::CellMetrics& m) {
    kr::ui::DrawList warm;
    kr::ui::Canvas c(theme, m, warm);
    c.text(m.cell_w(), m.cell_h(), m.cell_h(), kr::ui::FontRole::grid, kr::ui::Token::text, "tex");
    return warm;
}

inline Card
build(const kr::ui::Theme& theme, const kr::ui::CellMetrics& m, int win_w, kr::ui::TextureId image) {
    using kr::ui::Token;
    Card k;
    kr::ui::Canvas c(theme, m, k.windows);
    const int cw = m.cell_w(), ch = m.cell_h();
    // The card is measured in cells and must fit the window at any scale.
    const int cols = std::min(60, win_w / cw - 2);
    k.editor = {cw, ch, cols * cw, 8 * ch};
    c.fill(k.editor, Token::editor);
    k.sample = std::string("text on editor: Mmmm ||| ### != -> == 0123").substr(0, std::size_t(cols - 2));
    c.text(k.editor.x + cw, k.editor.y + ch, ch, kr::ui::FontRole::grid, Token::text, k.sample);
    c.text(
        k.editor.x + cw, k.editor.y + 2 * ch, ch, kr::ui::FontRole::grid, Token::text, "# bold title", true);
    c.text(k.editor.x + cw,
           k.editor.y + 3 * ch,
           ch,
           kr::ui::FontRole::small,
           Token::muted,
           "muted 14px status text");
    k.line_y = k.editor.y + 5 * ch;
    k.dash_y = k.editor.y + 6 * ch;
    k.edge_y = k.editor.y + 7 * ch;
    k.line_len = (cols - 2) * cw;
    c.hline(k.editor.x + cw, k.line_y, k.line_len, theme.lines.border, Token::line);
    c.hline(
        k.editor.x + cw, k.dash_y, k.line_len, theme.lines.separator, Token::line, kr::ui::LineStyle::dashed);
    c.hline(k.editor.x + cw, k.edge_y, 10 * cw, theme.lines.accent_edge, Token::accent);
    c.vline(k.editor.x + 12 * cw, k.edge_y - ch / 2, ch / 2, theme.lines.callout, Token::muted);

    kr::ui::Canvas c2(theme, m, k.images);
    // the host image right of the text, drawn upside down (v flipped)
    k.img = {k.editor.right() - 9 * cw, k.editor.y + 2 * ch, 8 * cw, 2 * ch};
    c2.image(k.img, image, {0.0f, 1.0f, 1.0f, 0.0f});
    int sx = cw;
    for (int t = 0; t < kr::ui::kTokenCount && sx + 3 * cw < win_w; ++t) {
        c2.fill({sx, k.editor.bottom() + ch, 3 * cw, 2 * ch}, static_cast<Token>(t));
        sx += 3 * cw + m.px(theme.spacing.s2);
    }
    return k;
}

// Checks the read-back card (design guide 11.2, 11.5). Failures go through report().
inline void
check(const Card& k, const Probe& p, const kr::ui::Theme& theme, const kr::ui::CellMetrics& m, int win_w) {
    using kr::ui::Token;
    const int cw = m.cell_w(), ch = m.cell_h();
    const kr::ui::Rgb8 bg = p.at(k.editor.right() - 2, k.editor.y + 2);
    report(bg == theme[Token::editor], "editor background " + hex(bg) + " (want #1B1A18)");

    int exact = 0, other_opaque = 0;
    const kr::ui::Rgb8 want = theme[Token::text];
    const int tx0 = k.editor.x + cw, tx1 = tx0 + int(k.sample.size()) * cw;
    for (int y = k.editor.y + ch; y < k.editor.y + 2 * ch; ++y) {
        for (int x = tx0; x < tx1; ++x) {
            const kr::ui::Rgb8 px = p.at(x, y);
            if (px == want) {
                ++exact;
            } else if (px.r > want.r || px.g > want.g || px.b > want.b) {
                ++other_opaque;
            }
        }
    }
    report(exact > 0 && other_opaque == 0,
           "text on editor: " + std::to_string(exact) + " px exactly #E6E1D6, " +
               std::to_string(other_opaque) + " px brighter than text");

    auto check_band = [&](const char* name, int y0, int thick, int x0, int len, Token t, bool dashed) {
        const kr::ui::Rgb8 col = theme[t];
        int bad = 0, on = 0;
        for (int y = y0 - 1; y <= y0 + thick; ++y) {
            for (int x = x0; x < x0 + len; ++x) {
                const kr::ui::Rgb8 px = p.at(x, y);
                const bool inside = y >= y0 && y < y0 + thick;
                if (inside && px == col) {
                    ++on;
                } else if (inside && !dashed) {
                    ++bad;
                } else if (!inside && px != theme[Token::editor]) {
                    ++bad;
                } else if (inside && px != theme[Token::editor] && px != col) {
                    ++bad;
                }
            }
        }
        report(bad == 0 && on > 0,
               std::string(name) + ": " + std::to_string(thick) + " px thick, " + std::to_string(bad) +
                   " stray px");
    };
    check_band("1px border", k.line_y, m.px(1), k.editor.x + cw, k.line_len, Token::line, false);
    check_band("1px dashed", k.dash_y, m.px(1), k.editor.x + cw, k.line_len, Token::line, true);
    check_band("2px accent edge", k.edge_y, m.px(2), k.editor.x + cw, 10 * cw, Token::accent, false);
    // dash period: first dash must be exactly dash_on * scale wide
    int run = 0;
    for (int x = k.editor.x + cw; p.at(x, k.dash_y) == theme[Token::line]; ++x) {
        ++run;
    }
    report(run == m.px(theme.lines.dash_on),
           "dash length " + std::to_string(run) + " px (want " + std::to_string(m.px(theme.lines.dash_on)) +
               ")");

    // Flipped: the bottom texels are on top.
    const auto texels = image_texels(theme);
    const int qx[2] = {k.img.x + k.img.w / 4, k.img.x + 3 * k.img.w / 4};
    const int qy[2] = {k.img.y + k.img.h / 4, k.img.y + 3 * k.img.h / 4};
    const kr::ui::Rgb8 want_img[4] = {texels[2], texels[3], texels[0], texels[1]};
    int img_bad = 0;
    for (int i = 0; i < 4; ++i) {
        const kr::ui::Rgb8 got = p.at(qx[i % 2], qy[i / 2]);
        if (got != want_img[i]) {
            ++img_bad;
            std::printf(
                "       image quadrant %d: %s (want %s)\n", i, hex(got).c_str(), hex(want_img[i]).c_str());
        }
    }
    report(img_bad == 0, "host image: 4 quadrants texel-exact, v flipped");
    // The swatches come from the second list: each reads its token exactly. Swatches
    // below the window at large scales are not probed.
    int swatch_bad = 0, swatches = 0;
    const int swatch_y = k.editor.bottom() + 2 * ch;
    int sx = cw;
    for (int t = 0; t < kr::ui::kTokenCount && sx + 3 * cw < win_w; ++t) {
        if (swatch_y < p.height && sx + cw < p.width) {
            ++swatches;
            if (p.at(sx + cw, swatch_y) != theme[static_cast<Token>(t)]) {
                ++swatch_bad;
            }
        }
        sx += 3 * cw + m.px(theme.spacing.s2);
    }
    report(swatch_bad == 0,
           "second draw list: " + std::to_string(swatches) + " swatches probed, " +
               std::to_string(swatch_bad) + " off");
}

} // namespace card
