#include "korin/ui/theme.h"

#include <array>
#include <cmath>
#include <doctest/doctest.h>

using kr::ui::Token;

namespace {

struct LinearRow {
    Token t;
    float r, g, b;
};

// Guide 2.1 / 2.2, "Linear 0-1" column (rounded to 4 decimals in the guide).
constexpr std::array<LinearRow, 12> kLinearTable{{
    {Token::Desk, 0.0060f, 0.0056f, 0.0052f},
    {Token::CodeBg, 0.0070f, 0.0065f, 0.0056f},
    {Token::Editor, 0.0110f, 0.0103f, 0.0091f},
    {Token::Chrome, 0.0194f, 0.0176f, 0.0152f},
    {Token::Raised, 0.0273f, 0.0242f, 0.0203f},
    {Token::Bar, 0.0331f, 0.0296f, 0.0242f},
    {Token::Line, 0.0595f, 0.0529f, 0.0423f},
    {Token::Text, 0.7913f, 0.7529f, 0.6724f},
    {Token::Muted, 0.3968f, 0.3613f, 0.2961f},
    {Token::Accent, 1.0000f, 0.1441f, 0.1195f},
    {Token::Link, 0.9047f, 0.3095f, 0.2542f},
    {Token::CodeText, 0.7231f, 0.6867f, 0.6105f},
}};

} // namespace

TEST_CASE("palette hex values match the guide") {
    const kr::ui::Theme th;
    CHECK(th[Token::Editor] == kr::ui::Rgb8{0x1B, 0x1A, 0x18});
    CHECK(th[Token::Text] == kr::ui::Rgb8{0xE6, 0xE1, 0xD6});
    CHECK(th[Token::Accent] == kr::ui::Rgb8{0xFF, 0x6A, 0x61});
    CHECK(th[Token::CodeCm] == kr::ui::Rgb8{0x96, 0x8F, 0x83});
    for (int i = 0; i < kr::ui::kTokenCount; ++i) {
        CHECK(kr::ui::tokenName(static_cast<Token>(i)) != "?");
    }
}

TEST_CASE("sRGB to linear matches the guide's linear column") {
    const kr::ui::Theme th;
    for (const auto& row : kLinearTable) {
        CAPTURE(kr::ui::tokenName(row.t));
        const auto l = kr::ui::toLinear(th[row.t]);
        CHECK(std::abs(l.r - row.r) < 0.00006f);
        CHECK(std::abs(l.g - row.g) < 0.00006f);
        CHECK(std::abs(l.b - row.b) < 0.00006f);
    }
    CHECK(kr::ui::srgbToLinear(0) == 0.0f);
    CHECK(kr::ui::srgbToLinear(255) == doctest::Approx(1.0f));
}

TEST_CASE("linear round trip is exact for every token (sRGB render target check)") {
    // With an *_SRGB swapchain the shader writes linear values and the hardware encodes
    // them. Every token must come back as its exact hex, e.g. text -> #E6E1D6.
    const kr::ui::Theme th;
    for (int i = 0; i < kr::ui::kTokenCount; ++i) {
        const auto t = static_cast<Token>(i);
        CAPTURE(kr::ui::tokenName(t));
        CHECK(kr::ui::toSrgb8(kr::ui::toLinear(th[t])) == th[t]);
    }
    for (int v = 0; v < 256; ++v) {
        CHECK(kr::ui::linearToSrgb8(kr::ui::srgbToLinear(static_cast<std::uint8_t>(v))) == v);
    }
}

