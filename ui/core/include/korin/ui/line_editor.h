// A single line of text being typed, with a cursor and history. Shared by the `:`
// command line and the console prompt.
#pragma once

#include "korin/ui/input.h"

#include <string>
#include <string_view>
#include <vector>

namespace kr::ui {

class LineEditor {
  public:
    // Printable keys insert; <BS>, <Left>, <Right>, <Up>, <Down> edit and walk the
    // history. Returns false for keys it does not use (<CR>, <Esc>, chords).
    bool handle(const KeyEvent& ev);

    std::string text() const; // UTF-8

    int cursor() const { return m_cursor; } // in code points, 0..size

    bool empty() const { return m_text.empty(); }

    void set(std::string_view utf8);    // replaces the text, cursor at the end
    void insert(std::string_view utf8); // at the cursor, which moves past it (a paste)
    void clear();
    // Ends the line: adds it to the history (unless empty or equal to the newest
    // entry), clears the text and resets the history walk.
    void commit();

  private:
    void load(const std::u32string& s);

    std::u32string m_text;
    int m_cursor = 0;
    std::vector<std::u32string> m_history;
    std::size_t m_walk = 0; // == history_.size() when not walking
    std::u32string m_draft; // the line typed before walking
};

} // namespace kr::ui
