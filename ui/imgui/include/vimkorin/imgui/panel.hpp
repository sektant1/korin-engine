// vimkorin::imgui: Dear ImGui confined to a vim-korin window (CLAUDE.md: the inspector
// is Dear ImGui, confined to the rect it is given; ImGui never owns layout).
//
// A Panel is a Buffer whose content is ImGui widgets. The Workspace places it like any
// window; each frame the host submits one borderless ImGui window per panel drawn,
// exactly over that window's rect, and renders ImGui between the Workspace's two layers:
//
//   ImGui::CreateContext();  vimkorin::imgui::add_font();
//   vimkorin::imgui::apply_theme(theme, metrics, /*linear=*/srgb_target, fb_scale);
//   ws.open(std::make_shared<vimkorin::imgui::Panel>("inspector", [&] { draw_inspector(); }));
//
//   // per frame
//   ws.frame(windows_canvas, overlays_canvas, w, h);   // Panel::draw records the rects
//   ImGui_ImplVulkan_NewFrame(); ImGui_ImplSDL3_NewFrame(); ImGui::NewFrame();
//   vimkorin::imgui::submit_panels(fb_scale);
//   ImGui::Render();
//   // in the pass: renderer.draw(target 0); ImGui_ImplVulkan_RenderDrawData; renderer.draw(target 1)
//
// Input: while a panel has focus, Panel::key sends keys to ImGui (keyboard navigation is
// on: Tab, arrows, Space/Enter). Window keys stay vim-korin's: <C-h/j/k/l>, <C-w>…, and,
// when no text field is being edited, `:` and the console keys. The mouse over the
// focused panel is the host's (Workspace::mouse returns false): pass it to ImGui.
#pragma once

#include "vimkorin/buffer.hpp"
#include "vimkorin/cell_metrics.hpp"
#include "vimkorin/theme.hpp"

#include <functional>
#include <string>

namespace vimkorin::imgui {

// ImGui's style from the theme: palette colors (converted to linear for an *_SRGB
// target), square corners, 1 px frame borders, padding and spacing from the cell, the
// grid font size, no anti-aliased lines and no dimmed backgrounds. `px_per_unit` is
// physical pixels per ImGui unit (io.DisplayFramebufferScale.x). Call between frames.
void apply_theme(const Theme& theme, const CellMetrics& metrics, bool linear,
                 float px_per_unit = 1.0f);

// The embedded JetBrains Mono NL as ImGui's default font (the one font, guide 3.1).
// Call once after ImGui::CreateContext(), before the first frame.
void add_font();

// Sends a key to ImGui as a press and a release (with Ctrl/Shift/Alt/Super held), and
// a printable key also as a character. False for keys ImGui has no name for.
bool send_key(const KeyEvent& key);

class Panel : public Buffer {
public:
    // `ui` adds the panel's widgets, inside its ImGui window, each frame it is shown.
    // `type` (optional) makes the panel part of saved layouts.
    Panel(std::string title, std::function<void()> ui, std::string type = {});
    ~Panel() override;
    Panel(const Panel&) = delete;
    Panel& operator=(const Panel&) = delete;

    std::string title() const override { return title_; }
    std::string type() const override { return type_; }
    std::vector<HelpKey> help() const override;
    void draw(Canvas& canvas, Rect px, bool focused) override;
    bool key(const KeyEvent& key) override;
    bool passthrough() const override { return true; }  // the mouse inside goes to ImGui
    InputTarget input_target() const override { return InputTarget::panel; }

    Rect rect() const { return rect_; }
    bool focused() const { return focused_; }

protected:
    virtual Token background() const { return Token::editor; }

private:
    friend void submit_panels(float);
    std::string title_, type_;
    std::function<void()> ui_;
    Rect rect_;
    bool focused_ = false, was_focused_ = false;
};

// Between ImGui::NewFrame() and ImGui::Render(): an ImGui window for every Panel drawn
// since the last call, over its rect. Takes ImGui's keyboard focus away when no panel
// has focus, so ImGui never acts on keys meant for the editor.
void submit_panels(float px_per_unit = 1.0f);

}  // namespace vimkorin::imgui
