#include "korin/ui/theme.h"

#include <algorithm>
#include <cmath>

namespace kr::ui {

Rgb8 color(const Palette& p, Token t) {
    switch (t) {
    case Token::desk:
        return p.desk;
    case Token::code_bg:
        return p.code_bg;
    case Token::editor:
        return p.editor;
    case Token::chrome:
        return p.chrome;
    case Token::raised:
        return p.raised;
    case Token::bar:
        return p.bar;
    case Token::line:
        return p.line;
    case Token::text:
        return p.text;
    case Token::muted:
        return p.muted;
    case Token::accent:
        return p.accent;
    case Token::link:
        return p.link;
    case Token::code_text:
        return p.code_text;
    case Token::code_kw:
        return p.code_kw;
    case Token::code_ty:
        return p.code_ty;
    case Token::code_fn:
        return p.code_fn;
    case Token::code_str:
        return p.code_str;
    case Token::code_num:
        return p.code_num;
    case Token::code_cm:
        return p.code_cm;
    case Token::count_:
        break;
    }
    return p.text;
}

std::string_view token_name(Token t) {
    static constexpr std::array<std::string_view, kTokenCount> names{"desk",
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
    return i < names.size() ? names[i] : "?";
}

float srgb_to_linear(std::uint8_t c) {
    const float x = static_cast<float>(c) / 255.0f;
    return x <= 0.04045f ? x / 12.92f : std::pow((x + 0.055f) / 1.055f, 2.4f);
}

std::uint8_t linear_to_srgb8(float l) {
    l = std::clamp(l, 0.0f, 1.0f);
    const float s = l <= 0.0031308f ? l * 12.92f : 1.055f * std::pow(l, 1.0f / 2.4f) - 0.055f;
    return static_cast<std::uint8_t>(std::lround(s * 255.0f));
}

LinearRgb to_linear(Rgb8 c) {
    return {srgb_to_linear(c.r), srgb_to_linear(c.g), srgb_to_linear(c.b)};
}

Rgb8 to_srgb8(LinearRgb c) {
    return {linear_to_srgb8(c.r), linear_to_srgb8(c.g), linear_to_srgb8(c.b)};
}

namespace {
double relative_luminance(Rgb8 c) {
    const LinearRgb l = to_linear(c);
    return 0.2126 * l.r + 0.7152 * l.g + 0.0722 * l.b;
}
} // namespace

double contrast_ratio(Rgb8 a, Rgb8 b) {
    double la = relative_luminance(a), lb = relative_luminance(b);
    if (la < lb) {
        std::swap(la, lb);
    }
    return (la + 0.05) / (lb + 0.05);
}

bool is_forbidden_pair(Token fg, Token bg) {
    if (bg == Token::line) {
        return fg == Token::muted || fg == Token::accent || fg == Token::code_kw || fg == Token::code_cm;
    }
    if (fg == Token::code_cm) {
        return bg == Token::raised || bg == Token::bar;
    }
    return false;
}

} // namespace kr::ui
