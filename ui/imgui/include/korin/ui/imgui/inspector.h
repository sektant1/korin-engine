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
enum class FieldKind { Automatic, Color, Quaternion, Enumeration, Asset, Entity };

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
    bool readOnly = false;
    FieldKind kind = FieldKind::Automatic;
    std::optional<Range> range;
    std::vector<Choice> choices;
    std::function<bool(FieldValue&)> custom;
    Scalar listDefault = 0;

    std::string path() const { return group + "." + name; }
};

struct Inspection {
    std::string title;
    std::vector<Field> fields;
};

void attachInspector(Editor&,
                     std::function<Inspection(std::uint64_t)> describe,
                     std::function<CommandResult(std::uint64_t, const Changes&)> apply = {});

class InspectorModel {
  public:
    std::function<std::uint64_t()> selection;
    std::function<Inspection(std::uint64_t)> describe;
    std::function<CommandResult(std::uint64_t, const Changes&)> apply;

    std::size_t pending(std::uint64_t id) const;

    void revert(std::uint64_t id) { m_drafts.erase(id); }

    CommandResult commit(std::uint64_t id);
    void edit(std::uint64_t id, const Field& field, FieldValue value);
    CommandResult undo();
    CommandResult redo();
    void resetHistory(bool local, bool sceneChanged);

  private:
    friend class Inspector;
    std::map<std::uint64_t, Changes> m_drafts;
    FieldValue value(std::uint64_t id, const Field& field) const;

    struct Step {
        std::uint64_t id;
        Changes before, after;
    };

    std::deque<Step> m_undo, m_redo;
    bool m_local = true;
    std::uint64_t m_historyVersion = 0;
    std::uint64_t m_generation = 0;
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
    std::shared_ptr<InspectorModel> m_model;
    std::uint64_t m_pinned = 0, m_shown = 0;
    std::uint64_t m_generation = 0;

    // One visible row: a field, or one axis of a vector field (axis >= 0).
    struct Row {
        std::string path;
        int axis = -1;
        friend bool operator==(const Row&, const Row&) = default;
    };

    std::string m_filter, m_cursor, m_feedback;
    std::vector<Row> m_rows;
    std::vector<KeyEvent> m_queued;
    std::map<std::string, std::size_t> m_components;
    bool m_awaitingFocus = false;
    bool m_scrollToCursor = false;

    Token background() const override { return Token::Chrome; }

    bool m_focusFilter = false, m_focusField = false, m_typing = false;
    bool m_editing = false; // the cursor row's number is an input field
    std::uint64_t target() const;
    Row cursorRow();
    void ui();
};

} // namespace kr::ui::imgui
