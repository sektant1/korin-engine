// kr::ui::imgui::Fields<T>: an Inspector for copyable records, declared once per
// member instead of written as describe/apply callbacks.
//
//   imgui::Fields<Entity> fields;
//   fields.get = [&](std::uint64_t id) -> std::optional<Entity> { ... a copy, or nullopt };
//   fields.commit = [&](std::uint64_t id, const Entity& next) { ... one write; may refuse };
//   fields.title = [](const Entity& e) { return e.name; };
//   fields.bind("Transform.position", &Entity::position, {.step = 0.1f});
//   fields.bind("Render.layer", &Entity::layer, {.range = imgui::Range{0, 31}});
//   imgui::attach_inspector(editor, fields.describe_fn(), fields.apply_fn());
//
// Every read and write looks the record up again by its stable ID: nothing points into
// the world between frames. apply() validates the whole change set, stages it on a copy
// and hands the candidate to `commit` once, so a rejected value writes nothing. Undo and
// Redo go through the same path. For ECS storage, computed fields or records that can't
// be copied, write describe/apply by hand (attach_inspector) instead.
#pragma once

#include "korin/ui/imgui/inspector.h"

#include <string_view>
#include <type_traits>
#include <utility>

namespace kr::ui::imgui {

// The checks the Inspector applies to a value of `field` (range, choices, read-only
// custom controls...).
bool valid_field(const Field& field, const FieldValue& value);

struct FieldOptions {
    std::string unit{};
    float step = 0.1f;
    bool read_only = false;
    FieldKind kind = FieldKind::automatic;
    std::optional<Range> range{};
    std::vector<Choice> choices{};
    Scalar list_default = 0;
};

namespace detail {
template <class M, class V>
struct is_alternative;

template <class M, class... Ts>
struct is_alternative<M, std::variant<Ts...>> : std::bool_constant<(std::is_same_v<M, Ts> || ...)> {};
} // namespace detail

template <class T>
class Fields {
  public:
    std::function<std::optional<T>(std::uint64_t)> get;
    std::function<CommandResult(std::uint64_t, const T&)> commit;
    std::function<std::string(const T&)> title;

    // `path` is "Group.name". Fails on a duplicate or malformed path.
    template <class M>
    CommandResult bind(std::string path, M T::* member, FieldOptions options = {}) {
        static_assert(detail::is_alternative<M, FieldValue>::value,
                      "member type must be one of imgui::FieldValue's alternatives");
        const auto dot = path.find('.');
        if (dot == 0 || dot == std::string::npos || dot + 1 == path.size()) {
            return {false, "Field path must be Group.name: " + path};
        }
        for (const auto& b : bindings_) {
            if (b.path == path) {
                return {false, "Duplicate field: " + path};
            }
        }
        Binding b;
        b.path = path;
        b.field.group = path.substr(0, dot);
        b.field.name = path.substr(dot + 1);
        b.field.unit = std::move(options.unit);
        b.field.step = options.step;
        b.field.read_only = options.read_only;
        b.field.kind = options.kind;
        b.field.range = options.range;
        b.field.choices = std::move(options.choices);
        b.field.list_default = std::move(options.list_default);
        b.read = [member](const T& t) { return FieldValue(t.*member); };
        b.write = [member](T& t, const FieldValue& v) {
            if (!std::holds_alternative<M>(v)) {
                return false;
            }
            t.*member = std::get<M>(v);
            return true;
        };
        bindings_.push_back(std::move(b));
        return {};
    }

    Inspection describe(std::uint64_t id) const {
        Inspection out;
        const auto record = get ? get(id) : std::nullopt;
        if (!record) {
            return out;
        }
        if (title) {
            out.title = title(*record);
        }
        for (const auto& b : bindings_) {
            Field f = b.field;
            f.value = b.read(*record);
            out.fields.push_back(std::move(f));
        }
        return out;
    }

    CommandResult apply(std::uint64_t id, const Changes& changes) const {
        if (!get || !commit) {
            return {false, "Fields need get and commit"};
        }
        auto candidate = get(id);
        if (!candidate) {
            return {false, "Entity " + std::to_string(id) + " no longer exists"};
        }
        for (const auto& [path, value] : changes) {
            const Binding* b = find(path);
            if (!b) {
                return {false, "Unknown field: " + path};
            }
            Field current = b->field;
            current.value = b->read(*candidate);
            if (current.value.index() != value.index()) {
                return {false, "Wrong type for " + path};
            }
            if (b->field.read_only || !valid_field(current, value)) {
                return {false, "Invalid value: " + path};
            }
            if (!b->write(*candidate, value)) {
                return {false, "Wrong type for " + path};
            }
        }
        return commit(id, *candidate);
    }

    std::function<Inspection(std::uint64_t)> describe_fn() const {
        return [this](std::uint64_t id) { return describe(id); };
    }

    std::function<CommandResult(std::uint64_t, const Changes&)> apply_fn() const {
        return [this](std::uint64_t id, const Changes& c) { return apply(id, c); };
    }

  private:
    struct Binding {
        std::string path;
        Field field;
        std::function<FieldValue(const T&)> read;
        std::function<bool(T&, const FieldValue&)> write;
    };

    std::vector<Binding> bindings_;

    const Binding* find(std::string_view path) const {
        for (const auto& b : bindings_) {
            if (b.path == path) {
                return &b;
            }
        }
        return nullptr;
    }
};

} // namespace kr::ui::imgui
