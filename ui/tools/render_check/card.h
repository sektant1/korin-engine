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

inline int g_failures = 0;

inline void report(bool ok, const std::string& what) {
    std::printf("%s %s\n", ok ? "ok:   " : "error:", what.c_str());
    if (!ok) {
        ++g_failures;
    }
}

inline std::string hex(kr::ui::Rgb8 c) {
    char b[8];
    std::snprintf(b, sizeof b, "#%02X%02X%02X", c.r, c.g, c.b);
    return b;
}

// The 2x2 host image: accent, text / muted, line. RGBA8, top row first.
inline std::array<kr::ui::Rgb8, 4> imageTexels(const kr::ui::Theme& theme) {
    using kr::ui::Token;
    return {theme[Token::Accent], theme[Token::Text], theme[Token::Muted], theme[Token::Line]};
}

inline std::array<std::uint8_t, 16> imageRgba(const kr::ui::Theme& theme) {
    std::array<std::uint8_t, 16> rgba{};
    const auto t = imageTexels(theme);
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
    int lineY = 0, dashY = 0, edgeY = 0, lineLen = 0;
};

// The warm-up list: a few glyphs drawn a frame before the card, so the card's other
// glyphs arrive through an incremental atlas upload.
inline kr::ui::DrawList warmUp(const kr::ui::Theme& theme, const kr::ui::CellMetrics& m) {
    kr::ui::DrawList warm;
    kr::ui::Canvas c(theme, m, warm);
    c.text(m.cellW(), m.cellH(), m.cellH(), kr::ui::FontRole::Grid, kr::ui::Token::Text, "tex");
    return warm;
}

inline Card
build(const kr::ui::Theme& theme, const kr::ui::CellMetrics& m, int winW, kr::ui::TextureId image) {
    using kr::ui::Token;
    Card k;
    kr::ui::Canvas c(theme, m, k.windows);
    const int cw = m.cellW(), ch = m.cellH();
    // The card is measured in cells and must fit the window at any scale.
    const int cols = std::min(60, winW / cw - 2);
    k.editor = {cw, ch, cols * cw, 8 * ch};
    c.fill(k.editor, Token::Editor);
    k.sample = std::string("text on editor: Mmmm ||| ### != -> == 0123").substr(0, std::size_t(cols - 2));
    c.text(k.editor.x + cw, k.editor.y + ch, ch, kr::ui::FontRole::Grid, Token::Text, k.sample);
    c.text(
        k.editor.x + cw, k.editor.y + 2 * ch, ch, kr::ui::FontRole::Grid, Token::Text, "# bold title", true);
    c.text(k.editor.x + cw,
           k.editor.y + 3 * ch,
           ch,
           kr::ui::FontRole::Small,
           Token::Muted,
           "muted 14px status text");
    k.lineY = k.editor.y + 5 * ch;
    k.dashY = k.editor.y + 6 * ch;
    k.edgeY = k.editor.y + 7 * ch;
    k.lineLen = (cols - 2) * cw;
    c.hline(k.editor.x + cw, k.lineY, k.lineLen, theme.lines.border, Token::Line);
    c.hline(
        k.editor.x + cw, k.dashY, k.lineLen, theme.lines.separator, Token::Line, kr::ui::LineStyle::Dashed);
    c.hline(k.editor.x + cw, k.edgeY, 10 * cw, theme.lines.accentEdge, Token::Accent);
    c.vline(k.editor.x + 12 * cw, k.edgeY - ch / 2, ch / 2, theme.lines.callout, Token::Muted);

    kr::ui::Canvas c2(theme, m, k.images);
    // the host image right of the text, drawn upside down (v flipped)
    k.img = {k.editor.right() - 9 * cw, k.editor.y + 2 * ch, 8 * cw, 2 * ch};
    c2.image(k.img, image, {0.0f, 1.0f, 1.0f, 0.0f});
    int sx = cw;
    for (int t = 0; t < kr::ui::kTokenCount && sx + 3 * cw < winW; ++t) {
        c2.fill({sx, k.editor.bottom() + ch, 3 * cw, 2 * ch}, static_cast<Token>(t));
        sx += 3 * cw + m.px(theme.spacing.s2);
    }
    return k;
}

