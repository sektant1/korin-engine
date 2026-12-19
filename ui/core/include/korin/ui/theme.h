// Theme tokens of the frame_time design guide (docs/design-guide.md, section 11).
// Everything a widget may draw with -- colors, spacing, font sizes, line widths,
// cursor timing -- lives here. Values are logical pixels at 1x scale.
#pragma once

#include <array>
#include <cstdint>
#include <string_view>

namespace kr::ui {

struct Rgb8 {
    std::uint8_t r, g, b;
    friend constexpr bool operator==(Rgb8, Rgb8) = default;
};

struct LinearRgb {
    float r, g, b;
};

// The frame_time palette. Hex values are sRGB (guide 2.1 - 2.3).
struct Palette {
    // surfaces, darkest to lightest
    Rgb8 desk{0x12, 0x11, 0x10};
    Rgb8 codeBg{0x14, 0x13, 0x11};
    Rgb8 editor{0x1B, 0x1A, 0x18};
    Rgb8 chrome{0x26, 0x24, 0x21};
    Rgb8 raised{0x2E, 0x2B, 0x27};
    Rgb8 bar{0x33, 0x30, 0x2B};
    Rgb8 line{0x45, 0x41, 0x3A};
    // foregrounds
    Rgb8 text{0xE6, 0xE1, 0xD6};
    Rgb8 muted{0xA9, 0xA2, 0x94};
    Rgb8 accent{0xFF, 0x6A, 0x61};
    Rgb8 link{0xF4, 0x97, 0x8A};
    Rgb8 codeText{0xDD, 0xD8, 0xCD};
    // syntax
    Rgb8 codeKw{0xFF, 0x7B, 0x72};
    Rgb8 codeTy{0xE8, 0xB0, 0x4F};
    Rgb8 codeFn{0xD2, 0xA8, 0xFF};
    Rgb8 codeStr{0xA5, 0xD6, 0xFF};
    Rgb8 codeNum{0x79, 0xC0, 0xFF};
    Rgb8 codeCm{0x96, 0x8F, 0x83};
};

// Names a palette slot, so draw commands and tests can refer to tokens as data.
enum class Token : std::uint8_t {
    Desk,
    CodeBg,
    Editor,
    Chrome,
    Raised,
    Bar,
    Line,
    Text,
    Muted,
    Accent,
    Link,
    CodeText,
    CodeKw,
    CodeTy,
    CodeFn,
    CodeStr,
    CodeNum,
    CodeCm,
    Count
};
inline constexpr int kTokenCount = static_cast<int>(Token::Count);

Rgb8 color(const Palette& p, Token t);
std::string_view tokenName(Token t);

// Spacing scale (guide 4.2), logical px.
struct Spacing {
    int s1 = 2, s2 = 4, s3 = 6, s4 = 8, s5 = 14, s6 = 16, s7 = 24, s8 = 40;
};

// Font sizes (guide 3.2; design system text-* styles), logical px.
// Headings are bold; everything else is regular.
struct FontSizes {
    int h1 = 27;    // window and page titles (1.6 x body)
    int h2 = 22;    // section headings (1.3 x body)
    int h3 = 19;    // subsections (1.1 x body)
    int body = 17;  // long reading
    int label = 16; // menus, panels, inputs (design system: `ui`)
    int code = 16;  // code inside prose (0.95 x body)
    int small = 14; // status bar, panel titles, tags
    int grid = 16;  // editor / console / grid cells
    int minReadable = 14;
};

// Line heights as ratios of the font size (guide 3.2). The grid ratio defines the cell.
struct LineHeights {
    float h1 = 1.25f;
    float h2 = 1.3f;
    float h3 = 1.3f;
    float body = 1.65f;
    float label = 1.5f;
    float code = 1.5f;
    float small = 1.5f;
    float grid = 1.2f;
};

// Line widths (guide 4.3), logical px.
struct LineWidths {
    int border = 1;    // solid, `line`
    int separator = 1; // dashed, `line`
    int dashOn = 3;
    int dashOff = 3;
    int accentEdge = 2; // state edges (the menu bar and tabs no longer use one)
    int callout = 3;    // callout left edge
};

// Cursor timing (guide 6.1). The only motion in the UI.
struct CursorTiming {
    int blinkCycleMs = 1060; // on half, off half, hard step
    int firstBlinkMs = 500;
};

// Quake console overlay (guide 8): opens over the top of the screen, no animation.
struct ConsoleStyle {
    float heightRatio = 0.4f; // of the window height, snapped down to whole rows
    int minRows = 3;          // log rows + the prompt row, at least
};

// Tree view (design system TreeView), in grid cells.
struct TreeStyle {
    int markerCells = 2; // marker column: `▾` `▸` `>` or blank
    int indentCells = 2; // per nesting level; the guide line sits in its first cell
};

struct Theme {
    Palette palette;
    Spacing spacing;
    FontSizes fonts;
    LineHeights lineHeights;
    LineWidths lines;
    CursorTiming cursor;
    ConsoleStyle console;
    TreeStyle tree;
    int scrolloff = 4;         // rows kept between the cursor and a scrolling edge
    bool reduceMotion = false; // turns the blink off (guide 9)

    Rgb8 operator[](Token t) const { return color(palette, t); }
};

// sRGB <-> linear, per channel (IEC 61966-2-1).
float srgbToLinear(std::uint8_t c);
std::uint8_t linearToSrgb8(float linear);
LinearRgb toLinear(Rgb8 c);
Rgb8 toSrgb8(LinearRgb c);

// WCAG 2.x contrast ratio between two sRGB colors (1..21).
double contrastRatio(Rgb8 a, Rgb8 b);

// Guide 2.5: combinations that are explicitly forbidden even if a ratio looks fine.
bool isForbiddenPair(Token fg, Token bg);

} // namespace kr::ui
