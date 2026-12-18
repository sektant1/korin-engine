#include "korin/ui/imgui/inspector.h"

#include "korin/ui/editor.h"

#include <imgui.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <stdexcept>

#include "fields.h"

namespace kr::ui::imgui {

void attach_inspector(Editor& editor,
                      std::function<Inspection(std::uint64_t)> describe,
                      std::function<CommandResult(std::uint64_t, const Changes&)> apply) {
    auto model = std::make_shared<InspectorModel>();
    model->selection = [&editor] { return editor.selection(); };
    model->describe = std::move(describe);
    if (apply) {
        model->apply = [&editor, apply = std::move(apply)](std::uint64_t id, const Changes& changes) {
            auto result = apply(id, changes);
            if (result.ok) {
                editor.scene_changed();
            }
            return result;
        };
    }
    editor.set_inspector([model](std::string_view) { return std::make_shared<Inspector>(model); },
                         {[model] { return model->undo(); }, [model] { return model->redo(); }},
                         [model](bool local, bool reset) { model->reset_history(local, reset); });
}

namespace {

void send_edit_key(const KeyEvent& ev) {
    if (ev.key >= 0x20 && ev.key < key::named) {
        ImGui::GetIO().AddInputCharacter(static_cast<unsigned>(ev.key));
    } else {
        send_key(ev);
    }
}

} // namespace

bool input_string(const char* label, std::string& text) {
    return ImGui::InputText(
        label,
        text.data(),
        text.capacity() + 1,
        ImGuiInputTextFlags_CallbackResize,
        [](ImGuiInputTextCallbackData* data) {
            auto& s = *static_cast<std::string*>(data->UserData);
            s.resize(static_cast<std::size_t>(data->BufTextLen));
            data->Buf = s.data();
            return 0;
        },
        &text);
}

namespace {
bool matches(const std::string& path, const std::string& filter) {
    return filter.empty() ||
           std::search(
               path.begin(), path.end(), filter.begin(), filter.end(), [](unsigned char a, unsigned char b) {
                   return std::tolower(a) == std::tolower(b);
               }) != path.end();
}

// Columns of a field row (ContextPanel, guide 6.14): marker 2ch | name | control |
// number 7ch | unit 5ch. x offsets from the row's left edge.
struct RowLayout {
    float name = 0, name_w = 0;
    float control = 0, control_w = 0;
    float number = 0, number_w = 0;
    float unit = 0, unit_w = 0;
};

RowLayout row_layout(float width, float cell, bool compact) {
    RowLayout l;
    const float gap = cell;
    l.unit_w = 5 * cell;
    l.number_w = 7 * cell;
    l.unit = width - l.unit_w;
    l.number = l.unit - gap - l.number_w;
    l.control_w =
        compact ? 2 * cell : std::clamp(std::floor(width * 0.25f / cell) * cell, 6 * cell, 14 * cell);
    l.control = l.number - gap - l.control_w;
    l.name = 2 * cell;
    l.name_w = std::max(cell, l.control - gap - l.name);
    return l;
}

// Two decimals so numbers line up on the decimal point (three when the step is finer);
// integers keep the decimals' width as spaces so their last digit lines up too.
std::string number_text(float n, float step) {
    char buf[64];
    std::snprintf(buf, sizeof buf, "%.*f", step < 0.01f ? 3 : 2, static_cast<double>(n));
    return buf;
}

std::string number_text(int n) {
    return std::to_string(n) + "   ";
}

ImU32 u32(const ImVec4& c) {
    return ImGui::GetColorU32(c);
}

} // namespace

std::size_t InspectorModel::pending(std::uint64_t id) const {
    const auto it = drafts_.find(id);
    return it == drafts_.end() ? 0 : it->second.size();
}

FieldValue InspectorModel::value(std::uint64_t id, const Field& field) const {
    if (const auto it = drafts_.find(id); it != drafts_.end()) {
        const auto change = it->second.find(field.path());
        if (change != it->second.end() && change->second.index() == field.value.index() && !field.read_only) {
            return change->second;
        }
    }
    return field.value;
}

void InspectorModel::edit(std::uint64_t id, const Field& field, FieldValue next) {
    if (field.read_only) {
        return;
    }
    auto& changes = drafts_[id];
    if (next == field.value) {
        changes.erase(field.path());
    } else {
        changes[field.path()] = std::move(next);
    }
    if (changes.empty()) {
        drafts_.erase(id);
    }
}

static CommandResult snapshot(const Inspection& object, const Changes& changes, Changes& values) {
    for (const auto& [path, next] : changes) {
        auto field = std::find_if(
            object.fields.begin(), object.fields.end(), [&](const Field& f) { return f.path() == path; });
        if (field == object.fields.end() || field->read_only || field->value.index() != next.index()) {
            return {false, "Field unavailable: " + path};
        }
        if (!valid_field(*field, next)) {
            return {false, "Invalid value: " + path};
        }
        values.emplace(path, field->value);
    }
    return {};
}

void InspectorModel::reset_history(bool local, bool scene_changed) {
    ++history_version_;
    local_ = local;
    undo_.clear();
    redo_.clear();
    if (scene_changed) {
        drafts_.clear();
        ++generation_;
    }
}

CommandResult InspectorModel::undo() {
    return replay(false);
}

CommandResult InspectorModel::redo() {
    return replay(true);
}

CommandResult InspectorModel::replay(bool redo) {
    auto& source = redo ? redo_ : undo_;
    auto& destination = redo ? undo_ : redo_;
    if (source.empty() || !apply || !describe) {
        return {false, redo ? "Nothing to redo" : "Nothing to undo"};
    }
    const auto version = history_version_;
    const auto step = source.back();
    if (pending(step.id)) {
        return {false, "Apply or revert pending edits first"};
    }
    const auto& next = redo ? step.after : step.before;
    Changes current;
    if (auto r = snapshot(describe(step.id), next, current); !r.ok) {
        return r;
    }
    if (version != history_version_) {
        return {false, "History changed during inspection"};
    }
    if (current != (redo ? step.before : step.after)) {
        return {false, "Entity changed outside the Inspector"};
    }
    auto result = apply(step.id, next);
    if (!result.ok || version != history_version_) {
        return result;
    }
    destination.push_back(std::move(source.back()));
    source.pop_back();
    ++history_version_;
    return {true, redo ? "Redone" : "Undone"};
}

CommandResult InspectorModel::commit(std::uint64_t id) {
    if (!pending(id)) {
        return {true, "No pending changes"};
    }
    if (!apply || !describe) {
        return {false, "Inspector is read-only"};
    }
    const auto changes = drafts_.at(id);
    const auto version = history_version_;
    const auto scene = generation_;
    Step step{id, {}, {}};
    if (auto r = snapshot(describe(id), changes, step.before); !r.ok) {
        return r;
    }
    if (version != history_version_) {
        return {false, "History changed during inspection"};
    }
    auto result = apply(id, changes);
    if (!result.ok || scene != generation_) {
        return result;
    }
    revert(id);
    if (local_ && version == history_version_) {
        redo_.clear();
        const auto accepted = describe(id);
        if (version != history_version_) {
            return result;
        }
        ++history_version_;
        if (!snapshot(accepted, changes, step.after).ok) {
            undo_.clear();
            return {true, "Applied; history reset because fields disappeared"};
        }
        undo_.push_back(std::move(step));
        if (undo_.size() > 100) {
            undo_.pop_front();
        }
    }
    return result;
}

Inspector::Inspector(std::shared_ptr<InspectorModel> model)
    : Panel("inspector", [this] { ui(); }, "inspector"), model_(std::move(model)) {
    if (!model_ || !model_->selection || !model_->describe) {
        throw std::invalid_argument("Inspector requires selection and describe callbacks");
    }
}

Inspector::Row Inspector::cursor_row() {
    for (const auto& r : rows_) {
        if (r.path == cursor_ && r.axis >= 0) {
            return {cursor_, static_cast<int>(components_[cursor_])};
        }
    }
    return {cursor_, -1};
}

std::uint64_t Inspector::target() const {
    return pinned_ && generation_ == model_->generation_ ? pinned_ : model_->selection();
}

CommandResult Inspector::write() {
    return model_->commit(target());
}

StatusLine Inspector::status() const {
    auto s = Panel::status();
    s.dirty = model_->pending(target()) != 0;
    return s;
}

std::vector<HelpKey> Inspector::help() const {
    return {{"j k", "next / previous field or axis"},
            {"h l", "step value"},
            {"<CR>", "edit field"},
            {"[ ]", "axis or list item"},
            {"+ -", "append or remove list item"},
            {"/", "filter fields"},
            {"p", "pin / follow selection"},
            {":w", "apply changes"},
            {"u", "revert changes"}};
}

bool Inspector::key(const KeyEvent& ev) {
    if (ev.mods != mod_none) {
        return Panel::key(ev);
    }
    if (awaiting_focus_) {
        queued_.push_back(ev);
        return true;
    }
    if (typing_) {
        send_edit_key(ev);
        return true;
    }
    if (ev.key == U':' || ev.key == U'~' || ev.key == U'`') {
        return false;
    }
    const auto id = target();
    feedback_.clear();
    if (ev.key == U'/') {
        focus_filter_ = id != 0;
    } else if (ev.key == U'p') {
        pinned_ = pinned_ ? 0 : id;
    } else if (ev.key == U'u') {
        model_->revert(id);
    } else if (ev.key == U'j' || ev.key == U'k') {
        auto it = std::find(rows_.begin(), rows_.end(), cursor_row());
        if (it != rows_.end()) {
            if (ev.key == U'j' && it + 1 != rows_.end()) {
                ++it;
            }
            if (ev.key == U'k' && it != rows_.begin()) {
                --it;
            }
            cursor_ = it->path;
            if (it->axis >= 0) {
                components_[cursor_] = static_cast<std::size_t>(it->axis);
            }
            editing_ = false;
            scroll_to_cursor_ = true;
        }
    } else if (id && id == shown_ &&
               (ev.key == U'h' || ev.key == U'l' || ev.key == key::enter || ev.key == U'[' ||
                ev.key == U']' || ev.key == U'+' || ev.key == U'-')) {
        for (const auto& f : model_->describe(id).fields) {
            if (f.path() != cursor_ || f.read_only || !model_->apply) {
                continue;
            }
            auto v = model_->value(id, f);
            if (f.custom) {
                return Panel::key(ev);
            }
            const bool toggle = std::holds_alternative<bool>(v) || std::holds_alternative<std::uint64_t>(v);
            if (ev.key == key::enter && !toggle) {
                auto* list = std::get_if<ScalarList>(&v);
                if (!list || !list->empty()) {
                    focus_field_ = true;
                }
            } else if (step_field(f, v, components_[cursor_], ev.key == key::enter ? U'l' : ev.key)) {
                model_->edit(id, f, std::move(v));
            }
            break;
        }
    } else {
        return Panel::key(ev);
    }
    awaiting_focus_ = focus_field_ || focus_filter_;
    return true;
}

void Inspector::ui() {
    if (generation_ != model_->generation_) {
        generation_ = model_->generation_;
        pinned_ = shown_ = 0;
        queued_.clear();
        filter_.clear();
        cursor_.clear();
        feedback_.clear();
        focus_filter_ = false;
        awaiting_focus_ = typing_ = focus_field_ = false;
    }
    const auto id = target();
    if (shown_ != id) {
        shown_ = id;
        components_.clear();
        cursor_.clear();
        feedback_.clear();
        focus_field_ = false;
        awaiting_focus_ = focus_filter_;
        queued_.clear();
    }
    typing_ = false;
    rows_.clear();
    const auto object = id ? model_->describe(id) : Inspection{};
    const auto chrome = ImGui::GetStyleColorVec4(ImGuiCol_PopupBg);
    const auto muted = ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled);
    const auto accent = ImGui::GetStyleColorVec4(ImGuiCol_InputTextCursor);
    const auto text = ImGui::GetStyleColorVec4(ImGuiCol_Text);
    const auto line = ImGui::GetStyleColorVec4(ImGuiCol_Border);
    const auto bar = ImGui::GetStyleColorVec4(ImGuiCol_MenuBarBg);
    const auto pad = ImGui::GetStyle().WindowPadding;
    const auto pos = ImGui::GetWindowPos();
    const auto cell = ImGui::CalcTextSize("M").x;
    const int cols = static_cast<int>(ImGui::GetContentRegionAvail().x / cell);
    const bool compact = cols < 28;
    ImGui::GetWindowDrawList()->AddRectFilled(
        pos,
        {pos.x + ImGui::GetWindowWidth(), pos.y + ImGui::GetFrameHeight() + pad.y},
        ImGui::GetColorU32(bar));
    ImGui::TextColored(muted, "%s", compact && id ? "Insp" : "Inspector");
    if (id) {
        ImGui::SameLine();
        const auto title = ellipsize(object.title, std::max(0, cols - (compact ? 7 : 12)));
        ImGui::TextColored(text, "· %s", title.c_str());
    }
    if (!id || object.fields.empty()) {
        awaiting_focus_ = focus_filter_ = focus_field_ = false;
        queued_.clear();
        ImGui::TextWrapped("Select a node in Hierarchy with Enter or a click.");
        return;
    }
    ImGui::PushID(std::to_string(generation_).c_str());
    ImGui::TextColored(
        ImGui::GetStyleColorVec4(ImGuiCol_TextLink), "#%llu", static_cast<unsigned long long>(id));
    ImGui::SameLine();
    ImGui::PushStyleColor(ImGuiCol_Text, muted);
    ImGui::PushStyleColor(ImGuiCol_Button, chrome);
    if (ImGui::SmallButton(pinned_ ? "[pinned]" : compact ? "[follow]" : "[follows selection]")) {
        pinned_ = pinned_ ? 0 : id;
    }
    ImGui::PopStyleColor(2);
    ImGui::AlignTextToFramePadding();
    ImGui::TextDisabled("%s", compact ? "/" : "/ filter");
    ImGui::SameLine();
    if (focus_filter_) {
        ImGui::SetKeyboardFocusHere();
    }
    focus_filter_ = false;
    ImGui::SetNextItemWidth(-1);
    input_string("##filter", filter_);
    typing_ = ImGui::IsItemActive();
    ImGui::PushID(std::to_string(id).c_str());
    const float footer = ImGui::GetFrameHeightWithSpacing() * (feedback_.empty() ? 2 : 3);
    ImGui::PushStyleColor(ImGuiCol_ChildBg, chrome);
    ImGui::PushStyleColor(ImGuiCol_Header, chrome);
    const auto desk = theme_color(Token::desk);
    const auto code_str = theme_color(Token::code_str);
    bool number_input = false; // the cursor row drew its number as an input this frame

