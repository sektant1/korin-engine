#pragma once

#include "korin/ui/imgui/panel.h"

#include <array>
#include <deque>
#include <map>
#include <memory>
#include <optional>
#include <variant>

namespace kr::ui {
class Editor;
}

namespace kr::ui::imgui {

using Vec2 = std::array<float, 2>;
using Vec3 = std::array<float, 3>;
using Vec4 = std::array<float, 4>;
using Scalar = std::variant<int, float, bool, std::string>;
using ScalarList = std::vector<Scalar>;
using FieldValue = std::variant<std::string, float, bool, int, Vec2, Vec3, Vec4, std::uint64_t, ScalarList>;
using Changes = std::map<std::string, FieldValue>;
enum class FieldKind { automatic, color, quaternion, enumeration, asset, entity };

struct Range {
    double min, max;
};

struct Choice {
    std::uint64_t id;
    std::string label;
};

struct Field {
    std::string group, name;
    FieldValue value;
    std::string unit;
    float step = 0.1f;
    bool read_only = false;
    FieldKind kind = FieldKind::automatic;
    std::optional<Range> range;
    std::vector<Choice> choices;
    std::function<bool(FieldValue&)> custom;
    Scalar list_default = 0;

    std::string path() const { return group + "." + name; }
};

struct Inspection {
    std::string title;
    std::vector<Field> fields;
};

void attach_inspector(Editor&,
                      std::function<Inspection(std::uint64_t)> describe,
                      std::function<CommandResult(std::uint64_t, const Changes&)> apply = {});

class InspectorModel {
  public:
    std::function<std::uint64_t()> selection;
    std::function<Inspection(std::uint64_t)> describe;
    std::function<CommandResult(std::uint64_t, const Changes&)> apply;

    std::size_t pending(std::uint64_t id) const;

    void revert(std::uint64_t id) { drafts_.erase(id); }

    CommandResult commit(std::uint64_t id);
    void edit(std::uint64_t id, const Field& field, FieldValue value);
    CommandResult undo();
    CommandResult redo();
    void reset_history(bool local, bool scene_changed);

  private:
    friend class Inspector;
    std::map<std::uint64_t, Changes> drafts_;
    FieldValue value(std::uint64_t id, const Field& field) const;

    struct Step {
        std::uint64_t id;
        Changes before, after;
    };

    std::deque<Step> undo_, redo_;
    bool local_ = true;
    std::uint64_t history_version_ = 0;
    std::uint64_t generation_ = 0;
    CommandResult replay(bool redo);
};

class Inspector final : public Panel {
  public:
    explicit Inspector(std::shared_ptr<InspectorModel> model);
    bool key(const KeyEvent&) override;
    CommandResult write() override;
    StatusLine status() const override;
    std::vector<HelpKey> help() const override;

  private:
    std::shared_ptr<InspectorModel> model_;
    std::uint64_t pinned_ = 0, shown_ = 0;
    std::uint64_t generation_ = 0;

    // One visible row: a field, or one axis of a vector field (axis >= 0).
    struct Row {
        std::string path;
        int axis = -1;
        friend bool operator==(const Row&, const Row&) = default;
    };

    std::string filter_, cursor_, feedback_;
    std::vector<Row> rows_;
    std::vector<KeyEvent> queued_;
    std::map<std::string, std::size_t> components_;
    bool awaiting_focus_ = false;
    bool scroll_to_cursor_ = false;

    Token background() const override { return Token::chrome; }

    bool focus_filter_ = false, focus_field_ = false, typing_ = false;
    bool editing_ = false; // the cursor row's number is an input field
    std::uint64_t target() const;
    Row cursor_row();
    void ui();
};

} // namespace kr::ui::imgui
