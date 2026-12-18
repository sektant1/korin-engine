// The global vim mode (CLAUDE.md: one global state machine).
#pragma once

namespace kr::ui {

enum class Mode : unsigned char { normal, insert, visual, visual_line, command };

} // namespace kr::ui
