#pragma once

#include "korin/ui/canvas.h"
#include "korin/ui/text_buffer.h"

namespace kr::ui {

class CursorBlink {
  public:
    void reset(std::int64_t now_ms) { start_ = now_ms; }

    bool visible(const Theme&, Mode, bool focused, std::int64_t now_ms) const;
    std::int64_t next_deadline(const Theme&, Mode, bool focused, std::int64_t now_ms) const;

  private:
    std::int64_t start_ = 0;
};

void draw_text_view(Canvas&, const TextState&, Rect, bool focused, bool cursor_visible);

} // namespace kr::ui
