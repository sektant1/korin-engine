#include "korin/ui/imgui/inspector.h"

#include "korin/ui/editor.h"

#include <imgui.h>

#include <algorithm>
#include <cctype>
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
    return {{"j k", "next / previous field"},
            {"h l", "step value"},
            {"<CR>", "edit field"},
            {"[ ]", "component or item"},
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
        auto it = std::find(rows_.begin(), rows_.end(), cursor_);
        if (it != rows_.end()) {
            if (ev.key == U'j' && it + 1 != rows_.end()) {
                ++it;
            }
            if (ev.key == U'k' && it != rows_.begin()) {
                --it;
            }
            cursor_ = *it;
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
            rows_.push_back(path);
            if (cursor_.empty()) {
                cursor_ = path;
            }
            auto v = model_->value(id, f);
            ImGui::PushID(path.c_str());
            const bool current = cursor_ == path;
            if (current) {
                const auto start = ImGui::GetCursorScreenPos();
                ImGui::GetWindowDrawList()->AddRectFilled(
                    start,
                    {start.x + ImGui::GetContentRegionAvail().x, start.y + ImGui::GetFrameHeight()},
                    ImGui::GetColorU32(line));
            }
            ImGui::AlignTextToFramePadding();
            if (v != f.value) {
                ImGui::TextColored(current ? text : accent, "*");
            } else {
                ImGui::TextUnformatted(" ");
            }
            ImGui::SameLine();
            ImGui::TextColored(current ? text : muted, "%s %s", current ? ">" : " ", f.name.c_str());
            if (current && scroll_to_cursor_) {
                ImGui::SetScrollHereY();
            }
            if (ImGui::IsItemClicked()) {
                cursor_ = path;
            }
            const float width = ImGui::GetWindowWidth();
            const float label = width * 0.42f;
            if (ImGui::GetItemRectSize().x + ImGui::GetFrameHeight() < label) {
                ImGui::SameLine(label);
            }
            const float suffix = ImGui::CalcTextSize(f.unit.c_str()).x + ImGui::GetStyle().ItemSpacing.x;
            ImGui::SetNextItemWidth(
                std::max(ImGui::GetFrameHeight(), ImGui::GetContentRegionAvail().x - suffix));
            const bool read_only = f.read_only || !model_->apply;
            if (read_only) {
                ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 0);
                ImGui::PushStyleColor(ImGuiCol_FrameBg, current ? line : chrome);
                ImGui::PushStyleColor(ImGuiCol_Button, current ? line : chrome);
            }
            ImGui::BeginDisabled(read_only);
            const auto* checked = std::get_if<bool>(&v);
            if (checked) {
                ImGui::PushStyleColor(ImGuiCol_Text, *checked && !current ? accent : text);
            }
            const bool changed = draw_field(f, v, components_[path], focus_field_ && current);
            if (checked) {
                ImGui::PopStyleColor();
            }
            if (ImGui::IsItemClicked()) {
                cursor_ = path;
            }
            if (ImGui::IsItemActive()) {
                cursor_ = path;
                typing_ = !checked && !std::holds_alternative<std::uint64_t>(v);
            }
            ImGui::EndDisabled();
            if (read_only) {
                ImGui::PopStyleColor(2);
                ImGui::PopStyleVar();
            }
            if (changed && !read_only) {
                model_->edit(id, f, std::move(v));
            }
            if (!f.unit.empty()) {
                ImGui::SameLine();
                ImGui::TextColored(current ? text : muted, "%s", f.unit.c_str());
            }
            ImGui::PopID();
        }
        if (rows_.empty()) {
            ImGui::TextDisabled("No visible fields");
        }
    }
    ImGui::EndChild();
    ImGui::PopStyleColor(2);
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
    if (std::find(rows_.begin(), rows_.end(), cursor_) == rows_.end()) {
        cursor_ = rows_.empty() ? "" : rows_.front();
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
