#pragma once

#include "korin/ui/imgui/inspector.h"
#include "korin/ui/theme.h"

#include <imgui.h>

#include <span>

namespace kr::ui::imgui {
// The components of a Vec2/3/4 value; empty for anything else.
std::span<float> vector_components(FieldValue&);
bool valid_field(const Field&, const FieldValue&);
bool step_field(const Field&, FieldValue&, std::size_t&, char32_t);
bool draw_field(const Field&, FieldValue&, std::size_t&, bool focus);
bool input_string(const char*, std::string&);
// A palette token as the last apply_theme() set it, for colors ImGui has no slot for
// (`desk`, `code_str`). The default theme in sRGB before the first apply_theme().
ImVec4 theme_color(Token);
} // namespace kr::ui::imgui
