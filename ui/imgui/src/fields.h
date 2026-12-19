#pragma once

#include "korin/ui/imgui/inspector.h"
#include "korin/ui/theme.h"

#include <imgui.h>

#include <span>

namespace kr::ui::imgui {
// The components of a Vec2/3/4 value; empty for anything else.
std::span<float> vectorComponents(FieldValue&);
bool validField(const Field&, const FieldValue&);
bool stepField(const Field&, FieldValue&, std::size_t&, char32_t);
bool drawField(const Field&, FieldValue&, std::size_t&, bool focus);
bool inputString(const char*, std::string&);
// A palette token as the last applyTheme() set it, for colors ImGui has no slot for
// (`desk`, `code_str`). The default theme in sRGB before the first applyTheme().
ImVec4 themeColor(Token);
} // namespace kr::ui::imgui
