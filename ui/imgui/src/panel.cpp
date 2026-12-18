#include "korin/ui/imgui/panel.h"

#include "korin/ui/font_atlas.h"

#include <imgui.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "fields.h"

namespace kr::ui::imgui {

namespace {

// Panels drawn by the Workspace since the last submit_panels(), in draw order.
std::vector<Panel*>& drawn() {
    static std::vector<Panel*> panels;
    return panels;
}

std::vector<Panel*>& alive() {
    static std::vector<Panel*> panels;
    return panels;
}

bool g_any_focused_last = false;

ImVec4 col(const Theme& theme, Token t, bool linear, float alpha = 1.0f) {
    const Rgb8 c = theme[t];
    if (linear) {
        const LinearRgb l = to_linear(c);
        return {l.r, l.g, l.b, alpha};
    }
    return {c.r / 255.0f, c.g / 255.0f, c.b / 255.0f, alpha};
}

ImGuiKey imgui_key(char32_t k) {
    switch (k) {
    case key::escape:
        return ImGuiKey_Escape;
    case key::enter:
        return ImGuiKey_Enter;
    case key::tab:
        return ImGuiKey_Tab;
    case key::backspace:
        return ImGuiKey_Backspace;
    case key::left:
        return ImGuiKey_LeftArrow;
    case key::right:
        return ImGuiKey_RightArrow;
    case key::up:
        return ImGuiKey_UpArrow;
    case key::down:
        return ImGuiKey_DownArrow;
    case U' ':
        return ImGuiKey_Space;
    default:
        break;
    }
    if (k >= key::f1 && k <= key::f12) {
        return static_cast<ImGuiKey>(ImGuiKey_F1 + static_cast<int>(k - key::f1));
    }
    char32_t lower = k;
    if (lower >= U'A' && lower <= U'Z') {
        lower += U'a' - U'A';
    }
    if (lower >= U'a' && lower <= U'z') {
        return static_cast<ImGuiKey>(ImGuiKey_A + static_cast<int>(lower - U'a'));
    }
    if (k >= U'0' && k <= U'9') {
        return static_cast<ImGuiKey>(ImGuiKey_0 + static_cast<int>(k - U'0'));
    }
    return ImGuiKey_None;
}

// ImGui (stb_truetype) sizes a font by its ascent + descent; the grid sizes it by the
// em (FreeType). This is em-size -> ImGui size for the embedded font, read from its
// `head` (unitsPerEm) and `hhea` (ascender, descender) tables.
float em_to_imgui_size() {
    static const float factor = [] {
        const auto f = embedded_font_ttf(false);
        const auto u16 = [&](std::size_t at) { return static_cast<unsigned>(f[at] << 8 | f[at + 1]); };
        const auto i16 = [&](std::size_t at) { return static_cast<int>(static_cast<std::int16_t>(u16(at))); };
        if (f.size() < 12) {
            return 1.0f;
        }
        const unsigned tables = u16(4);
        unsigned em = 0;
        int ascent = 0, descent = 0;
        for (unsigned i = 0; i < tables && 12 + 16 * (i + 1) <= f.size(); ++i) {
            const std::size_t rec = 12 + 16 * std::size_t(i);
            const std::string tag(reinterpret_cast<const char*>(&f[rec]), 4);
            const std::size_t off = (std::size_t(u16(rec + 8)) << 16) | u16(rec + 10);
            if (tag == "head" && off + 20 <= f.size()) {
                em = u16(off + 18);
            }
            if (tag == "hhea" && off + 8 <= f.size()) {
                ascent = i16(off + 4);
                descent = i16(off + 6);
            }
        }
        return em > 0 && ascent > descent ? static_cast<float>(ascent - descent) / static_cast<float>(em)
                                          : 1.0f;
    }();
    return factor;
}

bool is_window_key(const KeyEvent& key) {
    if (key.mods != mod_ctrl) {
        return false;
    }
    return key.key == U'h' || key.key == U'j' || key.key == U'k' || key.key == U'l' || key.key == U'w';
}

std::array<ImVec4, kTokenCount>& token_colors();

} // namespace

void apply_theme(const Theme& theme, const CellMetrics& m, bool linear, float px_per_unit) {
    const float u = std::max(px_per_unit, 0.01f);
    const float cw = static_cast<float>(m.cell_w()) / u, ch = static_cast<float>(m.cell_h()) / u;
    const float line = static_cast<float>(m.px(theme.lines.border)) / u;
    ImGuiStyle& s = ImGui::GetStyle();
    s = ImGuiStyle();
    // Flat and square (guide: no rounding, shadows or transparency).
    s.WindowRounding = s.ChildRounding = s.FrameRounding = s.PopupRounding = 0.0f;
    s.ScrollbarRounding = s.GrabRounding = s.TabRounding = 0.0f;
    s.WindowBorderSize = 0.0f; // the window is vim-korin's: it draws the border
    s.ChildBorderSize = s.PopupBorderSize = s.FrameBorderSize = s.TabBorderSize = line;
    s.AntiAliasedLines = s.AntiAliasedLinesUseTex = s.AntiAliasedFill = false;
    // Every size derives from the cell.
    s.WindowPadding = {cw, ch * 0.5f};
    s.FramePadding = {cw * 0.5f, static_cast<float>(m.px(theme.spacing.s1)) / u};
    s.ItemSpacing = {cw, static_cast<float>(m.px(theme.spacing.s2)) / u};
    s.ItemInnerSpacing = {cw * 0.5f, static_cast<float>(m.px(theme.spacing.s2)) / u};
    s.IndentSpacing = cw * 2.0f;
    s.ScrollbarSize = cw;
    s.GrabMinSize = cw;
    s.FontSizeBase = static_cast<float>(m.grid.px_size) / u * em_to_imgui_size(); // the grid's em

    auto* c = s.Colors;
    const auto none = ImVec4(0, 0, 0, 0);
    c[ImGuiCol_Text] = col(theme, Token::text, linear);
    c[ImGuiCol_TextDisabled] = col(theme, Token::muted, linear);
    c[ImGuiCol_WindowBg] = col(theme, Token::editor, linear);
    c[ImGuiCol_ChildBg] = col(theme, Token::editor, linear);
    c[ImGuiCol_PopupBg] = col(theme, Token::chrome, linear);
    c[ImGuiCol_Border] = col(theme, Token::line, linear);
    c[ImGuiCol_BorderShadow] = none;
    c[ImGuiCol_FrameBg] = col(theme, Token::raised, linear);
    c[ImGuiCol_FrameBgHovered] = col(theme, Token::line, linear);
    c[ImGuiCol_FrameBgActive] = col(theme, Token::line, linear);
    c[ImGuiCol_TitleBg] = c[ImGuiCol_TitleBgActive] = c[ImGuiCol_TitleBgCollapsed] =
        col(theme, Token::chrome, linear);
    c[ImGuiCol_MenuBarBg] = col(theme, Token::bar, linear);
    c[ImGuiCol_ScrollbarBg] = col(theme, Token::editor, linear);
    c[ImGuiCol_ScrollbarGrab] = col(theme, Token::line, linear);
    c[ImGuiCol_ScrollbarGrabHovered] = c[ImGuiCol_ScrollbarGrabActive] = col(theme, Token::muted, linear);
    c[ImGuiCol_CheckMark] = col(theme, Token::text, linear);
    c[ImGuiCol_CheckboxSelectedBg] = col(theme, Token::raised, linear);
    c[ImGuiCol_SliderGrab] = col(theme, Token::muted, linear);
    c[ImGuiCol_SliderGrabActive] = col(theme, Token::text, linear);
    c[ImGuiCol_Button] = col(theme, Token::raised, linear);
    c[ImGuiCol_ButtonHovered] = c[ImGuiCol_ButtonActive] = col(theme, Token::line, linear);
    c[ImGuiCol_Header] = col(theme, Token::raised, linear);
    c[ImGuiCol_HeaderHovered] = c[ImGuiCol_HeaderActive] = col(theme, Token::line, linear);
    c[ImGuiCol_Separator] = c[ImGuiCol_SeparatorHovered] = c[ImGuiCol_SeparatorActive] =
        col(theme, Token::line, linear);
    c[ImGuiCol_ResizeGrip] = c[ImGuiCol_ResizeGripHovered] = c[ImGuiCol_ResizeGripActive] = none;
    c[ImGuiCol_InputTextCursor] = col(theme, Token::accent, linear);
    c[ImGuiCol_Tab] = c[ImGuiCol_TabDimmed] = col(theme, Token::chrome, linear);
    c[ImGuiCol_TabHovered] = c[ImGuiCol_TabSelected] = c[ImGuiCol_TabDimmedSelected] =
        col(theme, Token::line, linear);
    c[ImGuiCol_TabSelectedOverline] = c[ImGuiCol_TabDimmedSelectedOverline] =
        col(theme, Token::accent, linear);
    c[ImGuiCol_PlotLines] = c[ImGuiCol_PlotHistogram] = col(theme, Token::link, linear);
    c[ImGuiCol_PlotLinesHovered] = c[ImGuiCol_PlotHistogramHovered] = col(theme, Token::text, linear);
    c[ImGuiCol_TableHeaderBg] = col(theme, Token::chrome, linear);
    c[ImGuiCol_TableBorderStrong] = c[ImGuiCol_TableBorderLight] = col(theme, Token::line, linear);
    c[ImGuiCol_TableRowBg] = none;
    c[ImGuiCol_TableRowBgAlt] = col(theme, Token::raised, linear);
    c[ImGuiCol_TextLink] = col(theme, Token::link, linear);
    c[ImGuiCol_TextSelectedBg] = col(theme, Token::line, linear);
    c[ImGuiCol_TreeLines] = col(theme, Token::line, linear);
    c[ImGuiCol_DragDropTarget] = col(theme, Token::accent, linear);
    c[ImGuiCol_DragDropTargetBg] = none;
    c[ImGuiCol_UnsavedMarker] = col(theme, Token::accent, linear);
    c[ImGuiCol_NavCursor] = col(theme, Token::accent, linear); // visible keyboard focus
    c[ImGuiCol_NavWindowingHighlight] = col(theme, Token::accent, linear);
    c[ImGuiCol_NavWindowingDimBg] = c[ImGuiCol_ModalWindowDimBg] = none; // no dimming
    for (int t = 0; t < kTokenCount; ++t) {
        token_colors()[static_cast<std::size_t>(t)] = col(theme, static_cast<Token>(t), linear);
    }
}

namespace {
std::array<ImVec4, kTokenCount>& token_colors() {
    static std::array<ImVec4, kTokenCount> colors = [] {
        std::array<ImVec4, kTokenCount> out{};
        const Theme theme;
        for (int t = 0; t < kTokenCount; ++t) {
            out[static_cast<std::size_t>(t)] = col(theme, static_cast<Token>(t), false);
        }
        return out;
    }();
    return colors;
}
} // namespace

ImVec4 theme_color(Token t) {
    return token_colors()[static_cast<std::size_t>(t)];
}

void add_font() {
    const auto ttf = embedded_font_ttf(false);
    ImFontConfig cfg;
    cfg.FontDataOwnedByAtlas = false; // the bytes are the library's, for the whole run
    // ImGui only reads it; the API is not const.
    ImGui::GetIO().Fonts->AddFontFromMemoryTTF(
        const_cast<unsigned char*>(ttf.data()), static_cast<int>(ttf.size()), 0.0f, &cfg);
}

bool send_key(const KeyEvent& key) {
    ImGuiIO& io = ImGui::GetIO();
    const ImGuiKey k = imgui_key(key.key);
    const bool printable = key.key >= 0x20 && key.key < key::named && key.key != 0x7F;
    const bool chord = (key.mods & (mod_ctrl | mod_alt | mod_super)) != 0;
    if (k == ImGuiKey_None && !(printable && !chord)) {
        return false;
    }
    const auto mods = [&](bool down) {
        if (key.mods & mod_ctrl) {
            io.AddKeyEvent(ImGuiMod_Ctrl, down);
        }
        if (key.mods & mod_shift) {
            io.AddKeyEvent(ImGuiMod_Shift, down);
        }
        if (key.mods & mod_alt) {
            io.AddKeyEvent(ImGuiMod_Alt, down);
        }
        if (key.mods & mod_super) {
            io.AddKeyEvent(ImGuiMod_Super, down);
        }
    };
    mods(true);
    if (k != ImGuiKey_None) {
        io.AddKeyEvent(k, true);
    }
    if (printable && !chord) {
        io.AddInputCharacter(static_cast<unsigned int>(key.key));
    }
    if (k != ImGuiKey_None) {
        io.AddKeyEvent(k, false);
    }
    mods(false);
    return true;
}

Panel::Panel(std::string title, std::function<void()> ui, std::string type)
    : title_(std::move(title)), type_(std::move(type)), ui_(std::move(ui)) {
    alive().push_back(this);
}

Panel::~Panel() {
    std::erase(drawn(), this);
    std::erase(alive(), this);
}

std::vector<HelpKey> Panel::help() const {
    return {{"<Tab> <S-Tab>", "next / previous widget"},
            {"<Space> <CR>", "activate the widget"},
            {"<Esc>", "stop editing a field"}};
}

void Panel::draw(Canvas& canvas, Rect px, bool focused) {
    canvas.fill(px, background());
    rect_ = px;
    focused_ = focused;
    if (std::find(drawn().begin(), drawn().end(), this) == drawn().end()) {
        drawn().push_back(this);
    }
}

bool Panel::key(const KeyEvent& key) {
    if (is_window_key(key)) {
        return false;
    }
    const bool typing = ImGui::GetCurrentContext() && ImGui::GetIO().WantTextInput;
    if (!typing && key.mods == mod_none && (key.key == U':' || key.key == U'`' || key.key == U'~')) {
        return false;
    }
    if (!ImGui::GetCurrentContext()) {
        return false;
    }
    send_key(key);
    return true;
}

void submit_panels(float px_per_unit) {
    const float u = std::max(px_per_unit, 0.01f);
    bool any_focused = false;
    for (Panel* p : drawn()) {
        const Rect r = p->rect_;
        if (r.empty()) {
            continue;
        }
        ImGui::SetNextWindowPos({static_cast<float>(r.x) / u, static_cast<float>(r.y) / u});
        ImGui::SetNextWindowSize({static_cast<float>(r.w) / u, static_cast<float>(r.h) / u});
        if (p->focused_ && !p->was_focused_) {
            ImGui::SetNextWindowFocus();
        }
        constexpr ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                                           ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoSavedSettings |
                                           ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoCollapse;
        const std::string name =
            p->title_ + "##korin_ui" + std::to_string(reinterpret_cast<std::uintptr_t>(p));
        if (ImGui::Begin(name.c_str(), nullptr, flags) && p->ui_) {
            p->ui_();
        }
        ImGui::End();
        p->was_focused_ = p->focused_;
        any_focused = any_focused || p->focused_;
    }
    for (Panel* p : alive()) {
        if (std::find(drawn().begin(), drawn().end(), p) == drawn().end()) {
            p->was_focused_ = false;
        }
    }
    if (!any_focused && g_any_focused_last) {
        ImGui::SetWindowFocus(nullptr);
    }
    g_any_focused_last = any_focused;
    drawn().clear();
}

} // namespace kr::ui::imgui