namespace {
constexpr std::array<Token, 7> kSurfaces{
    Token::Desk, Token::CodeBg, Token::Editor, Token::Chrome, Token::Raised, Token::Bar, Token::Line};

struct ContrastRow {
    Token fg;
    std::array<double, 7> ratios;
};

// Guide 2.5, one row per foreground, columns in kSurfaces order.
constexpr std::array<ContrastRow, 11> kContrastTable{{
    {Token::Text, {14.5, 14.2, 13.3, 11.9, 10.8, 10.1, 7.8}},
    {Token::CodeText, {13.3, 13.1, 12.2, 10.9, 9.9, 9.2, 7.1}},
    {Token::Link, {8.7, 8.5, 8.0, 7.1, 6.5, 6.0, 4.7}},
    {Token::Muted, {7.4, 7.3, 6.9, 6.1, 5.6, 5.2, 4.0}},
    {Token::Accent, {6.7, 6.6, 6.2, 5.5, 5.0, 4.7, 3.6}},
    {Token::CodeKw, {7.5, 7.4, 6.9, 6.1, 5.6, 5.2, 4.0}},
    {Token::CodeTy, {9.7, 9.5, 8.9, 7.9, 7.2, 6.7, 5.2}},
    // The guide shares one row for code_ty / code_fn / code_num; that row matches
    // code_ty. code_fn and code_num differ by up to 0.06, so they get exact values.
    {Token::CodeFn, {9.69, 9.54, 8.93, 7.95, 7.23, 6.75, 5.21}},
    {Token::CodeNum, {9.70, 9.55, 8.94, 7.96, 7.24, 6.75, 5.22}},
    {Token::CodeStr, {12.3, 12.1, 11.3, 10.1, 9.2, 8.5, 6.6}},
    {Token::CodeCm, {5.9, 5.8, 5.4, 4.8, 4.4, 4.1, 3.2}},
}};
} // namespace

TEST_CASE("contrast ratios match the guide's table") {
    const kr::ui::Theme th;
    for (const auto& row : kContrastTable) {
        for (std::size_t j = 0; j < kSurfaces.size(); ++j) {
            CAPTURE(kr::ui::tokenName(row.fg));
            CAPTURE(kr::ui::tokenName(kSurfaces[j]));
            const double got = kr::ui::contrastRatio(th[row.fg], th[kSurfaces[j]]);
            // The guide rounds to one decimal; three syntax colors share one row there.
            CHECK(std::abs(got - row.ratios[j]) <= 0.051);
        }
    }
}

TEST_CASE("every allowed text/background pair passes WCAG AA 4.5:1") {
    const kr::ui::Theme th;
    for (const auto& row : kContrastTable) {
        for (Token bg : kSurfaces) {
            if (kr::ui::isForbiddenPair(row.fg, bg)) {
                continue;
            }
            CAPTURE(kr::ui::tokenName(row.fg));
            CAPTURE(kr::ui::tokenName(bg));
            CHECK(kr::ui::contrastRatio(th[row.fg], th[bg]) >= 4.5);
        }
    }
    // Reverse video (block cursor): desk on accent, 6.7:1.
    CHECK(kr::ui::contrastRatio(th[Token::Desk], th[Token::Accent]) >= 6.6);
}

TEST_CASE("theme scalar tokens match the guide") {
    const kr::ui::Theme th;
    CHECK(th.fonts.grid == 16);
    CHECK(th.fonts.small == 14);
    CHECK(th.fonts.minReadable == 14);
    CHECK(th.lineHeights.grid == doctest::Approx(1.2f));
    // Type styles of the frame_time UI design system (tokens.json, text-*).
    CHECK(th.fonts.h1 == 27);
    CHECK(th.fonts.h2 == 22);
    CHECK(th.fonts.h3 == 19);
    CHECK(th.fonts.body == 17);
    CHECK(th.fonts.label == 16);
    CHECK(th.fonts.code == 16);
    CHECK(th.lineHeights.h1 == doctest::Approx(1.25f));
    CHECK(th.lineHeights.h2 == doctest::Approx(1.3f));
    CHECK(th.lineHeights.h3 == doctest::Approx(1.3f));
    CHECK(th.lineHeights.body == doctest::Approx(1.65f));
    CHECK(th.lineHeights.label == doctest::Approx(1.5f));
    CHECK(th.lineHeights.code == doctest::Approx(1.5f));
    CHECK(th.lineHeights.small == doctest::Approx(1.5f));
    for (int px : {th.fonts.h1,
                   th.fonts.h2,
                   th.fonts.h3,
                   th.fonts.body,
                   th.fonts.label,
                   th.fonts.code,
                   th.fonts.grid,
                   th.fonts.small}) {
        CHECK(px >= th.fonts.minReadable);
    }
    CHECK(th.lines.border == 1);
    CHECK(th.lines.dashOn == 3);
    CHECK(th.lines.dashOff == 3);
    CHECK(th.lines.accentEdge == 2);
    CHECK(th.lines.callout == 3);
    CHECK(th.spacing.s5 == 14);
    CHECK(th.spacing.s8 == 40);
    CHECK(th.cursor.blinkCycleMs == 1060);
}
