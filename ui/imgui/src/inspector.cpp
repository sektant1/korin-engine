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

void attachInspector(Editor& editor,
                     std::function<Inspection(std::uint64_t)> describe,
                     std::function<CommandResult(std::uint64_t, const Changes&)> apply) {
    auto model = std::make_shared<InspectorModel>();
    model->selection = [&editor] { return editor.selection(); };
    model->describe = std::move(describe);
    if (apply) {
        model->apply = [&editor, apply = std::move(apply)](std::uint64_t id, const Changes& changes) {
            auto result = apply(id, changes);
            if (result.ok) {
                editor.sceneChanged();
            }
            return result;
        };
    }
    editor.setInspector([model](std::string_view) { return std::make_shared<Inspector>(model); },
                        {[model] { return model->undo(); }, [model] { return model->redo(); }},
                        [model](bool local, bool reset) { model->resetHistory(local, reset); });
}

namespace {

void sendEditKey(const KeyEvent& ev) {
    if (ev.key >= 0x20 && ev.key < key::kNamed) {
        ImGui::GetIO().AddInputCharacter(static_cast<unsigned>(ev.key));
    } else {
        sendKey(ev);
    }
}

} // namespace

bool inputString(const char* label, std::string& text) {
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
    float name = 0, nameW = 0;
    float control = 0, controlW = 0;
    float number = 0, numberW = 0;
    float unit = 0, unitW = 0;
};

RowLayout rowLayout(float width, float cell, bool compact) {
    RowLayout l;
    const float gap = cell;
    l.unitW = 5 * cell;
    l.numberW = 7 * cell;
    l.unit = width - l.unitW;
    l.number = l.unit - gap - l.numberW;
    l.controlW =
        compact ? 2 * cell : std::clamp(std::floor(width * 0.25f / cell) * cell, 6 * cell, 14 * cell);
    l.control = l.number - gap - l.controlW;
    l.name = 2 * cell;
    l.nameW = std::max(cell, l.control - gap - l.name);
    return l;
}

// Two decimals so numbers line up on the decimal point (three when the step is finer);
// integers keep the decimals' width as spaces so their last digit lines up too.
std::string numberText(float n, float step) {
    char buf[64];
    std::snprintf(buf, sizeof buf, "%.*f", step < 0.01f ? 3 : 2, static_cast<double>(n));
    return buf;
}

std::string numberText(int n) {
    return std::to_string(n) + "   ";
}

ImU32 u32(const ImVec4& c) {
    return ImGui::GetColorU32(c);
}

} // namespace

std::size_t InspectorModel::pending(std::uint64_t id) const {
    const auto it = m_drafts.find(id);
    return it == m_drafts.end() ? 0 : it->second.size();
}

FieldValue InspectorModel::value(std::uint64_t id, const Field& field) const {
    if (const auto it = m_drafts.find(id); it != m_drafts.end()) {
        const auto change = it->second.find(field.path());
        if (change != it->second.end() && change->second.index() == field.value.index() && !field.readOnly) {
            return change->second;
        }
    }
    return field.value;
}

void InspectorModel::edit(std::uint64_t id, const Field& field, FieldValue next) {
    if (field.readOnly) {
        return;
    }
    auto& changes = m_drafts[id];
    if (next == field.value) {
        changes.erase(field.path());
    } else {
        changes[field.path()] = std::move(next);
    }
    if (changes.empty()) {
        m_drafts.erase(id);
    }
}

static CommandResult snapshot(const Inspection& object, const Changes& changes, Changes& values) {
    for (const auto& [path, next] : changes) {
        auto field = std::find_if(
            object.fields.begin(), object.fields.end(), [&](const Field& f) { return f.path() == path; });
        if (field == object.fields.end() || field->readOnly || field->value.index() != next.index()) {
            return {false, "Field unavailable: " + path};
        }
        if (!validField(*field, next)) {
            return {false, "Invalid value: " + path};
        }
        values.emplace(path, field->value);
    }
    return {};
}

void InspectorModel::resetHistory(bool local, bool sceneChanged) {
    ++m_historyVersion;
    m_local = local;
    m_undo.clear();
    m_redo.clear();
    if (sceneChanged) {
        m_drafts.clear();
        ++m_generation;
    }
}

CommandResult InspectorModel::undo() {
    return replay(false);
}

CommandResult InspectorModel::redo() {
    return replay(true);
}

