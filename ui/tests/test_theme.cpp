#include <doctest/doctest.h>

#include "vimkorin/theme.hpp"

#include <array>
#include <cmath>

using vimkorin::Token;

namespace {

struct LinearRow { Token t; float r, g, b; };

// Guide 2.1 / 2.2, "Linear 0-1" column (rounded to 4 decimals in the guide).
constexpr std::array<LinearRow, 12> kLinearTable{{
    {Token::desk,      0.0060f, 0.0056f, 0.0052f},
    {Token::code_bg,   0.0070f, 0.0065f, 0.0056f},
    {Token::editor,    0.0110f, 0.0103f, 0.0091f},
    {Token::chrome,    0.0194f, 0.0176f, 0.0152f},
    {Token::raised,    0.0273f, 0.0242f, 0.0203f},
    {Token::bar,       0.0331f, 0.0296f, 0.0242f},
    {Token::line,      0.0595f, 0.0529f, 0.0423f},
    {Token::text,      0.7913f, 0.7529f, 0.6724f},
    {Token::muted,     0.3968f, 0.3613f, 0.2961f},
    {Token::accent,    1.0000f, 0.1441f, 0.1195f},
    {Token::link,      0.9047f, 0.3095f, 0.2542f},
    {Token::code_text, 0.7231f, 0.6867f, 0.6105f},
}};

}  // namespace

TEST_CASE("palette hex values match the guide") {
    const vimkorin::Theme th;
    CHECK(th[Token::editor] == vimkorin::Rgb8{0x1B, 0x1A, 0x18});
    CHECK(th[Token::text]   == vimkorin::Rgb8{0xE6, 0xE1, 0xD6});
    CHECK(th[Token::accent] == vimkorin::Rgb8{0xFF, 0x6A, 0x61});
    CHECK(th[Token::code_cm] == vimkorin::Rgb8{0x96, 0x8F, 0x83});
    for (int i = 0; i < vimkorin::kTokenCount; ++i)
        CHECK(vimkorin::token_name(static_cast<Token>(i)) != "?");
}

TEST_CASE("sRGB to linear matches the guide's linear column") {
    const vimkorin::Theme th;
    for (const auto& row : kLinearTable) {
        CAPTURE(vimkorin::token_name(row.t));
        const auto l = vimkorin::to_linear(th[row.t]);
        CHECK(std::abs(l.r - row.r) < 0.00006f);
        CHECK(std::abs(l.g - row.g) < 0.00006f);
        CHECK(std::abs(l.b - row.b) < 0.00006f);
    }
    CHECK(vimkorin::srgb_to_linear(0) == 0.0f);
    CHECK(vimkorin::srgb_to_linear(255) == doctest::Approx(1.0f));
}

TEST_CASE("linear round trip is exact for every token (sRGB render target check)") {
    // With an *_SRGB swapchain the shader writes linear values and the hardware encodes
    // them. Every token must come back as its exact hex, e.g. text -> #E6E1D6.
    const vimkorin::Theme th;
    for (int i = 0; i < vimkorin::kTokenCount; ++i) {
        const auto t = static_cast<Token>(i);
        CAPTURE(vimkorin::token_name(t));
        CHECK(vimkorin::to_srgb8(vimkorin::to_linear(th[t])) == th[t]);
    }
    for (int v = 0; v < 256; ++v)
        CHECK(vimkorin::linear_to_srgb8(vimkorin::srgb_to_linear(static_cast<std::uint8_t>(v))) == v);
}

