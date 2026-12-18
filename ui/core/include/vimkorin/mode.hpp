// The global vim mode (CLAUDE.md: one global state machine).
#pragma once

namespace vimkorin {

enum class Mode : unsigned char { normal, insert, visual, visual_line, command };

}  // namespace vimkorin