// Checks the read-back card (design guide 11.2, 11.5). Failures go through report().
inline void
check(const Card& k, const Probe& p, const kr::ui::Theme& theme, const kr::ui::CellMetrics& m, int winW) {
    using kr::ui::Token;
    const int cw = m.cellW(), ch = m.cellH();
    const kr::ui::Rgb8 bg = p.at(k.editor.right() - 2, k.editor.y + 2);
    report(bg == theme[Token::Editor], "editor background " + hex(bg) + " (want #1B1A18)");

    int exact = 0, otherOpaque = 0;
    const kr::ui::Rgb8 want = theme[Token::Text];
    const int tx0 = k.editor.x + cw, tx1 = tx0 + int(k.sample.size()) * cw;
    for (int y = k.editor.y + ch; y < k.editor.y + 2 * ch; ++y) {
        for (int x = tx0; x < tx1; ++x) {
            const kr::ui::Rgb8 px = p.at(x, y);
            if (px == want) {
                ++exact;
            } else if (px.r > want.r || px.g > want.g || px.b > want.b) {
                ++otherOpaque;
            }
        }
    }
    report(exact > 0 && otherOpaque == 0,
           "text on editor: " + std::to_string(exact) + " px exactly #E6E1D6, " +
               std::to_string(otherOpaque) + " px brighter than text");

    auto checkBand = [&](const char* name, int y0, int thick, int x0, int len, Token t, bool dashed) {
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
                } else if (!inside && px != theme[Token::Editor]) {
                    ++bad;
                } else if (inside && px != theme[Token::Editor] && px != col) {
                    ++bad;
                }
            }
        }
        report(bad == 0 && on > 0,
               std::string(name) + ": " + std::to_string(thick) + " px thick, " + std::to_string(bad) +
                   " stray px");
    };
    checkBand("1px border", k.lineY, m.px(1), k.editor.x + cw, k.lineLen, Token::Line, false);
    checkBand("1px dashed", k.dashY, m.px(1), k.editor.x + cw, k.lineLen, Token::Line, true);
    checkBand("2px accent edge", k.edgeY, m.px(2), k.editor.x + cw, 10 * cw, Token::Accent, false);
    // dash period: first dash must be exactly dash_on * scale wide
    int run = 0;
    for (int x = k.editor.x + cw; p.at(x, k.dashY) == theme[Token::Line]; ++x) {
        ++run;
    }
    report(run == m.px(theme.lines.dashOn),
           "dash length " + std::to_string(run) + " px (want " + std::to_string(m.px(theme.lines.dashOn)) +
               ")");

    // Flipped: the bottom texels are on top.
    const auto texels = imageTexels(theme);
    const int qx[2] = {k.img.x + k.img.w / 4, k.img.x + 3 * k.img.w / 4};
    const int qy[2] = {k.img.y + k.img.h / 4, k.img.y + 3 * k.img.h / 4};
    const kr::ui::Rgb8 wantImg[4] = {texels[2], texels[3], texels[0], texels[1]};
    int imgBad = 0;
    for (int i = 0; i < 4; ++i) {
        const kr::ui::Rgb8 got = p.at(qx[i % 2], qy[i / 2]);
        if (got != wantImg[i]) {
            ++imgBad;
            std::printf(
                "       image quadrant %d: %s (want %s)\n", i, hex(got).c_str(), hex(wantImg[i]).c_str());
        }
    }
    report(imgBad == 0, "host image: 4 quadrants texel-exact, v flipped");
    // The swatches come from the second list: each reads its token exactly. Swatches
    // below the window at large scales are not probed.
    int swatchBad = 0, swatches = 0;
    const int swatchY = k.editor.bottom() + 2 * ch;
    int sx = cw;
    for (int t = 0; t < kr::ui::kTokenCount && sx + 3 * cw < winW; ++t) {
        if (swatchY < p.height && sx + cw < p.width) {
            ++swatches;
            if (p.at(sx + cw, swatchY) != theme[static_cast<Token>(t)]) {
                ++swatchBad;
            }
        }
        sx += 3 * cw + m.px(theme.spacing.s2);
    }
    report(swatchBad == 0,
           "second draw list: " + std::to_string(swatches) + " swatches probed, " +
               std::to_string(swatchBad) + " off");
}

} // namespace card
