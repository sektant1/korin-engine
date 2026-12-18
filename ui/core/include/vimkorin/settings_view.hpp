// SettingsBuffer: the settings panel (:Settings). One row per setting, grouped under its
// section; j/k move, h/l step a number or a choice and toggle a check box, Enter toggles
// or edits a value in place (Enter keeps it, Esc drops it), r goes back to the default
// and :w saves the settings file. Changes apply at once; `*` marks a setting that
// differs from its default and the status line shows [+] until it is saved.
#pragma once

#include "vimkorin/buffer.hpp"
#include "vimkorin/line_editor.hpp"
#include "vimkorin/settings.hpp"

#include <optional>

namespace vimkorin {

class SettingsBuffer final : public Buffer {
public:
    explicit SettingsBuffer(Settings& settings) : settings_(settings) {}

    std::string title() const override { return "settings"; }
    std::string type() const override { return "settings"; }
    void draw(Canvas&, Rect px, bool focused) override;
    bool key(const KeyEvent&) override;
    void mouse(const MouseEvent&) override;
    bool paste(std::string_view utf8) override;
    CommandResult write() override { return settings_.save(); }
    StatusLine status() const override;
    std::vector<HelpKey> help() const override;

    std::size_t cursor() const { return cursor_; }  // index into Settings::entries()
    bool editing() const { return editor_.has_value(); }
    const std::string& feedback() const { return feedback_; }

private:
    Settings& settings_;
    std::size_t cursor_ = 0;
    int first_ = 0;  // first visible line
    std::optional<LineEditor> editor_;
    std::string feedback_;
    std::vector<std::pair<Rect, std::size_t>> rows_;  // from the last draw

    void move(int delta);
    void step(int delta);
    void activate();
    void commit();
    void report(const CommandResult&);
};

}  // namespace vimkorin
