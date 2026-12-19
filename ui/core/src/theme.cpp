#include "korin/ui/theme.h"

#include <algorithm>
#include <cmath>

namespace kr::ui {

Rgb8 color(const Palette& p, Token t) {
    switch (t) {
    case Token::Desk:
        return p.desk;
    case Token::CodeBg:
        return p.codeBg;
    case Token::Editor:
        return p.editor;
    case Token::Chrome:
        return p.chrome;
    case Token::Raised:
        return p.raised;
    case Token::Bar:
        return p.bar;
    case Token::Line:
        return p.line;
    case Token::Text:
        return p.text;
    case Token::Muted:
        return p.muted;
    case Token::Accent:
        return p.accent;
    case Token::Link:
        return p.link;
    case Token::CodeText:
        return p.codeText;
    case Token::CodeKw:
        return p.codeKw;
    case Token::CodeTy:
        return p.codeTy;
    case Token::CodeFn:
        return p.codeFn;
    case Token::CodeStr:
        return p.codeStr;
    case Token::CodeNum:
        return p.codeNum;
    case Token::CodeCm:
        return p.codeCm;
    case Token::Count:
        break;
    }
    return p.text;
}

std::string_view tokenName(Token t) {
    static constexpr std::array<std::string_view, kTokenCount> kNames{"desk",
                                                                      "code_bg",
                                                                      "editor",
                                                                      "chrome",
                                                                      "raised",
                                                                      "bar",
                                                                      "line",
                                                                      "text",
                                                                      "muted",
                                                                      "accent",
                                                                      "link",
                                                                      "code_text",
                                                                      "code_kw",
                                                                      "code_ty",
                                                                      "code_fn",
                                                                      "code_str",
                                                                      "code_num",
                                                                      "code_cm"};
    const auto i = static_cast<std::size_t>(t);
    return i < kNames.size() ? kNames[i] : "?";
}

float srgbToLinear(std::uint8_t c) {
    const float x = static_cast<float>(c) / 255.0f;
    return x <= 0.04045f ? x / 12.92f : std::pow((x + 0.055f) / 1.055f, 2.4f);
}

std::uint8_t linearToSrgb8(float l) {
    l = std::clamp(l, 0.0f, 1.0f);
    const float s = l <= 0.0031308f ? l * 12.92f : 1.055f * std::pow(l, 1.0f / 2.4f) - 0.055f;
    return static_cast<std::uint8_t>(std::lround(s * 255.0f));
}

LinearRgb toLinear(Rgb8 c) {
    return {srgbToLinear(c.r), srgbToLinear(c.g), srgbToLinear(c.b)};
}

Rgb8 toSrgb8(LinearRgb c) {
    return {linearToSrgb8(c.r), linearToSrgb8(c.g), linearToSrgb8(c.b)};
}

namespace {
double relativeLuminance(Rgb8 c) {
    const LinearRgb l = toLinear(c);
    return 0.2126 * l.r + 0.7152 * l.g + 0.0722 * l.b;
}
} // namespace

double contrastRatio(Rgb8 a, Rgb8 b) {
    double la = relativeLuminance(a), lb = relativeLuminance(b);
    if (la < lb) {
        std::swap(la, lb);
    }
    return (la + 0.05) / (lb + 0.05);
}

bool isForbiddenPair(Token fg, Token bg) {
    if (bg == Token::Line) {
        return fg == Token::Muted || fg == Token::Accent || fg == Token::CodeKw || fg == Token::CodeCm;
    }
    if (fg == Token::CodeCm) {
        return bg == Token::Raised || bg == Token::Bar;
    }
    return false;
}

} // namespace kr::ui