    // One field row (guide 6.14): marker, name, control, number, unit. Text is drawn
    // straight into the draw list at cell positions; only the parts that take input are
    // ImGui items. Returns true when `v` changed.
    auto field_row = [&](const Field& f, FieldValue& v, int axis, bool current, bool read_only) {
        ImGui::PushID(axis);
        auto* dl = ImGui::GetWindowDrawList();
        const auto& style = ImGui::GetStyle();
        const float width = ImGui::GetContentRegionAvail().x;
        const float height = ImGui::GetFrameHeight();
        const ImVec2 at = ImGui::GetCursorScreenPos();
        const ImVec2 end{at.x + width, at.y + height};
        const float ty = at.y + style.FramePadding.y;
        const auto l = row_layout(width, cell, compact);
        const auto path = f.path();
        auto put = [&](float x, const ImVec4& color, const std::string& str) {
            dl->AddText({at.x + x, ty}, u32(color), str.c_str());
        };
        // An invisible button over [x, x + w) of the row; true when clicked.
        auto hit = [&](const char* name, float x, float w) {
            ImGui::SetCursorScreenPos({at.x + x, at.y});
            ImGui::InvisibleButton(name, {std::max(w, 1.0f), height});
            return ImGui::IsItemClicked();
        };
        const auto fg = current ? text : muted;
        bool changed = false;

        if (current) {
            dl->AddRectFilled(at, end, u32(line));
        }
        // 1. marker: `*` changed but not applied, on the field's first row
        if (axis <= 0 && v != f.value) {
            put(0, current ? text : accent, "*");
        }
        // 2. name; a vector's later rows keep the name's place blank so the axis letters
        // line up, and only the name is shortened, never the axis
        const int name_cols = std::max(1, static_cast<int>(l.name_w / cell));
        if (axis < 0) {
            put(l.name, text, ellipsize(f.name, name_cols));
        } else {
            const char* letters = f.kind == FieldKind::color ? "rgba" : "xyzw";
            const auto base = ellipsize(f.name, std::max(1, name_cols - 2));
            const auto base_cols = std::count_if(base.begin(), base.end(), [](char c) {
                return (static_cast<unsigned char>(c) & 0xC0) != 0x80;
            });
            if (axis == 0) {
                put(l.name, text, base);
            }
            put(l.name + cell * static_cast<float>(base_cols + 1), text, std::string(1, letters[axis]));
        }

        // 3-4. control and number
        float* fp =
            axis >= 0 ? &vector_components(v)[static_cast<std::size_t>(axis)] : std::get_if<float>(&v);
        int* ip = axis >= 0 ? nullptr : std::get_if<int>(&v);
        const float span = l.unit - l.control - cell; // control + number columns
        if (f.custom) {
            ImGui::SetCursorScreenPos({at.x + l.control, at.y});
            ImGui::PushItemWidth(span);
            ImGui::BeginDisabled(read_only);
            changed = f.custom(v);
            ImGui::EndDisabled();
            ImGui::PopItemWidth();
        } else if (fp || ip) {
            const double value = fp ? static_cast<double>(*fp) : static_cast<double>(*ip);
            if (f.range && f.range->max > f.range->min) {
                // [=====|---] slider; click or drag to set
                const int inner = std::max(3, static_cast<int>(l.control_w / cell) - 2);
                const double frac =
                    std::clamp((value - f.range->min) / (f.range->max - f.range->min), 0., 1.);
                const int handle = static_cast<int>(std::lround(frac * (inner - 1)));
                put(l.control,
                    current ? text : muted,
                    "[" + std::string(static_cast<std::size_t>(handle), '='));
                put(l.control + cell * static_cast<float>(1 + handle), current ? text : accent, "|");
                put(l.control + cell * static_cast<float>(2 + handle),
                    current ? muted : line,
                    std::string(static_cast<std::size_t>(inner - 1 - handle), '-') + "]");
                if (!read_only) {
                    hit("##bar", l.control, l.control_w);
                    if (ImGui::IsItemActive()) {
                        const float x0 = at.x + l.control + cell,
                                    x1 = x0 + cell * static_cast<float>(inner - 1);
                        const double t =
                            std::clamp((ImGui::GetIO().MousePos.x - x0) / std::max(x1 - x0, 1.0f), 0.f, 1.f);
                        double next = f.range->min + t * (f.range->max - f.range->min);
                        if (f.step > 0) {
                            next = f.range->min + std::round((next - f.range->min) / f.step) * f.step;
                        }
                        next = std::clamp(next, f.range->min, f.range->max);
                        if (fp && *fp != static_cast<float>(next)) {
                            *fp = static_cast<float>(next);
                            changed = true;
                        } else if (ip && *ip != static_cast<int>(std::lround(next))) {
                            *ip = static_cast<int>(std::lround(next));
                            changed = true;
                        }
                    }
                }
            } else if (current && !read_only) {
                // ◂ ▸ steppers, only on the cursor row, at the right of the control column
                const float right = l.control + l.control_w;
                put(right - 2 * cell, text, "\u25C2");
                put(right - cell, text, "\u25B8");
                auto& index = components_[path];
                if (hit("##dec", right - 2 * cell, cell)) {
                    changed |= step_field(f, v, index, U'h');
                }
                if (hit("##inc", right - cell, cell)) {
                    changed |= step_field(f, v, index, U'l');
                }
                fp = axis >= 0 ? &vector_components(v)[static_cast<std::size_t>(axis)]
                               : std::get_if<float>(&v);
                ip = axis >= 0 ? nullptr : std::get_if<int>(&v);
            }
            if (current && !read_only && (editing_ || focus_field_)) {
                ImGui::SetCursorScreenPos({at.x + l.number, at.y});
                ImGui::SetNextItemWidth(l.number_w);
                if (focus_field_) {
                    ImGui::SetKeyboardFocusHere();
                }
                changed |= fp ? ImGui::InputFloat("##number", fp, 0, 0, "%.3f")
                              : ImGui::InputInt("##number", ip, 0, 0);
                typing_ |= ImGui::IsItemActive();
                editing_ = focus_field_ || ImGui::IsItemActive();
                number_input = true;
            } else {
                const auto str = fp ? number_text(*fp, f.step) : number_text(*ip);
                const float tw = ImGui::CalcTextSize(str.c_str()).x;
                const float x = l.number + l.number_w - tw;
                if (current) { // the value under the cursor in reverse
                    dl->AddRectFilled(
                        {at.x + x - cell * 0.5f, at.y}, {at.x + x + tw + cell * 0.5f, end.y}, u32(accent));
                }
                put(x, current ? desk : text, str);
                if (!read_only && hit("##value", l.number, l.number_w) && ImGui::IsMouseDoubleClicked(0)) {
                    focus_field_ = true;
                }
            }
        } else if (auto* b = std::get_if<bool>(&v)) {
            put(l.control, current ? text : muted, "[");
            put(l.control + cell, current ? text : accent, *b ? "x" : " ");
            put(l.control + 2 * cell, current ? text : muted, "]");
            if (!read_only && hit("##toggle", l.control, 3 * cell)) {
                *b = !*b;
                changed = true;
            }
        } else if (read_only && !vector_components(v).empty()) {
            // a live struct: { x = 1.20, y = 0.00 }
            const char* letters = f.kind == FieldKind::color ? "rgba" : "xyzw";
            std::string str = "{ ";
            std::size_t i = 0;
            for (float n : vector_components(v)) {
                str += std::string(i ? ", " : "") + letters[i] + " = " + number_text(n, f.step);
                ++i;
            }
            str += " }";
            put(l.control, text, ellipsize(str, std::max(1, static_cast<int>(span / cell))));
        } else {
            // text, choices and lists: the stock widgets across the control and number columns
            ImGui::SetCursorScreenPos({at.x + l.control, at.y});
            ImGui::PushItemWidth(span);
            if (read_only) {
                ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 0);
                ImGui::PushStyleColor(ImGuiCol_FrameBg, current ? line : chrome);
                ImGui::PushStyleColor(ImGuiCol_Button, current ? line : chrome);
            }
            ImGui::BeginDisabled(read_only);
            changed = draw_field(f, v, components_[path], focus_field_ && current);
            if (ImGui::IsItemActive()) {
                typing_ |= !std::holds_alternative<std::uint64_t>(v);
            }
            ImGui::EndDisabled();
            if (read_only) {
                ImGui::PopStyleColor(2);
                ImGui::PopStyleVar();
            }
            ImGui::PopItemWidth();
        }