CommandResult InspectorModel::replay(bool redo) {
    auto& source = redo ? m_redo : m_undo;
    auto& destination = redo ? m_undo : m_redo;
    if (source.empty() || !apply || !describe) {
        return {false, redo ? "Nothing to redo" : "Nothing to undo"};
    }
    const auto version = m_historyVersion;
    const auto step = source.back();
    if (pending(step.id)) {
        return {false, "Apply or revert pending edits first"};
    }
    const auto& next = redo ? step.after : step.before;
    Changes current;
    if (auto r = snapshot(describe(step.id), next, current); !r.ok) {
        return r;
    }
    if (version != m_historyVersion) {
        return {false, "History changed during inspection"};
    }
    if (current != (redo ? step.before : step.after)) {
        return {false, "Entity changed outside the Inspector"};
    }
    auto result = apply(step.id, next);
    if (!result.ok || version != m_historyVersion) {
        return result;
    }
    destination.push_back(std::move(source.back()));
    source.pop_back();
    ++m_historyVersion;
    return {true, redo ? "Redone" : "Undone"};
}

CommandResult InspectorModel::commit(std::uint64_t id) {
    if (!pending(id)) {
        return {true, "No pending changes"};
    }
    if (!apply || !describe) {
        return {false, "Inspector is read-only"};
    }
    const auto changes = m_drafts.at(id);
    const auto version = m_historyVersion;
    const auto scene = m_generation;
    Step step{id, {}, {}};
    if (auto r = snapshot(describe(id), changes, step.before); !r.ok) {
        return r;
    }
    if (version != m_historyVersion) {
        return {false, "History changed during inspection"};
    }
    auto result = apply(id, changes);
    if (!result.ok || scene != m_generation) {
        return result;
    }
    revert(id);
    if (m_local && version == m_historyVersion) {
        m_redo.clear();
        const auto accepted = describe(id);
        if (version != m_historyVersion) {
            return result;
        }
        ++m_historyVersion;
        if (!snapshot(accepted, changes, step.after).ok) {
            m_undo.clear();
            return {true, "Applied; history reset because fields disappeared"};
        }
        m_undo.push_back(std::move(step));
        if (m_undo.size() > 100) {
            m_undo.pop_front();
        }
    }
    return result;
}

Inspector::Inspector(std::shared_ptr<InspectorModel> model)
    : Panel("inspector", [this] { ui(); }, "inspector"), m_model(std::move(model)) {
    if (!m_model || !m_model->selection || !m_model->describe) {
        throw std::invalid_argument("Inspector requires selection and describe callbacks");
    }
}

Inspector::Row Inspector::cursorRow() {
    for (const auto& r : m_rows) {
        if (r.path == m_cursor && r.axis >= 0) {
            return {m_cursor, static_cast<int>(m_components[m_cursor])};
        }
    }
    return {m_cursor, -1};
}

std::uint64_t Inspector::target() const {
    return m_pinned && m_generation == m_model->m_generation ? m_pinned : m_model->selection();
}

CommandResult Inspector::write() {
    return m_model->commit(target());
}

StatusLine Inspector::status() const {
    auto s = Panel::status();
    s.dirty = m_model->pending(target()) != 0;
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
    if (ev.mods != ModNone) {
        return Panel::key(ev);
    }
    if (m_awaitingFocus) {
        m_queued.push_back(ev);
        return true;
    }
    if (m_typing) {
        sendEditKey(ev);
        return true;
    }
    if (ev.key == U':' || ev.key == U'~' || ev.key == U'`') {
        return false;
    }
    const auto id = target();
    m_feedback.clear();
    if (ev.key == U'/') {
        m_focusFilter = id != 0;
    } else if (ev.key == U'p') {
        m_pinned = m_pinned ? 0 : id;
    } else if (ev.key == U'u') {
        m_model->revert(id);
    } else if (ev.key == U'j' || ev.key == U'k') {
        auto it = std::find(m_rows.begin(), m_rows.end(), cursorRow());
        if (it != m_rows.end()) {
            if (ev.key == U'j' && it + 1 != m_rows.end()) {
                ++it;
            }
            if (ev.key == U'k' && it != m_rows.begin()) {
                --it;
            }
            m_cursor = it->path;
            if (it->axis >= 0) {
                m_components[m_cursor] = static_cast<std::size_t>(it->axis);
            }
            m_editing = false;
            m_scrollToCursor = true;
        }
    } else if (id && id == m_shown &&
               (ev.key == U'h' || ev.key == U'l' || ev.key == key::kEnter || ev.key == U'[' ||
                ev.key == U']' || ev.key == U'+' || ev.key == U'-')) {
        for (const auto& f : m_model->describe(id).fields) {
            if (f.path() != m_cursor || f.readOnly || !m_model->apply) {
                continue;
            }
            auto v = m_model->value(id, f);
            if (f.custom) {
                return Panel::key(ev);
            }
            const bool toggle = std::holds_alternative<bool>(v) || std::holds_alternative<std::uint64_t>(v);
            if (ev.key == key::kEnter && !toggle) {
                auto* list = std::get_if<ScalarList>(&v);
                if (!list || !list->empty()) {
                    m_focusField = true;
                }
            } else if (stepField(f, v, m_components[m_cursor], ev.key == key::kEnter ? U'l' : ev.key)) {
                m_model->edit(id, f, std::move(v));
            }
            break;
        }
    } else {
        return Panel::key(ev);
    }
    m_awaitingFocus = m_focusField || m_focusFilter;
    return true;
}