namespace {
constexpr std::array<Token, 7> kSurfaces{Token::desk, Token::code_bg, Token::editor,
                                         Token::chrome, Token::raised, Token::bar,
                                         Token::line};
struct ContrastRow { Token fg; std::array<double, 7> ratios; };
// Guide 2.5, one row per foreground, columns in kSurfaces order.
constexpr std::array<ContrastRow, 11> kContrastTable{{
    {Token::text,      {14.5, 14.2, 13.3, 11.9, 10.8, 10.1, 7.8}},
    {Token::code_text, {13.3, 13.1, 12.2, 10.9, 9.9, 9.2, 7.1}},
    {Token::link,      {8.7, 8.5, 8.0, 7.1, 6.5, 6.0, 4.7}},
    {Token::muted,     {7.4, 7.3, 6.9, 6.1, 5.6, 5.2, 4.0}},
    {Token::accent,    {6.7, 6.6, 6.2, 5.5, 5.0, 4.7, 3.6}},
    {Token::code_kw,   {7.5, 7.4, 6.9, 6.1, 5.6, 5.2, 4.0}},
    {Token::code_ty,   {9.7, 9.5, 8.9, 7.9, 7.2, 6.7, 5.2}},
    // The guide shares one row for code_ty / code_fn / code_num; that row matches
    // code_ty. code_fn and code_num differ by up to 0.06, so they get exact values.
    {Token::code_fn,   {9.69, 9.54, 8.93, 7.95, 7.23, 6.75, 5.21}},
    {Token::code_num,  {9.70, 9.55, 8.94, 7.96, 7.24, 6.75, 5.22}},
    {Token::code_str,  {12.3, 12.1, 11.3, 10.1, 9.2, 8.5, 6.6}},
    {Token::code_cm,   {5.9, 5.8, 5.4, 4.8, 4.4, 4.1, 3.2}},
}};
}  // namespace

TEST_CASE("contrast ratios match the guide's table") {
    const vimkorin::Theme th;
    for (const auto& row : kContrastTable) {
        for (std::size_t j = 0; j < kSurfaces.size(); ++j) {
            CAPTURE(vimkorin::token_name(row.fg));
            CAPTURE(vimkorin::token_name(kSurfaces[j]));
            const double got = vimkorin::contrast_ratio(th[row.fg], th[kSurfaces[j]]);
            // The guide rounds to one decimal; three syntax colors share one row there.
            CHECK(std::abs(got - row.ratios[j]) <= 0.051);
        }
    }
}

TEST_CASE("every allowed text/background pair passes WCAG AA 4.5:1") {
    const vimkorin::Theme th;
    for (const auto& row : kContrastTable) {
        for (Token bg : kSurfaces) {
            if (vimkorin::is_forbidden_pair(row.fg, bg)) continue;
            CAPTURE(vimkorin::token_name(row.fg));
            CAPTURE(vimkorin::token_name(bg));
            CHECK(vimkorin::contrast_ratio(th[row.fg], th[bg]) >= 4.5);
        }
    }
    // Reverse video (block cursor): desk on accent, 6.7:1.
    CHECK(vimkorin::contrast_ratio(th[Token::desk], th[Token::accent]) >= 6.6);
}

TEST_CASE("theme scalar tokens match the guide") {
    const vimkorin::Theme th;
    CHECK(th.fonts.grid == 16);
    CHECK(th.fonts.small == 14);
    CHECK(th.fonts.min_readable == 14);
    CHECK(th.line_heights.grid == doctest::Approx(1.2f));
    // Type styles of the frame_time UI design system (tokens.json, text-*).
    CHECK(th.fonts.h1 == 27);
    CHECK(th.fonts.h2 == 22);
    CHECK(th.fonts.h3 == 19);
    CHECK(th.fonts.body == 17);
    CHECK(th.fonts.label == 16);
    CHECK(th.fonts.code == 16);
    CHECK(th.line_heights.h1 == doctest::Approx(1.25f));
    CHECK(th.line_heights.h2 == doctest::Approx(1.3f));
    CHECK(th.line_heights.h3 == doctest::Approx(1.3f));
    CHECK(th.line_heights.body == doctest::Approx(1.65f));
    CHECK(th.line_heights.label == doctest::Approx(1.5f));
    CHECK(th.line_heights.code == doctest::Approx(1.5f));
    CHECK(th.line_heights.small == doctest::Approx(1.5f));
    for (int px : {th.fonts.h1, th.fonts.h2, th.fonts.h3, th.fonts.body, th.fonts.label,
                   th.fonts.code, th.fonts.grid, th.fonts.small})
        CHECK(px >= th.fonts.min_readable);
    CHECK(th.lines.border == 1);
    CHECK(th.lines.dash_on == 3);
    CHECK(th.lines.dash_off == 3);
    CHECK(th.lines.accent_edge == 2);
    CHECK(th.lines.callout == 3);
    CHECK(th.spacing.s5 == 14);
    CHECK(th.spacing.s8 == 40);
    CHECK(th.cursor.blink_cycle_ms == 1060);
}
