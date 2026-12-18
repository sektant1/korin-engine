#include "fields.h"

#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <limits>
#include <set>
#include <span>

namespace kr::ui::imgui {

std::span<float> vector_components(FieldValue& v) {
    if (auto* p = std::get_if<Vec2>(&v)) {
        return *p;
    }
    if (auto* p = std::get_if<Vec3>(&v)) {
        return *p;
    }
    if (auto* p = std::get_if<Vec4>(&v)) {
        return *p;
    }
    return {};
}

static bool reference(FieldKind kind) {
    return kind == FieldKind::asset || kind == FieldKind::entity || kind == FieldKind::enumeration;
}

bool valid_field(const Field& f, const FieldValue& v) {
    if (v.index() != f.value.index() || !std::isfinite(f.step) || f.step <= 0) {
        return false;
    }
    if (f.range &&
        (!std::isfinite(f.range->min) || !std::isfinite(f.range->max) || f.range->min > f.range->max)) {
        return false;
    }
    if (reference(f.kind)) {
        auto id = std::get_if<std::uint64_t>(&v);
        if (!id || f.range) {
            return false;
        }
        std::set<std::uint64_t> ids;
        for (const auto& c : f.choices) {
            if (c.label.empty() || !ids.insert(c.id).second) {
                return false;
            }
        }
        return ids.contains(*id);
    }
    if (!f.choices.empty() || (f.kind != FieldKind::automatic && !std::holds_alternative<Vec4>(v))) {
        return false;
    }
    auto number = [&](double n) {
        return std::isfinite(n) && (!f.range || (n >= f.range->min && n <= f.range->max)) &&
               (f.kind != FieldKind::color || (n >= 0 && n <= 1));
    };
    auto scalar = [&](const auto& n) {
        using T = std::decay_t<decltype(n)>;
        if constexpr (std::is_same_v<T, int> || std::is_same_v<T, float>) {
            return number(n);
        } else {
            return !f.range;
        }
    };
    return std::visit(
        [&](const auto& n) {
            using T = std::decay_t<decltype(n)>;
            if constexpr (std::is_same_v<T, Vec2> || std::is_same_v<T, Vec3> || std::is_same_v<T, Vec4>) {
                return std::all_of(n.begin(), n.end(), number);
            } else if constexpr (std::is_same_v<T, ScalarList>) {
                return std::all_of(
                    n.begin(), n.end(), [&](const Scalar& s) { return std::visit(scalar, s); });
            } else if constexpr (std::is_same_v<T, std::uint64_t>) {
                return bool(f.custom);
            } else {
                return scalar(n);
            }
        },
        v);
}

static bool advance(const Field& f, FieldValue& v, int direction) {
    if (auto* b = std::get_if<bool>(&v)) {
        *b = !*b;
    } else if (auto* id = std::get_if<std::uint64_t>(&v)) {
        if (f.choices.empty()) {
            return false;
        }
        auto it =
            std::find_if(f.choices.begin(), f.choices.end(), [&](const Choice& c) { return c.id == *id; });
        if (it == f.choices.end()) {
            it = f.choices.begin();
        } else if (direction > 0) {
            it = std::next(it) == f.choices.end() ? f.choices.begin() : std::next(it);
        } else {
            it = std::prev(it == f.choices.begin() ? f.choices.end() : it);
        }
        *id = it->id;
    } else {
        auto clamp = [&](double n) {
            if (f.kind == FieldKind::color) {
                n = std::clamp(n, 0., 1.);
            }
            if (f.range && f.range->min <= f.range->max) {
                n = std::clamp(n, f.range->min, f.range->max);
            }
            return n;
        };
        if (auto* i = std::get_if<int>(&v)) {
            const double n = clamp(*i + direction * std::max(1., std::round(double(f.step))));
            if (n < std::numeric_limits<int>::min() || n > std::numeric_limits<int>::max() ||
                !std::isfinite(n)) {
                return false;
            }
            *i = static_cast<int>(n);
        } else if (auto* x = std::get_if<float>(&v)) {
            *x = static_cast<float>(clamp(*x + direction * double(f.step)));
        } else {
            return false;
        }
    }
    return true;
}

bool step_field(const Field& f, FieldValue& v, std::size_t& index, char32_t key) {
    auto vec = vector_components(v);
    auto* list = std::get_if<ScalarList>(&v);
    const auto count = list ? list->size() : vec.size();
    if (index >= count) {
        index = 0;
    }
    if (key == U'[' || key == U']') {
        if (count) {
            index = (index + (key == U']' ? 1 : count - 1)) % count;
        }
        return false;
    }
    if (list && key == U'+') {
        index = count;
        list->push_back(f.list_default);
        return true;
    }
    if (list && count && key == U'-') {
        list->erase(list->begin() + static_cast<std::ptrdiff_t>(index));
        if (index && index + 1 == count) {
            --index;
        }
        return true;
    }
    if (key != U'h' && key != U'l') {
        return false;
    }
    const int direction = key == U'h' ? -1 : 1;
    if (!vec.empty()) {
        FieldValue n = vec[index];
        if (!advance(f, n, direction)) {
            return false;
        }
        vec[index] = std::get<float>(n);
        return true;
    }
    if (list && count) {
        return std::visit(
            [&](auto& item) {
                FieldValue n = item;
                if (!advance(f, n, direction)) {
                    return false;
                }
                item = std::get<std::decay_t<decltype(item)>>(n);
                return true;
            },
            (*list)[index]);
    }
    return advance(f, v, direction);
}

static bool scalar_widget(auto& n) {
    using T = std::decay_t<decltype(n)>;
    if constexpr (std::is_same_v<T, int>) {
        return ImGui::InputInt("##value", &n, 0, 0);
    } else if constexpr (std::is_same_v<T, float>) {
        return ImGui::InputFloat("##value", &n, 0, 0, "%.3f");
    } else if constexpr (std::is_same_v<T, std::string>) {
        return input_string("##value", n);
    } else if constexpr (std::is_same_v<T, bool>) {
        if (ImGui::Button(n ? "[x]###value" : "[ ]###value")) {
            n = !n;
            return true;
        }
    }
    return false;
}

bool draw_field(const Field& f, FieldValue& v, std::size_t& index, bool focus) {
    if (f.custom) {
        return f.custom(v);
    }
    if (auto* id = std::get_if<std::uint64_t>(&v)) {
        const auto it =
            std::find_if(f.choices.begin(), f.choices.end(), [&](const Choice& c) { return c.id == *id; });
        const char* preview = it == f.choices.end() ? "unavailable" : it->label.c_str();
        bool changed = false;
        if (ImGui::BeginCombo("##choice", preview)) {
            for (const auto& c : f.choices) {
                ImGui::PushID(std::to_string(c.id).c_str());
                if (ImGui::Selectable(c.label.c_str(), c.id == *id)) {
                    *id = c.id;
                    changed = true;
                }
                ImGui::PopID();
            }
            ImGui::EndCombo();
        }
        return changed;
    }
    auto vec = vector_components(v);
    auto* list = std::get_if<ScalarList>(&v);
    if (!vec.empty() || list) {
        const auto count = list ? list->size() : vec.size();
        if (index >= count) {
            index = 0;
        }
        if (list) {
            if (ImGui::SmallButton("+")) {
                return step_field(f, v, index, U'+');
            }
            ImGui::SameLine();
            if (ImGui::SmallButton("-")) {
                return step_field(f, v, index, U'-');
            }
            ImGui::SameLine();
            if (!count) {
                ImGui::TextDisabled("empty");
                return false;
            }
        }
        const char* axes = f.kind == FieldKind::color ? "RGBA" : "XYZW";
        auto label =
            list ? std::to_string(index + 1) + "/" + std::to_string(count) : std::string(1, axes[index]);
        if (ImGui::SmallButton(label.c_str())) {
            index = (index + 1) % count;
        }
        ImGui::SameLine();
        ImGui::PushID(std::to_string(index).c_str());
        ImGui::SetNextItemWidth(-1);
        if (focus) {
            ImGui::SetKeyboardFocusHere();
        }
        const bool changed = list ? std::visit([](auto& n) { return scalar_widget(n); }, (*list)[index])
                                  : scalar_widget(vec[index]);
        ImGui::PopID();
        return changed;
    }
    if (focus) {
        ImGui::SetKeyboardFocusHere();
    }
    return std::visit([](auto& n) { return scalar_widget(n); }, v);
}

} // namespace kr::ui::imgui