        // 5. unit or type; live (read-only) values read in code_str
        if (!f.unit.empty()) {
            const float tw = ImGui::CalcTextSize(f.unit.c_str()).x;
            put(width - tw, current ? text : (f.read_only ? code_str : fg), f.unit);
        }

        // the row: one line of the layout; a click anywhere on it moves the cursor here
        ImGui::SetCursorScreenPos(at);
        ImGui::Dummy({width, height});
        if (current && scroll_to_cursor_) {
            ImGui::SetScrollHereY();
        }
        if (ImGui::IsWindowHovered() && ImGui::IsMouseHoveringRect(at, end) && ImGui::IsMouseClicked(0)) {
            if (cursor_ != path) {
                editing_ = false;
            }
            cursor_ = path;
            if (axis >= 0) {
                components_[path] = static_cast<std::size_t>(axis);
            }
        }
        ImGui::PopID();
        return changed;
    };

    if (ImGui::BeginChild("fields", {0, -footer})) {
        std::string group;
        bool open = true;
        for (const auto& f : object.fields) {
            const auto path = f.path();
            if (!matches(path, filter_)) {
                continue;
            }
            if (group != f.group) {
                if (!group.empty()) {
                    ImGui::Separator();
                }
                group = f.group;
                ImGui::AlignTextToFramePadding();
                ImGui::TextColored(accent, "##");
                ImGui::SameLine();
                if (!filter_.empty()) {
                    ImGui::SetNextItemOpen(true);
                }
                open = ImGui::TreeNodeEx(
                    group.c_str(),
                    ImGuiTreeNodeFlags_DefaultOpen | ImGuiTreeNodeFlags_NoTreePushOnOpen |
                        ImGuiTreeNodeFlags_SpanAvailWidth | ImGuiTreeNodeFlags_FramePadding);
            }
            if (!open) {
                continue;
            }
            if (cursor_.empty()) {
                cursor_ = path;
            }
            auto v = model_->value(id, f);
            const bool read_only = f.read_only || !model_->apply;
            // Writable vectors take one row per axis; read-only ones are one live struct row.
            const int axes = read_only || f.custom ? 0 : static_cast<int>(vector_components(v).size());
            ImGui::PushID(path.c_str());
            bool changed = false;
            for (int axis = axes ? 0 : -1; axis < axes; ++axis) {
                rows_.push_back({path, axis});
                const bool current =
                    cursor_ == path && (axis < 0 || components_[path] == static_cast<std::size_t>(axis));
                changed |= field_row(f, v, axis, current, read_only);
            }
            if (changed && !read_only) {
                model_->edit(id, f, std::move(v));
            }
            ImGui::PopID();
        }
        if (rows_.empty()) {
            ImGui::TextDisabled("No visible fields");
        }
    }
    ImGui::EndChild();
    ImGui::PopStyleColor(2);
    if (!number_input) {
        editing_ = false;
    }
    scroll_to_cursor_ = false;
    if (awaiting_focus_ && typing_) {
        for (auto ev : queued_) {
            send_edit_key(ev);
        }
        queued_.clear();
        awaiting_focus_ = false;
    }
    if (!focused() || (rows_.empty() && !typing_ && filter_.empty())) {
        awaiting_focus_ = false;
        queued_.clear();
    }
    focus_field_ = false;
    if (std::none_of(rows_.begin(), rows_.end(), [&](const Row& r) { return r.path == cursor_; })) {
        cursor_ = rows_.empty() ? "" : rows_.front().path;
    }
    const auto count = model_->pending(id);
    ImGui::Separator();
    ImGui::BeginDisabled(!count);
    ImGui::PushStyleColor(ImGuiCol_Border, accent);
    if (ImGui::Button(compact ? ":w" : "Apply :w")) {
        feedback_ = model_->commit(id).message;
    }
    ImGui::PopStyleColor();
    ImGui::SameLine();
    if (ImGui::Button(compact ? "u" : "Revert u")) {
        model_->revert(id);
        feedback_.clear();
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::TextColored(count ? accent : muted, "%zu%s", count, compact ? " *" : " pending");
    if (!feedback_.empty()) {
        ImGui::TextUnformatted(feedback_.c_str());
    }
    ImGui::TextDisabled("%s", compact ? "j/k h/l / p" : "j/k move  h/l step  p pin");
    ImGui::PopID();
    ImGui::PopID();
}

} // namespace kr::ui::imgui
