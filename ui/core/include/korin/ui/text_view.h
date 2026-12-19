#pragma once

#include "korin/ui/canvas.h"
#include "korin/ui/text_buffer.h"

namespace kr::ui {

class CursorBlink {
  public:
    void reset(std::int64_t nowMs) { m_start = nowMs; }

    bool visible(const Theme&, Mode, bool focused, std::int64_t nowMs) const;
    std::int64_t nextDeadline(const Theme&, Mode, bool focused, std::int64_t nowMs) const;

  private:
    std::int64_t m_start = 0;
};

void drawTextView(Canvas&, const TextState&, Rect, bool focused, bool cursorVisible);

} // namespace kr::ui