void Inspector::ui() {
    if (m_generation != m_model->m_generation) {
        m_generation = m_model->m_generation;
        m_pinned = m_shown = 0;
        m_queued.clear();
        m_filter.clear();
        m_cursor.clear();
        m_feedback.clear();
        m_focusFilter = false;
        m_awaitingFocus = m_typing = m_focusField = false;
    }
    const auto id = target();
    if (m_shown != id) {
        m_shown = id;
        m_components.clear();
        m_cursor.clear();
        m_feedback.clear();
        m_focusField = false;
        m_awaitingFocus = m_focusFilter;
        m_queued.clear();
    }
    m_typing = false;
    m_rows.clear();
    const auto object = id ? m_model->describe(id) : Inspection{};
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
        m_awaitingFocus = m_focusFilter = m_focusField = false;
        m_queued.clear();
        ImGui::TextWrapped("Select a node in Hierarchy with Enter or a click.");
        return;
    }
    ImGui::PushID(std::to_string(m_generation).c_str());
    ImGui::TextColored(
        ImGui::GetStyleColorVec4(ImGuiCol_TextLink), "#%llu", static_cast<unsigned long long>(id));
    ImGui::SameLine();
    ImGui::PushStyleColor(ImGuiCol_Text, muted);
    ImGui::PushStyleColor(ImGuiCol_Button, chrome);
    if (ImGui::SmallButton(m_pinned ? "[pinned]" : compact ? "[follow]" : "[follows selection]")) {
        m_pinned = m_pinned ? 0 : id;
    }
    ImGui::PopStyleColor(2);
    ImGui::AlignTextToFramePadding();
    ImGui::TextDisabled("%s", compact ? "/" : "/ filter");
    ImGui::SameLine();
    if (m_focusFilter) {
        ImGui::SetKeyboardFocusHere();
    }
    m_focusFilter = false;
    ImGui::SetNextItemWidth(-1);
    inputString("##filter", m_filter);
    m_typing = ImGui::IsItemActive();
    ImGui::PushID(std::to_string(id).c_str());
    const float footer = ImGui::GetFrameHeightWithSpacing() * (m_feedback.empty() ? 2 : 3);
    ImGui::PushStyleColor(ImGuiCol_ChildBg, chrome);
    ImGui::PushStyleColor(ImGuiCol_Header, chrome);
    const auto desk = themeColor(Token::Desk);
    const auto codeStr = themeColor(Token::CodeStr);
    bool numberInput = false; // the cursor row drew its number as an input this frame

    // One field row (guide 6.14): marker, name, control, number, unit. Text is drawn
    // straight into the draw list at cell positions; only the parts that take input are
    // ImGui items. Returns true when `v` changed.
    auto fieldRow = [&](const Field& f, FieldValue& v, int axis, bool current, bool readOnly) {
        ImGui::PushID(axis);
        auto* dl = ImGui::GetWindowDrawList();
        const auto& style = ImGui::GetStyle();
        const float width = ImGui::GetContentRegionAvail().x;
        const float height = ImGui::GetFrameHeight();
        const ImVec2 at = ImGui::GetCursorScreenPos();
        const ImVec2 end{at.x + width, at.y + height};
        const float ty = at.y + style.FramePadding.y;
        const auto l = rowLayout(width, cell, compact);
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
        const int nameCols = std::max(1, static_cast<int>(l.nameW / cell));
        if (axis < 0) {
            put(l.name, text, ellipsize(f.name, nameCols));
        } else {
            const char* letters = f.kind == FieldKind::Color ? "rgba" : "xyzw";
            const auto base = ellipsize(f.name, std::max(1, nameCols - 2));
            const auto baseCols = std::count_if(base.begin(), base.end(), [](char c) {
                return (static_cast<unsigned char>(c) & 0xC0) != 0x80;
            });
            if (axis == 0) {
                put(l.name, text, base);
            }
            put(l.name + cell * static_cast<float>(baseCols + 1), text, std::string(1, letters[axis]));
        }

        // 3-4. control and number
        float* fp = axis >= 0 ? &vectorComponents(v)[static_cast<std::size_t>(axis)] : std::get_if<float>(&v);
        int* ip = axis >= 0 ? nullptr : std::get_if<int>(&v);
        const float span = l.unit - l.control - cell; // control + number columns
        if (f.custom) {
            ImGui::SetCursorScreenPos({at.x + l.control, at.y});
            ImGui::PushItemWidth(span);
            ImGui::BeginDisabled(readOnly);
            changed = f.custom(v);
            ImGui::EndDisabled();
            ImGui::PopItemWidth();
        } else if (fp || ip) {
            const double value = fp ? static_cast<double>(*fp) : static_cast<double>(*ip);
            if (f.range && f.range->max > f.range->min) {
                // [=====|---] slider; click or drag to set
                const int inner = std::max(3, static_cast<int>(l.controlW / cell) - 2);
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
                if (!readOnly) {
                    hit("##bar", l.control, l.controlW);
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
            } else if (current && !readOnly) {
                // ◂ ▸ steppers, only on the cursor row, at the right of the control column
                const float right = l.control + l.controlW;
                put(right - 2 * cell, text, "\u25C2");
                put(right - cell, text, "\u25B8");
                auto& index = m_components[path];
                if (hit("##dec", right - 2 * cell, cell)) {
                    changed |= stepField(f, v, index, U'h');
                }
                if (hit("##inc", right - cell, cell)) {
                    changed |= stepField(f, v, index, U'l');
                }
                fp =
                    axis >= 0 ? &vectorComponents(v)[static_cast<std::size_t>(axis)] : std::get_if<float>(&v);
                ip = axis >= 0 ? nullptr : std::get_if<int>(&v);
            }
            if (current && !readOnly && (m_editing || m_focusField)) {
                ImGui::SetCursorScreenPos({at.x + l.number, at.y});
                ImGui::SetNextItemWidth(l.numberW);
                if (m_focusField) {
                    ImGui::SetKeyboardFocusHere();
                }
                changed |= fp ? ImGui::InputFloat("##number", fp, 0, 0, "%.3f")
                              : ImGui::InputInt("##number", ip, 0, 0);
                m_typing |= ImGui::IsItemActive();
                m_editing = m_focusField || ImGui::IsItemActive();
                numberInput = true;
            } else {
                const auto str = fp ? numberText(*fp, f.step) : numberText(*ip);
                const float tw = ImGui::CalcTextSize(str.c_str()).x;
                const float x = l.number + l.numberW - tw;
                if (current) { // the value under the cursor in reverse
                    dl->AddRectFilled(
                        {at.x + x - cell * 0.5f, at.y}, {at.x + x + tw + cell * 0.5f, end.y}, u32(accent));
                }
                put(x, current ? desk : text, str);
                if (!readOnly && hit("##value", l.number, l.numberW) && ImGui::IsMouseDoubleClicked(0)) {
                    m_focusField = true;
                }
            }
        } else if (auto* b = std::get_if<bool>(&v)) {
            put(l.control, current ? text : muted, "[");
            put(l.control + cell, current ? text : accent, *b ? "x" : " ");
            put(l.control + 2 * cell, current ? text : muted, "]");
            if (!readOnly && hit("##toggle", l.control, 3 * cell)) {
                *b = !*b;
                changed = true;
            }
        } else if (readOnly && !vectorComponents(v).empty()) {
            // a live struct: { x = 1.20, y = 0.00 }
            const char* letters = f.kind == FieldKind::Color ? "rgba" : "xyzw";
            std::string str = "{ ";
            std::size_t i = 0;
            for (float n : vectorComponents(v)) {
                str += std::string(i ? ", " : "") + letters[i] + " = " + numberText(n, f.step);
                ++i;
            }
            str += " }";
            put(l.control, text, ellipsize(str, std::max(1, static_cast<int>(span / cell))));
        } else {
            // text, choices and lists: the stock widgets across the control and number columns
            ImGui::SetCursorScreenPos({at.x + l.control, at.y});
            ImGui::PushItemWidth(span);
            if (readOnly) {
                ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 0);
                ImGui::PushStyleColor(ImGuiCol_FrameBg, current ? line : chrome);
                ImGui::PushStyleColor(ImGuiCol_Button, current ? line : chrome);
            }
            ImGui::BeginDisabled(readOnly);
            changed = drawField(f, v, m_components[path], m_focusField && current);
            if (ImGui::IsItemActive()) {
                m_typing |= !std::holds_alternative<std::uint64_t>(v);
            }
            ImGui::EndDisabled();
            if (readOnly) {
                ImGui::PopStyleColor(2);
                ImGui::PopStyleVar();
            }
            ImGui::PopItemWidth();
        }

        // 5. unit or type; live (read-only) values read in code_str
        if (!f.unit.empty()) {
            const float tw = ImGui::CalcTextSize(f.unit.c_str()).x;
            put(width - tw, current ? text : (f.readOnly ? codeStr : fg), f.unit);
        }

        // the row: one line of the layout; a click anywhere on it moves the cursor here
        ImGui::SetCursorScreenPos(at);
        ImGui::Dummy({width, height});
        if (current && m_scrollToCursor) {
            ImGui::SetScrollHereY();
        }
        if (ImGui::IsWindowHovered() && ImGui::IsMouseHoveringRect(at, end) && ImGui::IsMouseClicked(0)) {
            if (m_cursor != path) {
                m_editing = false;
            }
            m_cursor = path;
            if (axis >= 0) {
                m_components[path] = static_cast<std::size_t>(axis);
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
            if (!matches(path, m_filter)) {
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
                if (!m_filter.empty()) {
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
            if (m_cursor.empty()) {
                m_cursor = path;
            }
            auto v = m_model->value(id, f);
            const bool readOnly = f.readOnly || !m_model->apply;
            // Writable vectors take one row per axis; read-only ones are one live struct row.
            const int axes = readOnly || f.custom ? 0 : static_cast<int>(vectorComponents(v).size());
            ImGui::PushID(path.c_str());
            bool changed = false;
            for (int axis = axes ? 0 : -1; axis < axes; ++axis) {
                m_rows.push_back({path, axis});
                const bool current =
                    m_cursor == path && (axis < 0 || m_components[path] == static_cast<std::size_t>(axis));
                changed |= fieldRow(f, v, axis, current, readOnly);
            }
            if (changed && !readOnly) {
                m_model->edit(id, f, std::move(v));
            }
            ImGui::PopID();
        }
        if (m_rows.empty()) {
            ImGui::TextDisabled("No visible fields");
        }
    }
    ImGui::EndChild();
    ImGui::PopStyleColor(2);
    if (!numberInput) {
        m_editing = false;
    }
    m_scrollToCursor = false;
    if (m_awaitingFocus && m_typing) {
        for (auto ev : m_queued) {
            sendEditKey(ev);
        }
        m_queued.clear();
        m_awaitingFocus = false;
    }
    if (!focused() || (m_rows.empty() && !m_typing && m_filter.empty())) {
        m_awaitingFocus = false;
        m_queued.clear();
    }
    m_focusField = false;
    if (std::none_of(m_rows.begin(), m_rows.end(), [&](const Row& r) { return r.path == m_cursor; })) {
        m_cursor = m_rows.empty() ? "" : m_rows.front().path;
    }
    const auto count = m_model->pending(id);
    ImGui::Separator();
    ImGui::BeginDisabled(!count);
    ImGui::PushStyleColor(ImGuiCol_Border, accent);
    if (ImGui::Button(compact ? ":w" : "Apply :w")) {
        m_feedback = m_model->commit(id).message;
    }
    ImGui::PopStyleColor();
    ImGui::SameLine();
    if (ImGui::Button(compact ? "u" : "Revert u")) {
        m_model->revert(id);
        m_feedback.clear();
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::TextColored(count ? accent : muted, "%zu%s", count, compact ? " *" : " pending");
    if (!m_feedback.empty()) {
        ImGui::TextUnformatted(m_feedback.c_str());
    }
    ImGui::TextDisabled("%s", compact ? "j/k h/l / p" : "j/k move  h/l step  p pin");
    ImGui::PopID();
    ImGui::PopID();
}

} // namespace kr::ui::imgui
