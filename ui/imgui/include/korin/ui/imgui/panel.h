// kr::ui::imgui: Dear ImGui confined to a Korin UI window (CLAUDE.md: the inspector
// is Dear ImGui, confined to the rect it is given; ImGui never owns layout).
//
// A Panel is a Buffer whose content is ImGui widgets. The Workspace places it like any
// window; each frame the host submits one borderless ImGui window per panel drawn,
// exactly over that window's rect, and renders ImGui between the Workspace's two layers:
//
//   ImGui::CreateContext();  kr::ui::imgui::addFont();
//   kr::ui::imgui::applyTheme(theme, metrics, /*linear=*/srgb_target, fb_scale);
//   ws.open(std::make_shared<kr::ui::imgui::Panel>("inspector", [&] { draw_inspector(); }));
//
//   // per frame
//   ws.frame(windows_canvas, overlays_canvas, w, h);   // Panel::draw records the rects
//   ImGui_ImplVulkan_NewFrame(); ImGui_ImplSDL3_NewFrame(); ImGui::NewFrame();
//   kr::ui::imgui::submitPanels(fb_scale);
//   ImGui::Render();
//   // in the pass: renderer.draw(target 0); ImGui_ImplVulkan_RenderDrawData; renderer.draw(target 1)
//
// Input: while a panel has focus, Panel::key sends keys to ImGui (keyboard navigation is
// on: Tab, arrows, Space/Enter). Window keys stay Korin UI's: <C-h/j/k/l>, <C-w>…, and,
// when no text field is being edited, `:` and the console keys. The mouse over the
// focused panel is the host's (Workspace::mouse returns false): pass it to ImGui.
#pragma once

#include "korin/ui/buffer.h"
#include "korin/ui/cell_metrics.h"
#include "korin/ui/theme.h"

#include <functional>
#include <string>

namespace kr::ui::imgui {

// ImGui's style from the theme: palette colors (converted to linear for an *_SRGB
// target), square corners, 1 px frame borders, padding and spacing from the cell, the
// grid font size, no anti-aliased lines and no dimmed backgrounds. `pxPerUnit` is
// physical pixels per ImGui unit (io.DisplayFramebufferScale.x). Call between frames.
void applyTheme(const Theme& theme, const CellMetrics& metrics, bool linear, float pxPerUnit = 1.0f);

// The embedded JetBrains Mono NL as ImGui's default font (the one font, guide 3.1).
// Call once after ImGui::CreateContext(), before the first frame.
void addFont();

// Sends a key to ImGui as a press and a release (with Ctrl/Shift/Alt/Super held), and
// a printable key also as a character. False for keys ImGui has no name for.
bool sendKey(const KeyEvent& key);

class Panel : public Buffer {
  public:
    // `ui` adds the panel's widgets, inside its ImGui window, each frame it is shown.
    // `type` (optional) makes the panel part of saved layouts.
    Panel(std::string title, std::function<void()> ui, std::string type = {});
    ~Panel() override;
    Panel(const Panel&) = delete;
    Panel& operator=(const Panel&) = delete;

    std::string title() const override { return m_title; }

    std::string type() const override { return m_type; }

    std::vector<HelpKey> help() const override;
    void draw(Canvas& canvas, Rect px, bool focused) override;
    bool key(const KeyEvent& key) override;

    bool passthrough() const override { return true; } // the mouse inside goes to ImGui

    InputTarget inputTarget() const override { return InputTarget::Panel; }

    Rect rect() const { return m_rect; }

    bool focused() const { return m_focused; }

  protected:
    virtual Token background() const { return Token::Editor; }

  private:
    friend void submitPanels(float);
    std::string m_title, m_type;
    std::function<void()> m_ui;
    Rect m_rect;
    bool m_focused = false, m_wasFocused = false;
};

// Between ImGui::NewFrame() and ImGui::Render(): an ImGui window for every Panel drawn
// since the last call, over its rect. Takes ImGui's keyboard focus away when no panel
// has focus, so ImGui never acts on keys meant for the editor.
void submitPanels(float pxPerUnit = 1.0f);

} // namespace kr::ui::imgui
