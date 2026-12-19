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

// Panels drawn by the Workspace since the last submitPanels(), in draw order.
std::vector<Panel*>& drawn() {
    static std::vector<Panel*> panels;
    return panels;
}

std::vector<Panel*>& alive() {
    static std::vector<Panel*> panels;
    return panels;
}

bool g_anyFocusedLast = false;

ImVec4 col(const Theme& theme, Token t, bool linear, float alpha = 1.0f) {
    const Rgb8 c = theme[t];
    if (linear) {
        const LinearRgb l = toLinear(c);
        return {l.r, l.g, l.b, alpha};
    }
    return {c.r / 255.0f, c.g / 255.0f, c.b / 255.0f, alpha};
}

ImGuiKey imguiKey(char32_t k) {
    switch (k) {
    case key::kEscape:
        return ImGuiKey_Escape;
    case key::kEnter:
        return ImGuiKey_Enter;
    case key::kTab:
        return ImGuiKey_Tab;
    case key::kBackspace:
        return ImGuiKey_Backspace;
    case key::kLeft:
        return ImGuiKey_LeftArrow;
    case key::kRight:
        return ImGuiKey_RightArrow;
    case key::kUp:
        return ImGuiKey_UpArrow;
    case key::kDown:
        return ImGuiKey_DownArrow;
    case U' ':
        return ImGuiKey_Space;
    default:
        break;
    }
    if (k >= key::kF1 && k <= key::kF12) {
        return static_cast<ImGuiKey>(ImGuiKey_F1 + static_cast<int>(k - key::kF1));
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
float emToImguiSize() {
    static const float factor = [] {
        const auto f = embeddedFontTtf(false);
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

bool isWindowKey(const KeyEvent& key) {
    if (key.mods != ModCtrl) {
        return false;
    }
    return key.key == U'h' || key.key == U'j' || key.key == U'k' || key.key == U'l' || key.key == U'w';
}

std::array<ImVec4, kTokenCount>& tokenColors();

} // namespace

void applyTheme(const Theme& theme, const CellMetrics& m, bool linear, float pxPerUnit) {
    const float u = std::max(pxPerUnit, 0.01f);
    const float cw = static_cast<float>(m.cellW()) / u, ch = static_cast<float>(m.cellH()) / u;
    const float line = static_cast<float>(m.px(theme.lines.border)) / u;
    ImGuiStyle& s = ImGui::GetStyle();
    s = ImGuiStyle();
    // Flat and square (guide: no rounding, shadows or transparency).
    s.WindowRounding = s.ChildRounding = s.FrameRounding = s.PopupRounding = 0.0f;
    s.ScrollbarRounding = s.GrabRounding = s.TabRounding = 0.0f;
    s.WindowBorderSize = 0.0f; // the window is Korin UI's: it draws the border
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
    s.FontSizeBase = static_cast<float>(m.grid.pxSize) / u * emToImguiSize(); // the grid's em

    auto* c = s.Colors;
    const auto none = ImVec4(0, 0, 0, 0);
    c[ImGuiCol_Text] = col(theme, Token::Text, linear);
    c[ImGuiCol_TextDisabled] = col(theme, Token::Muted, linear);
    c[ImGuiCol_WindowBg] = col(theme, Token::Editor, linear);
    c[ImGuiCol_ChildBg] = col(theme, Token::Editor, linear);
    c[ImGuiCol_PopupBg] = col(theme, Token::Chrome, linear);
    c[ImGuiCol_Border] = col(theme, Token::Line, linear);
    c[ImGuiCol_BorderShadow] = none;
    c[ImGuiCol_FrameBg] = col(theme, Token::Raised, linear);
    c[ImGuiCol_FrameBgHovered] = col(theme, Token::Line, linear);
    c[ImGuiCol_FrameBgActive] = col(theme, Token::Line, linear);
    c[ImGuiCol_TitleBg] = c[ImGuiCol_TitleBgActive] = c[ImGuiCol_TitleBgCollapsed] =
        col(theme, Token::Chrome, linear);
    c[ImGuiCol_MenuBarBg] = col(theme, Token::Bar, linear);
    c[ImGuiCol_ScrollbarBg] = col(theme, Token::Editor, linear);
    c[ImGuiCol_ScrollbarGrab] = col(theme, Token::Line, linear);
    c[ImGuiCol_ScrollbarGrabHovered] = c[ImGuiCol_ScrollbarGrabActive] = col(theme, Token::Muted, linear);
    c[ImGuiCol_CheckMark] = col(theme, Token::Text, linear);
    c[ImGuiCol_CheckboxSelectedBg] = col(theme, Token::Raised, linear);
    c[ImGuiCol_SliderGrab] = col(theme, Token::Muted, linear);
    c[ImGuiCol_SliderGrabActive] = col(theme, Token::Text, linear);
    c[ImGuiCol_Button] = col(theme, Token::Raised, linear);
    c[ImGuiCol_ButtonHovered] = c[ImGuiCol_ButtonActive] = col(theme, Token::Line, linear);
    c[ImGuiCol_Header] = col(theme, Token::Raised, linear);
    c[ImGuiCol_HeaderHovered] = c[ImGuiCol_HeaderActive] = col(theme, Token::Line, linear);
    c[ImGuiCol_Separator] = c[ImGuiCol_SeparatorHovered] = c[ImGuiCol_SeparatorActive] =
        col(theme, Token::Line, linear);
    c[ImGuiCol_ResizeGrip] = c[ImGuiCol_ResizeGripHovered] = c[ImGuiCol_ResizeGripActive] = none;
    c[ImGuiCol_InputTextCursor] = col(theme, Token::Accent, linear);
    c[ImGuiCol_Tab] = c[ImGuiCol_TabDimmed] = col(theme, Token::Chrome, linear);
    c[ImGuiCol_TabHovered] = c[ImGuiCol_TabSelected] = c[ImGuiCol_TabDimmedSelected] =
        col(theme, Token::Line, linear);
    c[ImGuiCol_TabSelectedOverline] = c[ImGuiCol_TabDimmedSelectedOverline] =
        col(theme, Token::Accent, linear);
    c[ImGuiCol_PlotLines] = c[ImGuiCol_PlotHistogram] = col(theme, Token::Link, linear);
    c[ImGuiCol_PlotLinesHovered] = c[ImGuiCol_PlotHistogramHovered] = col(theme, Token::Text, linear);
    c[ImGuiCol_TableHeaderBg] = col(theme, Token::Chrome, linear);
    c[ImGuiCol_TableBorderStrong] = c[ImGuiCol_TableBorderLight] = col(theme, Token::Line, linear);
    c[ImGuiCol_TableRowBg] = none;
    c[ImGuiCol_TableRowBgAlt] = col(theme, Token::Raised, linear);
    c[ImGuiCol_TextLink] = col(theme, Token::Link, linear);
    c[ImGuiCol_TextSelectedBg] = col(theme, Token::Line, linear);
    c[ImGuiCol_TreeLines] = col(theme, Token::Line, linear);
    c[ImGuiCol_DragDropTarget] = col(theme, Token::Accent, linear);
    c[ImGuiCol_DragDropTargetBg] = none;
    c[ImGuiCol_UnsavedMarker] = col(theme, Token::Accent, linear);
    c[ImGuiCol_NavCursor] = col(theme, Token::Accent, linear); // visible keyboard focus
    c[ImGuiCol_NavWindowingHighlight] = col(theme, Token::Accent, linear);
    c[ImGuiCol_NavWindowingDimBg] = c[ImGuiCol_ModalWindowDimBg] = none; // no dimming
    for (int t = 0; t < kTokenCount; ++t) {
        tokenColors()[static_cast<std::size_t>(t)] = col(theme, static_cast<Token>(t), linear);
    }
}

namespace {
std::array<ImVec4, kTokenCount>& tokenColors() {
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

ImVec4 themeColor(Token t) {
    return tokenColors()[static_cast<std::size_t>(t)];
}

void addFont() {
    const auto ttf = embeddedFontTtf(false);
    ImFontConfig cfg;
    cfg.FontDataOwnedByAtlas = false; // the bytes are the library's, for the whole run
    // ImGui only reads it; the API is not const.
    ImGui::GetIO().Fonts->AddFontFromMemoryTTF(
        const_cast<unsigned char*>(ttf.data()), static_cast<int>(ttf.size()), 0.0f, &cfg);
}

bool sendKey(const KeyEvent& key) {
    ImGuiIO& io = ImGui::GetIO();
    const ImGuiKey k = imguiKey(key.key);
    const bool printable = key.key >= 0x20 && key.key < key::kNamed && key.key != 0x7F;
    const bool chord = (key.mods & (ModCtrl | ModAlt | ModSuper)) != 0;
    if (k == ImGuiKey_None && !(printable && !chord)) {
        return false;
    }
    const auto mods = [&](bool down) {
        if (key.mods & ModCtrl) {
            io.AddKeyEvent(ImGuiMod_Ctrl, down);
        }
        if (key.mods & ModShift) {
            io.AddKeyEvent(ImGuiMod_Shift, down);
        }
        if (key.mods & ModAlt) {
            io.AddKeyEvent(ImGuiMod_Alt, down);
        }
        if (key.mods & ModSuper) {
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
    : m_title(std::move(title)), m_type(std::move(type)), m_ui(std::move(ui)) {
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
    m_rect = px;
    m_focused = focused;
    if (std::find(drawn().begin(), drawn().end(), this) == drawn().end()) {
        drawn().push_back(this);
    }
}

bool Panel::key(const KeyEvent& key) {
    if (isWindowKey(key)) {
        return false;
    }
    const bool typing = ImGui::GetCurrentContext() && ImGui::GetIO().WantTextInput;
    if (!typing && key.mods == ModNone && (key.key == U':' || key.key == U'`' || key.key == U'~')) {
        return false;
    }
    if (!ImGui::GetCurrentContext()) {
        return false;
    }
    sendKey(key);
    return true;
}

void submitPanels(float pxPerUnit) {
    const float u = std::max(pxPerUnit, 0.01f);
    bool anyFocused = false;
    for (Panel* p : drawn()) {
        const Rect r = p->m_rect;
        if (r.empty()) {
            continue;
        }
        ImGui::SetNextWindowPos({static_cast<float>(r.x) / u, static_cast<float>(r.y) / u});
        ImGui::SetNextWindowSize({static_cast<float>(r.w) / u, static_cast<float>(r.h) / u});
        if (p->m_focused && !p->m_wasFocused) {
            ImGui::SetNextWindowFocus();
        }
        constexpr ImGuiWindowFlags kFlags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                                            ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoSavedSettings |
                                            ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoCollapse;
        const std::string name =
            p->m_title + "##korin_ui" + std::to_string(reinterpret_cast<std::uintptr_t>(p));
        if (ImGui::Begin(name.c_str(), nullptr, kFlags) && p->m_ui) {
            p->m_ui();
        }
        ImGui::End();
        p->m_wasFocused = p->m_focused;
        anyFocused = anyFocused || p->m_focused;
    }
    for (Panel* p : alive()) {
        if (std::find(drawn().begin(), drawn().end(), p) == drawn().end()) {
            p->m_wasFocused = false;
        }
    }
    if (!anyFocused && g_anyFocusedLast) {
        ImGui::SetWindowFocus(nullptr);
    }
    g_anyFocusedLast = anyFocused;
    drawn().clear();
}

} // namespace kr::ui::imgui
