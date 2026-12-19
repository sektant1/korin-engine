// The global vim mode (CLAUDE.md: one global state machine).
#pragma once

namespace kr::ui {

enum class Mode : unsigned char { Normal, Insert, Visual, VisualLine, Command };

} // namespace kr::ui
