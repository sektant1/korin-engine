// SettingsBuffer: the settings panel (:Settings). One row per setting, grouped under its
// section; j/k move, h/l step a number or a choice and toggle a check box, Enter toggles
// or edits a value in place (Enter keeps it, Esc drops it), r goes back to the default
// and :w saves the settings file. Changes apply at once; `*` marks a setting that
// differs from its default and the status line shows [+] until it is saved.
#pragma once

#include "korin/ui/buffer.h"
#include "korin/ui/line_editor.h"
#include "korin/ui/settings.h"

#include <optional>

namespace kr::ui {

class SettingsBuffer final : public Buffer {
  public:
    explicit SettingsBuffer(Settings& settings) : m_settings(settings) {}

    std::string title() const override { return "settings"; }

    std::string type() const override { return "settings"; }

    void draw(Canvas&, Rect px, bool focused) override;
    bool key(const KeyEvent&) override;
    void mouse(const MouseEvent&) override;
    bool paste(std::string_view utf8) override;

    CommandResult write() override { return m_settings.save(); }

    StatusLine status() const override;
    std::vector<HelpKey> help() const override;

    std::size_t cursor() const { return m_cursor; } // index into Settings::entries()

    bool editing() const { return m_editor.has_value(); }

    const std::string& feedback() const { return m_feedback; }

  private:
    Settings& m_settings;
    std::size_t m_cursor = 0;
    int m_first = 0; // first visible line
    std::optional<LineEditor> m_editor;
    std::string m_feedback;
    std::vector<std::pair<Rect, std::size_t>> m_rows; // from the last draw

    void move(int delta);
    void step(int delta);
    void activate();
    void commit();
    void report(const CommandResult&);
};

} // namespace kr::ui
