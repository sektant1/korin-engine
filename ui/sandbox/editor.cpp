#include "editor.hpp"
#include "vimkorin/command_line.hpp"
#include "vimkorin/console.hpp"
#include "vimkorin/focus.hpp"
#include "vimkorin/key_notation.hpp"
#include "vimkorin/split_view.hpp"
#include "vimkorin/menu_bar.hpp"
#include "vimkorin/status_line.hpp"
#include "vimkorin/tree_view.hpp"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <set>

namespace vimkorin {

namespace {

std::string_view trim(std::string_view s) {
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.front()))) s.remove_prefix(1);
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back()))) s.remove_suffix(1);
    return s;
}

bool same_ci(std::string_view a, std::string_view b) {
    return a.size() == b.size() &&
           std::equal(a.begin(), a.end(), b.begin(), [](char x, char y) {
               return std::tolower(static_cast<unsigned char>(x)) ==
                      std::tolower(static_cast<unsigned char>(y));
           });
}

}  // namespace

Editor::Editor(std::string config, std::string file, neovim::SessionOptions options)
    : config_(std::move(config)) {
    layout_ = tree_.layout(grid_);
    add_commands();
    add_mappings();
    init_menu();
    load_config();
    try {
        session_ = std::make_unique<neovim::Session>(std::move(options));
        buffers_[focused_] = session_->create_view();
        last_text_ = focused_;
        input_.set_text_buffer(current_text().get());
        if (!file.empty()) show_result(current_text()->edit(file));
    } catch (const std::exception& e) {
        session_.reset();
        input_.echo(e.what(), false);
    }
}

std::shared_ptr<TextBuffer> Editor::current_text() const {
    const auto it = buffers_.find(focused_);
    return it == buffers_.end() ? nullptr : it->second;
}

void Editor::show_result(const CommandResult& result) {
    if (!result.ok || !result.message.empty()) input_.echo(result.message, result.ok);
}

void Editor::load_config() {
    lua_.reset();
    lua_ = std::make_unique<lua::Runtime>(input_, &bar_);
    if (!config_.empty()) show_result(lua_->load_config(config_));
    sync_menu_bar(bar_, registry_);
    map_key_help();
}

// <leader>? with the leader the config chose; mapped again after every config load.
void Editor::map_key_help() {
    if (!help_lhs_.empty()) {
        input_.unmap(Mode::normal, help_lhs_ + "?");
        input_.unmap(Mode::normal, help_lhs_ + "e");
    }
    help_lhs_ = key_notation({input_.options().leader});
    input_.map(Mode::normal, help_lhs_ + "?", [this](int) {
        open_which_key({KeyEvent{input_.options().leader}});
        return CommandResult{};
    }, "show the keys after the leader");
    input_.map(Mode::normal, help_lhs_ + "e", [this](int) { return toggle_explorer(); },
               "toggle the file explorer");
}

void Editor::open_key_help() {
    auto extra = modal_input_builtin_keys();
    for (const auto& [keys, desc] : std::initializer_list<std::pair<const char*, const char*>>{
             {"j k", "explorer: down / up"}, {"gg G", "explorer: first / last item"},
             {"l h", "explorer: open / close the folder"}, {"<CR>", "explorer: open the file or folder"},
             {"R", "explorer: reload from disk"}, {"-", "explorer: parent folder"},
             {"za", "explorer: open / close the folder"}, {"zM zR", "explorer: close / open every folder"},
             {"/", "explorer: search names"}, {"n N", "explorer: next / previous match"},
             {"j k", "showcase: scroll down / up"}})
        extra.push_back({"n", keys, desc});
    help_.entries = key_help_entries(input_, std::move(extra));
    // The catch-all <C-w> keys (unknown ones, <C-w><C-x> twins) have no description.
    std::erase_if(help_.entries, [](const KeyHelpEntry& e) {
        return e.keys.starts_with("<C-w>") && e.desc == "<function>";
    });
    help_.scroll = 0;
    help_.pending_g = false;
    help_.open = true;
}

// Names for the key groups the which-key popup shows.
static WhichKeyGroups which_key_groups(char32_t leader) {
    WhichKeyGroups g;
    g[{KeyEvent{U'w', mod_ctrl}}] = "windows";
    g[{KeyEvent{leader}}] = "leader";
    g[{KeyEvent{U'g'}}] = "go";
    g[{KeyEvent{U'z'}}] = "folds";
    return g;
}

void Editor::open_which_key(std::vector<KeyEvent> prefix, int count) {
    input_.cancel_pending();
    const auto* map = input_.keymap(Mode::normal);
    wk_.items = map ? which_key_items(*map, prefix, which_key_groups(input_.options().leader))
                    : std::vector<WhichKeyItem>{};
    // ? in the popup lists every keymap (:Keymaps), so it is not offered as a key.
    std::erase_if(wk_.items, [](const WhichKeyItem& i) { return i.key == "?"; });
    if (wk_.items.empty()) {
        wk_.open = false;
        return;
    }
    wk_.foot_extra = "? all keymaps";
    wk_.open = true;
    wk_count_ = count;
    wk_.prefix_text = (count > 0 ? std::to_string(count) : std::string()) +
                      (prefix.size() == 1 && prefix[0].key == U' ' && prefix[0].mods == mod_none
                           ? std::string("Space") : keys_notation(prefix));
    if (const auto p = panes_.find(focused_); p != panes_.end())
        wk_.title = p->second.kind == PaneKind::explorer ? "explorer" : "showcase";
    else if (const auto t = current_text(); t && !t->state().path.empty())
        wk_.title = std::filesystem::path(t->state().path).filename().string();
    else
        wk_.title = "[No Name]";
    wk_.prefix = std::move(prefix);
}

// While open the popup is modal: <Esc> closes it, <BS> goes up a level, a group key
// goes down one and any other key runs its mapping (or closes the popup).
bool Editor::which_key_key(const KeyEvent& key, std::int64_t now) {
    if (!wk_.open) return false;
    if (key.mods == mod_none && key.key == key::escape) {
        wk_.open = false;
        return true;
    }
    if (key.mods == mod_none && key.key == key::backspace) {
        auto up = wk_.prefix;
        up.pop_back();
        if (up.empty()) wk_.open = false;
        else open_which_key(std::move(up), wk_count_);
        return true;
    }
    if (key.mods == mod_none && key.key == U'?') {
        wk_.open = false;
        open_key_help();
        return true;
    }
    auto seq = wk_.prefix;
    seq.push_back(key);
    const auto* map = input_.keymap(Mode::normal);
    if (map && map->has_longer(seq) && !map->find(seq)) {
        open_which_key(std::move(seq), wk_count_);
        return true;
    }
    wk_.open = false;
    if (!map || (!map->find(seq) && !map->has_longer(seq))) return true;  // nothing there
    // Typed again, count first; a sequence that is also a prefix resolves at once.
    for (char c : wk_count_ > 0 ? std::to_string(wk_count_) : std::string())
        input_.handle(KeyEvent{static_cast<char32_t>(c)}, now);
    for (const auto& k : seq) input_.handle(k, now);
    if (!input_.pending_sequence().empty()) input_.tick(input_.next_deadline());
    if (reload_pending_) { reload_pending_ = false; load_config(); }
    return true;
}

std::int64_t Editor::which_key_deadline() const {
    if (wk_.open || help_.open || input_.mode() != Mode::normal || input_.console_open() ||
        input_.pending_sequence().empty() || menu_state_.is_open())
        return -1;
    return input_.pending_since() + kWhichKeyDelayMs;
}

void Editor::key(const KeyEvent& key, std::int64_t now) {
    tick(now);
    if (which_key_key(key, now)) {
        tick(now);
        return;
    }
    const bool menu_keys = menu_state_.is_open() ||
        (input_.mode() == Mode::normal && !input_.console_open() &&
         !input_.host_command_active() && !help_.open);
    if (menu_keys) {
        const auto action = menu_bar_key(bar_, menu_state_, key);
        if (action.consumed) {
            if (!action.command.empty()) run_command(action.command);
            tick(now);
            return;
        }
    }
    if (key_help_key(help_, key, help_layout_)) return;  // the popup is modal
    if (pane_key(key)) {
        tick(now);
        return;
    }
    input_.handle(key, now);
    if (reload_pending_) { reload_pending_ = false; load_config(); }
    tick(now);
}

void Editor::mouse(const MouseEvent& ev, std::int64_t now) {
    tick(now);
    if (!menu_state_.is_open() &&
        (input_.mode() != Mode::normal || input_.console_open() ||
         input_.host_command_active() || help_.open))
        return;
    if (!drag_) {
        const auto action = menu_bar_mouse(bar_, menu_state_, menu_layout_, ev);
        if (action.consumed) {
            if (!action.command.empty()) run_command(action.command);
            tick(now);
            return;
        }
    }
    // Windows: a press on a separator starts a drag that resizes, a press in a window
    // focuses it.
    const auto cell_at = [&](SplitAxis axis) {
        return axis == SplitAxis::vertical ? grid_.col + (ev.x - area_.x) / std::max(1, cell_w_)
                                           : grid_.row + (ev.y - area_.y) / std::max(1, cell_h_);
    };
    const auto in_cells = [&](CellRect r) {
        const int col = grid_.col + (ev.x - area_.x) / std::max(1, cell_w_);
        const int row = grid_.row + (ev.y - area_.y) / std::max(1, cell_h_);
        return ev.x >= area_.x && ev.y >= area_.y && col >= r.col && col < r.right() &&
               row >= r.row && row < r.bottom();
    };
    switch (ev.kind) {
        case MouseEvent::Kind::down:
            if (ev.button != MouseButton::left) return;
            for (std::size_t i = 0; i < layout_.separators.size(); ++i) {
                const auto& sep = layout_.separators[i];
                if (!in_cells(sep.rect)) continue;
                drag_ = Drag{i, sep.axis, cell_at(sep.axis)};
                return;
            }
            for (const auto& w : layout_.windows)
                if (in_cells(w.rect) && w.id != focused_) {
                    show_result(focus(w.id));
                    break;
                }
            break;
        case MouseEvent::Kind::move:
            if (drag_) {
                const int at = cell_at(drag_->axis);
                if (at != drag_->last && tree_.drag_separator(drag_->separator, at - drag_->last, grid_)) {
                    relayout();
                    // Clamped moves leave the separator short of the pointer: follow it.
                    const auto& sep = layout_.separators[drag_->separator].rect;
                    drag_->last = drag_->axis == SplitAxis::vertical ? sep.col : sep.row;
                }
            }
            break;
        case MouseEvent::Kind::up: drag_.reset(); break;
        case MouseEvent::Kind::wheel: break;
    }
    tick(now);
}

void Editor::run_command(std::string_view line) {
    input_.execute(line);
    if (reload_pending_) { reload_pending_ = false; load_config(); }
}

void Editor::update_cursor(std::int64_t now) {
    const auto text = current_text();
    if (!text) return;
    if (last_cursor_ != text->state().cursor || last_mode_ != input_.mode() || last_focus_ != focused_) {
        blink_.reset(now);
        last_cursor_ = text->state().cursor;
        last_mode_ = input_.mode();
        last_focus_ = focused_;
    }
}

bool Editor::tick(std::int64_t now) {
    now_ = now;
    // A sequence still waiting after kWhichKeyDelayMs opens the which-key popup, which
    // stops its timeout: quick typists never see it.
    const auto wk_at = which_key_deadline();
    if (wk_at >= 0 && now >= wk_at && wk_at < input_.next_deadline()) {
        open_which_key(input_.pending_sequence(), input_.pending_count());
        update_cursor(now);
        return true;
    }
    const auto deadline = input_.next_deadline();
    input_.tick(now);
    bool changed = deadline >= 0 && deadline <= now;
    if (session_ && session_->alive()) {
        try {
            changed |= session_->poll();
            if (auto text = current_text()) input_.sync_text_mode(text->state().mode);
            const auto& message = session_->message();
            if (!message.message.empty() && message.message != backend_message_) {
                backend_message_ = message.message;
                show_result(message);
            }
        } catch (const std::exception& e) {
            input_.echo(e.what(), false);
            input_.set_text_buffer(nullptr);
            changed = true;
        }
    }
    update_cursor(now);
    return changed;
}

std::int64_t Editor::next_deadline(const Theme& theme, std::int64_t now) const {
    auto deadline = input_.next_deadline();
    auto include = [&](std::int64_t other) {
        if (other >= 0 && (deadline < 0 || other < deadline)) deadline = other;
    };
    include(blink_.next_deadline(theme, input_.mode(), !input_.console_open(), now));
    include(which_key_deadline());
    if (session_ && session_->alive()) include(now + 16);
    return deadline;
}

bool Editor::cursor_visible(const Theme& theme, std::int64_t now) const {
    return blink_.visible(theme, input_.mode(), !input_.console_open(), now);
}

CommandResult Editor::focus(WindowId id) {
    if (id == kNoWindow) return {};
    if (auto it = buffers_.find(id); it != buffers_.end() && session_) {
        auto result = session_->focus(*it->second);
        if (!result.ok) return result;
    }
    if (id != focused_ && tree_.contains(focused_)) previous_ = focused_;
    focused_ = id;
    if (buffers_.contains(id)) last_text_ = id;
    input_.set_text_buffer(current_text().get());
    update_cursor(now_);
    return {};
}

WindowId Editor::work_window() const {
    if (!is_explorer(focused_)) return focused_;
    if (tree_.contains(last_text_)) return last_text_;
    for (const WindowId id : tree_.windows())
        if (!is_explorer(id)) return id;
    return kNoWindow;
}

std::size_t Editor::main_window_count() const {
    std::size_t n = 0;
    for (const WindowId id : tree_.windows()) n += is_explorer(id) ? 0 : 1;
    return n;
}

WindowId Editor::focus_after_close(WindowId closing) const {
    if (previous_ != closing && tree_.contains(previous_) && !is_explorer(previous_)) return previous_;
    // The nearest window in tree order that isn't the explorer, else whatever is left.
    const auto order = tree_.windows();
    const auto it = std::find(order.begin(), order.end(), closing);
    const auto at = static_cast<std::ptrdiff_t>(it - order.begin());
    for (std::ptrdiff_t d = 1; d < static_cast<std::ptrdiff_t>(order.size()); ++d)
        for (const std::ptrdiff_t i : {at + d, at - d})
            if (i >= 0 && i < static_cast<std::ptrdiff_t>(order.size()) &&
                !is_explorer(order[static_cast<std::size_t>(i)]))
                return order[static_cast<std::size_t>(i)];
    for (const WindowId id : order)
        if (id != closing) return id;
    return kNoWindow;
}

CommandResult Editor::split(SplitAxis axis, std::string_view path) {
    const auto previous = focused_;
    const WindowId from = work_window();
    std::shared_ptr<TextBuffer> view;
    try {
        if (session_) {
            const auto it = buffers_.find(from);
            view = it != buffers_.end() ? session_->split_view(*it->second) : session_->create_view();
        }
    } catch (const std::exception& e) { return {false, e.what()}; }
    // With no window but the explorer, the new one goes to its right.
    const auto id = from == kNoWindow ? tree_.split_root(SplitAxis::vertical) : tree_.split(from, axis);
    if (id == kNoWindow) {
        if (view) session_->close(*view, true);
        return {false, "E36: Not enough room"};
    }
    if (view) buffers_[id] = view;
    relayout();
    auto result = focus(id);
    if (result.ok && view && !path.empty()) result = view->edit(path);
    if (!result.ok) {
        if (view) session_->close(*view, true);
        buffers_.erase(id);
        tree_.close(id);
        relayout();
        focus(previous);
    }
    return result;
}

CommandResult Editor::close(bool force) {
    if (tree_.window_count() == 1 || (!is_explorer(focused_) && main_window_count() == 1))
        return {false, "E444: Cannot close last window"};
    if (auto text = current_text(); text && session_) {
        const auto result = session_->close(*text, force);
        if (!result.ok) return result;
    }
    const WindowId closing = focused_;
    const WindowId next = focus_after_close(closing);
    input_.set_text_buffer(nullptr);
    buffers_.erase(closing);
    panes_.erase(closing);
    tree_.close(closing);
    if (previous_ == closing) previous_ = kNoWindow;
    relayout();
    focused_ = kNoWindow;  // `closing` is gone: don't remember it as the previous window
    return focus(next);
}

CommandResult Editor::only(bool force) {
    // The explorer stays: from it, :only keeps the last text window too.
    const WindowId keep = work_window();
    const auto kept = [&](WindowId id) { return id == keep || is_explorer(id); };
    const auto it_keep = buffers_.find(keep);
    const auto text = it_keep == buffers_.end() ? nullptr : it_keep->second;
    if (!force) {
        for (const auto& [id, view] : buffers_)
            if (!kept(id) && view->state().modified &&
                (!text || view->state().document != text->state().document))
                return {false, "E37: No write since last change"};
    }
    for (const auto id : tree_.windows()) {
        if (kept(id)) continue;
        if (auto it = buffers_.find(id); it != buffers_.end() && session_) {
            auto result = session_->close(*it->second, true);
            if (!result.ok) return result;
            buffers_.erase(it);
        }
        panes_.erase(id);
        tree_.close(id);
    }
    if (!tree_.contains(previous_)) previous_ = kNoWindow;
    relayout();
    return focus(tree_.contains(focused_) ? focused_ : keep);
}

CommandResult Editor::request_quit(bool force) {
    if (!force)
        for (const auto& [id, view] : buffers_)
            if (view->state().modified) {
                CommandResult result{false, "E37: No write since last change"};
                show_result(result);
                return result;
            }
    quit_ = true;
    return {};
}

CommandResult Editor::resize(SplitAxis axis, std::string_view arg) {
    arg = trim(arg);
    const auto have = [&] {
        const WindowRect* w = layout_.find(focused_);
        return w ? (axis == SplitAxis::vertical ? w->rect.cols : w->rect.rows) : 0;
    }();
    if (arg.empty()) {  // :resize alone maximizes, as in Vim
        tree_.set_size(focused_, axis, 1 << 20, grid_);
        relayout();
        return {};
    }
    const bool relative = arg.front() == '+' || arg.front() == '-';
    int n = 0;
    try {
        n = std::stoi(std::string(arg));
    } catch (const std::exception&) {
        return {false, "E475: Invalid argument: " + std::string(arg)};
    }
    tree_.resize(focused_, axis, relative ? n : n - have, grid_);
    relayout();
    return {};
}

CommandResult Editor::wincmd(std::string_view arg, int count) {
    if (arg.empty()) return {false, "E471: Argument required"};
    const int n = std::max(1, count);
    auto go = [&](WindowId id) { return id == kNoWindow ? CommandResult{} : focus(id); };
    auto move = [&](Direction direction) {
        auto target = focused_;
        for (int i = 0; i < n; ++i) target = focus_neighbor(layout_, target, direction);
        return go(target);
    };
    auto sized = [&](SplitAxis axis, int delta) {
        tree_.resize(focused_, axis, delta, grid_);
        relayout();
        return CommandResult{};
    };
    auto to_edge = [&](SplitAxis axis, bool first) -> CommandResult {
        if (is_explorer(focused_)) return {false, "E443: The explorer stays at the left"};
        tree_.move_to_edge(focused_, axis, first);
        relayout();
        return {};
    };
    const auto order = tree_.windows();
    const auto at = std::find(order.begin(), order.end(), focused_) - order.begin();
    const auto size = static_cast<std::ptrdiff_t>(order.size());
    switch (arg[0]) {
        case 'h': return move(Direction::left);
        case 'j': return move(Direction::down);
        case 'k': return move(Direction::up);
        case 'l': return move(Direction::right);
        case 'w':  // next window, or window N
            if (count > 0) return go(order[static_cast<std::size_t>(std::min<std::ptrdiff_t>(count, size) - 1)]);
            return go(order[static_cast<std::size_t>((at + 1) % size)]);
        case 'W':
            if (count > 0) return go(order[static_cast<std::size_t>(std::min<std::ptrdiff_t>(count, size) - 1)]);
            return go(order[static_cast<std::size_t>((at - 1 + size) % size)]);
        case 't': return go(order.front());
        case 'b': return go(order.back());
        case 'p':
            if (!tree_.contains(previous_)) return {false, "E441: There is no previous window"};
            return go(previous_);
        case 's': return split(SplitAxis::horizontal);
        case 'v': return split(SplitAxis::vertical);
        case 'n': {
            auto r = split(SplitAxis::horizontal);
            if (r.ok && current_text()) r = current_text()->command("enew");
            return r;
        }
        case 'c': return close();
        case 'q':  // like :quit: the last window quits the editor
            return !is_explorer(focused_) && main_window_count() == 1 ? request_quit() : close();
        case 'o': return only();
        case 'x': {
            if (is_explorer(focused_)) return {false, "E443: The explorer stays at the left"};
            if (tree_.exchange(focused_) == kNoWindow) return {false, "E443: No window to exchange with"};
            relayout();
            return {};
        }
        case 'H': return to_edge(SplitAxis::vertical, true);
        case 'L': return to_edge(SplitAxis::vertical, false);
        case 'K': return to_edge(SplitAxis::horizontal, true);
        case 'J': return to_edge(SplitAxis::horizontal, false);
        case '=': tree_.equalize(); relayout(); return {};
        case '>': return sized(SplitAxis::vertical, n);
        case '<': return sized(SplitAxis::vertical, -n);
        case '+': return sized(SplitAxis::horizontal, n);
        case '-': return sized(SplitAxis::horizontal, -n);
        case '|':
            tree_.set_size(focused_, SplitAxis::vertical, count > 0 ? count : 1 << 20, grid_);
            relayout();
            return {};
        case '_':
            tree_.set_size(focused_, SplitAxis::horizontal, count > 0 ? count : 1 << 20, grid_);
            relayout();
            return {};
        default: return {false, "E474: Invalid argument: <C-w>" + std::string(arg)};
    }
}

void Editor::add_commands() {
    auto with_text = [this](auto fn) -> CommandResult {
        auto text = current_text();
        return text ? fn(*text) : CommandResult{false, "No text backend"};
    };
    registry_.set_fallback([with_text](std::string_view line) {
        return with_text([&](TextBuffer& text) { return text.command(line); });
    });
    registry_.add("edit", [with_text](const CommandArgs& a) {
        return with_text([&](TextBuffer& text) { return text.edit(a.args, a.bang); });
    }, {.min_abbrev = 1, .help = "open a file; ! discards unsaved changes"});
    registry_.add("enew", [with_text](const CommandArgs& a) {
        return with_text([&](TextBuffer& text) { return text.command(a.bang ? "enew!" : "enew"); });
    }, {.min_abbrev = 3, .help = "new scratch document"});
    auto write = [with_text](const CommandArgs& a) {
        return with_text([&](TextBuffer& text) { return text.write(a.args, a.bang); });
    };
    registry_.add("write", write, {.min_abbrev = 1, .help = "save file, or save as a new path"});
    registry_.add("saveas", write, {.min_abbrev = 3, .help = "save under a new name"});
    registry_.add("wq", [this, write](const CommandArgs& a) {
        auto result = write(a);
        if (!result.ok) return result;
        return tree_.window_count() == 1 ? request_quit() : close();
    }, {.help = "write and close"});
    registry_.add("split", [this](const CommandArgs& a) { return split(SplitAxis::horizontal, a.args); },
                  {.min_abbrev = 2, .help = "split window"});
    registry_.add("vsplit", [this](const CommandArgs& a) { return split(SplitAxis::vertical, a.args); },
                  {.min_abbrev = 2, .help = "vertical split"});
    registry_.add("close", [this](const CommandArgs& a) { return close(a.bang); },
                  {.min_abbrev = 3, .help = "close window"});
    registry_.add("only", [this](const CommandArgs& a) { return only(a.bang); },
                  {.min_abbrev = 2, .help = "close other windows"});
    registry_.add("quit", [this](const CommandArgs& a) {
        // The last window that isn't the explorer quits, like Vim's last window.
        const bool last = tree_.window_count() == 1 || (!is_explorer(focused_) && main_window_count() == 1);
        return last ? request_quit(a.bang) : close(a.bang);
    }, {.min_abbrev = 1, .help = "close window or quit"});
    registry_.add("resize", [this](const CommandArgs& a) { return resize(SplitAxis::horizontal, a.args); },
                  {.min_abbrev = 3, .help = "window height: N, +N, -N; empty maximizes"});
    registry_.add("vertical", [this](const CommandArgs& a) -> CommandResult {
        const std::string_view rest = trim(a.args);
        const auto space = rest.find(' ');
        const std::string_view cmd = rest.substr(0, space);
        const std::string_view args = space == std::string_view::npos ? "" : rest.substr(space + 1);
        if (!cmd.empty() && std::string_view("resize").starts_with(cmd) && cmd.size() >= 3)
            return resize(SplitAxis::vertical, args);
        if (!cmd.empty() && std::string_view("split").starts_with(cmd) && cmd.size() >= 2)
            return split(SplitAxis::vertical, trim(args));
        if (!cmd.empty() && std::string_view("new").starts_with(cmd) && cmd.size() >= 3)
            return wincmd("v", 0).ok ? current_text() ? current_text()->command("enew") : CommandResult{}
                                     : CommandResult{false, "E36: Not enough room"};
        return {false, "E492: Not an editor command: vertical " + std::string(rest)};
    }, {.min_abbrev = 4, .help = "vertical resize N, vertical split, vertical new"});
    registry_.add("qall", [this](const CommandArgs& a) { return request_quit(a.bang); },
                  {.min_abbrev = 2, .help = "quit all windows"});
    registry_.add("wincmd", [this](const CommandArgs& a) { return wincmd(a.args, 1); },
                  {.min_abbrev = 4, .help = "window command h j k l s v c o"});
    registry_.add("echo", [](const CommandArgs& a) { return CommandResult{true, std::string(a.args)}; },
                  {.min_abbrev = 2, .help = "show text"});
    registry_.add("help", [this](const CommandArgs&) {
        input_.set_console_open(true);
        for (const auto* c : registry_.list()) input_.print(c->name + "  " + c->help);
        return CommandResult{};
    }, {.min_abbrev = 1, .help = "list commands"});
    registry_.add("clear", [this](const CommandArgs&) {
        input_.clear_console(); return CommandResult{};
    }, {.help = "clear console"});
    registry_.add("map", [this](const CommandArgs&) {
        input_.set_console_open(true);
        for (auto mode : {Mode::normal, Mode::insert, Mode::command})
            for (const auto& [lhs, action] : input_.keymap(mode)->all())
                input_.print(keys_notation(lhs) + "  " +
                    (action.fn ? "<callback>" : keys_notation(action.keys)) + "  " + action.desc);
        return CommandResult{};
    }, {.min_abbrev = 3, .help = "list host mappings"});
    registry_.add("set", [this, with_text](const CommandArgs& a) -> CommandResult {
        const std::string arg(a.args);
        if (arg.empty() || arg == "timeoutlen?" || arg == "timeoutlen")
            return {true, "timeoutlen=" + std::to_string(input_.options().timeout_ms)};
        if (arg.starts_with("timeoutlen=")) {
            try { input_.options().timeout_ms = std::max(0, std::stoi(arg.substr(11))); return {}; }
            catch (const std::exception&) { return {false, "E521: Number required"}; }
        }
        return with_text([&](TextBuffer& text) { return text.command("set " + arg); });
    }, {.min_abbrev = 2, .help = "set host timeout or editor options"});
    registry_.add("Explore", [this](const CommandArgs& a) { return explore(std::string(a.args)); },
                  {.min_abbrev = 2, .help = "file explorer at the left; optional folder"});
    registry_.add("Showcase", [this](const CommandArgs&) { return showcase(); },
                  {.help = "every component, like the ImGui demo"});
    registry_.add("Keymaps", [this](const CommandArgs&) {
        open_key_help(); return CommandResult{};
    }, {.help = "show all keymaps in a popup"});
    registry_.add("WhichKey", [this](const CommandArgs& a) {
        const auto keys = trim(a.args).empty() ? std::vector<KeyEvent>{KeyEvent{input_.options().leader}}
                                               : parse_keys(trim(a.args));
        open_which_key(keys);
        return wk_.open ? CommandResult{} : CommandResult{false, "no mappings after " + keys_notation(keys)};
    }, {.help = "the keys after a prefix (default: the leader)"});
    registry_.add("ReloadConfig", [this](const CommandArgs&) {
        reload_pending_ = true; return CommandResult{};
    }, {.help = "reload host Lua config"});
    registry_.add("Menu", [this](const CommandArgs& a) -> CommandResult {
        const std::string_view arg = trim(a.args);
        if (arg.empty()) {
            if (bar_.menus.empty()) return {false, "E154: No menus"};
            if (menu_state_.is_open()) menu_bar_close(menu_state_);
            else menu_bar_open(bar_, menu_state_, 0);
            return {};
        }
        const auto sep = arg.find_first_of(">/");
        if (sep != std::string_view::npos) {
            const auto menu_name = trim(arg.substr(0, sep));
            const auto entry_name = trim(arg.substr(sep + 1));
            const int mi = menu_bar_find(bar_, menu_name);
            if (mi < 0) return {false, "E154: Menu not found: " + std::string(menu_name)};
            for (const auto& e : bar_.menus[static_cast<std::size_t>(mi)].entries) {
                if (e.separator || !same_ci(e.label, entry_name)) continue;
                if (!e.enabled)
                    return {false, "E154: Menu entry disabled: " + std::string(entry_name)};
                return registry_.run(e.command);
            }
            return {false, "E154: Menu entry not found: " + std::string(entry_name)};
        }
        const int mi = menu_bar_find(bar_, arg);
        if (mi < 0) return {false, "E154: Menu not found: " + std::string(arg)};
        menu_bar_open(bar_, menu_state_, mi);
        return {};
    }, {.help = "open a menu, or run an entry: :Menu Build>Build game"});
    registry_.add("BuildGame", [](const CommandArgs& a) {
        return CommandResult{true, std::string("ok build started") + (a.bang ? " (clean)" : "") +
                                  " (sandbox has no game)"};
    }, {.help = "build the game (sample)"});
    registry_.add("DebugStart", [](const CommandArgs&) {
        return CommandResult{false, "E9001: DebugStart: sandbox has no debugger"};
    }, {.help = "start debugger (sample)"});
}

void Editor::add_mappings() {
    for (char c : std::string("hjkl")) {
        auto fn = [this, c](int count) { return wincmd(std::string(1, c), count); };
        input_.map(Mode::normal, std::string("<C-") + c + ">", fn,
                   std::string(c == 'h' ? "focus the window to the left" : c == 'j' ? "focus the window below"
                               : c == 'k' ? "focus the window above" : "focus the window to the right"));
    }
    // Every <C-w> key is ours, known or not, so none falls through to Neovim and moves
    // its hidden windows. <C-w><C-x> does what <C-w>x does, as in Vim.
    const std::string known = "hjklwWtbpsvncqoxHJKL=<>+-_|";
    auto describe = [](char c) -> const char* {
        switch (c) {
            case 'h': return "focus the window to the left";
            case 'j': return "focus the window below";
            case 'k': return "focus the window above";
            case 'l': return "focus the window to the right";
            case 'w': return "next window (N: window N)";
            case 'W': return "previous window (N: window N)";
            case 't': return "top-left window";
            case 'b': return "bottom-right window";
            case 'p': return "last used window";
            case 's': return "split: new window below";
            case 'v': return "split: new window to the right";
            case 'n': return "new empty window";
            case 'c': return "close the window";
            case 'q': return "quit the window";
            case 'o': return "only this window (and the explorer)";
            case 'x': return "swap with the next window";
            case 'H': return "move the window to the far left";
            case 'J': return "move the window to the bottom";
            case 'K': return "move the window to the top";
            case 'L': return "move the window to the far right";
            case '=': return "make all windows the same size";
            case '<': return "narrower by N columns";
            case '>': return "wider by N columns";
            case '+': return "taller by N rows";
            case '-': return "shorter by N rows";
            case '_': return "maximize the height (N: set it)";
            case '|': return "maximize the width (N: set it)";
            default: return "";
        }
    };
    for (char32_t c = 0x21; c < 0x7F; ++c) {
        const char ch = static_cast<char>(c);
        const std::string lhs = "<C-w>" + key_notation({c});
        auto fn = [this, ch](int count) { return wincmd(std::string(1, ch), count); };
        if (known.find(ch) != std::string::npos) input_.map(Mode::normal, lhs, fn, describe(ch));
        else input_.map(Mode::normal, lhs, fn, "");
        if (ch >= 'a' && ch <= 'z')
            input_.map(Mode::normal, "<C-w>" + key_notation({c, mod_ctrl}), fn, "");
    }
    auto nothing = [](int) { return CommandResult{}; };
    input_.map(Mode::normal, "<C-w>", nothing, "");          // timed out: nothing
    input_.map(Mode::normal, "<C-w><Esc>", nothing, "");
    input_.map(Mode::normal, "<C-w><Space>", nothing, "");
    for (const char* k : {"<C-w><Left>", "<C-w><Down>", "<C-w><Up>", "<C-w><Right>"}) {
        const char c = std::string_view(k) == "<C-w><Left>" ? 'h' : std::string_view(k) == "<C-w><Down>" ? 'j'
                     : std::string_view(k) == "<C-w><Up>" ? 'k' : 'l';
        input_.map(Mode::normal, k, [this, c](int count) { return wincmd(std::string(1, c), count); }, "");
    }
}

bool Editor::is_explorer(WindowId id) const {
    const auto it = panes_.find(id);
    return it != panes_.end() && it->second.kind == PaneKind::explorer;
}

CommandResult Editor::explore(std::string dir, bool take_focus) {
    namespace fs = std::filesystem;
    if (!dir.empty() || !files_) {
        std::error_code ec;
        fs::path root = dir.empty() ? fs::current_path(ec) : fs::absolute(dir, ec);
        if (ec || !fs::is_directory(root, ec)) return {false, "E344: Can't find directory \"" + dir + "\""};
        files_ = std::make_unique<FileTree>(root.lexically_normal());
    }
    for (const auto& [id, pane] : panes_)
        if (pane.kind == PaneKind::explorer) return take_focus ? focus(id) : CommandResult{};
    const WindowId id = tree_.pin_left(30);  // full height at the left; splits never move it
    panes_[id] = {PaneKind::explorer, {}, {}};
    layout_ = tree_.layout(grid_);
    return take_focus ? focus(id) : CommandResult{};
}

CommandResult Editor::toggle_explorer() {
    if (is_explorer(focused_)) return close();
    return explore();
}

CommandResult Editor::open_file(const std::filesystem::path& path) {
    WindowId target = buffers_.contains(last_text_) ? last_text_
                    : buffers_.empty()              ? kNoWindow
                                                    : buffers_.begin()->first;
    if (target == kNoWindow) {
        // No text window: a new one opens right of the explorer.
        if (!session_) return {false, "No text backend"};
        std::shared_ptr<TextBuffer> view;
        try {
            view = session_->create_view();
        } catch (const std::exception& e) { return {false, e.what()}; }
        target = tree_.split_root(SplitAxis::vertical);
        buffers_[target] = view;
        relayout();
    }
    if (auto r = focus(target); !r.ok) return r;
    return current_text()->edit(path.string());
}

CommandResult Editor::showcase() {
    const WindowId from = work_window();
    const WindowId id = from == kNoWindow ? tree_.split_root(SplitAxis::vertical)
                                          : tree_.split(from, SplitAxis::vertical);
    if (id == kNoWindow) return {false, "E36: Not enough room"};
    panes_[id] = {PaneKind::showcase, {}, {}};
    layout_ = tree_.layout(grid_);
    return focus(id);
}

// Keys for the focused explorer or showcase, in Normal mode with no host sequence
// pending; anything they don't take goes on to ModalInput (`:`, <C-w>, <leader>...).
bool Editor::pane_key(const KeyEvent& key) {
    const auto it = panes_.find(focused_);
    if (it == panes_.end() || input_.mode() != Mode::normal || input_.console_open() ||
        !input_.pending_keys().empty())
        return false;
    Pane& pane = it->second;
    if (pane.kind == PaneKind::showcase) return showcase_key(pane.showcase, key, pane.showcase_layout);
    if (!files_) return false;
    const TreeView& tree = files_->view();
    if (key.mods == mod_none && key.key == U'R' && !tree.pending_z && !tree.searching) {
        files_->refresh();
        return true;
    }
    const bool was_searching = tree.searching;
    const auto r = files_->key(key);
    if (tree.searching) input_.echo("/" + tree.search);  // the pattern as it is typed
    else if (r.not_found) input_.echo("E486: Pattern not found: " + tree.search, false);
    else if (was_searching) input_.echo("");
    if (r.opened) show_result(open_file(*r.opened));
    return r.handled;
}

// The explorer marks the file of the last text window active and unsaved files [+].
void Editor::sync_explorer() {
    if (!files_) return;
    for (auto& item : files_->view().items) item.dirty = false;
    for (const auto& [id, view] : buffers_)
        if (view->state().modified && !view->state().path.empty())
            files_->set_dirty(std::filesystem::path(view->state().path).lexically_normal(), true);
    if (const auto it = buffers_.find(last_text_); it != buffers_.end() && !it->second->state().path.empty())
        files_->view().active = files_->find(std::filesystem::path(it->second->state().path).lexically_normal());
}

void Editor::draw_panes(Canvas& canvas, const std::vector<WindowView>& views) {
    const bool overlay = input_.console_open() || input_.host_command_active() || help_.open;
    for (const auto& view : views) {
        const auto it = panes_.find(view.id);
        if (it == panes_.end()) continue;
        Pane& pane = it->second;
        const bool focused = view.id == focused_ && !overlay;
        if (pane.kind == PaneKind::showcase) {
            pane.showcase_layout = layout_showcase(pane.showcase, view.px, canvas.theme(), canvas.metrics());
            pane.showcase.scroll_rows = pane.showcase_layout.scroll_rows;
            draw_showcase(canvas, pane.showcase_layout);
        } else if (files_) {
            sync_explorer();
            canvas.fill(view.px, Token::chrome);  // a side panel
            files_->view().focused = focused;
            const auto L = layout_tree_view(files_->view(), view.px, canvas.theme(), canvas.metrics());
            files_->view().scroll = L.scroll;
            draw_tree_view(canvas, L);
        }
    }
}

void Editor::init_menu() {
    bar_ = MenuBar{};
    bar_.name = "vim-korin";
#ifdef NDEBUG
    bar_.tagline = "sandbox · vulkan · release";
#else
    bar_.tagline = "sandbox · vulkan · debug";
#endif
    bar_.add("Edit", {.label = "Split window", .command = "split", .keys = "<C-w>s"});
    bar_.add("Edit", {.label = "Split vertically", .command = "vsplit", .keys = "<C-w>v"});
    bar_.add_separator("Edit");
    bar_.add("Edit", {.label = "Close window", .command = "close", .keys = "<C-w>c"});
    bar_.add("Edit", {.label = "Only this window", .command = "only", .keys = "<C-w>o"});
    bar_.add_separator("Edit");
    bar_.add("Edit", {.label = "Quit", .command = "qall", .keys = ":qa"});
    bar_.add("Files", {.label = "Explorer", .command = "Explore", .keys = "<leader>e"});
    bar_.add("Files", {.label = "Reload config", .command = "ReloadConfig"});
    bar_.add("Showcase", {.label = "Components", .command = "Showcase"});
    bar_.add("Build", {.label = "Build game", .command = "BuildGame", .keys = "<leader>b"});
    bar_.add("Build", {.label = "Clean build", .command = "BuildGame!", .keys = "<leader>B"});
    bar_.add_separator("Build");
    bar_.add("Build", {.label = "Start debugger", .command = "DebugStart", .keys = "<leader>d"});
    bar_.add("Help", {.label = "Which key", .command = "WhichKey", .keys = "<leader>?"});
    bar_.add("Help", {.label = "Keymaps", .command = "Keymaps"});
    bar_.add("Help", {.label = "Command list", .command = "help", .keys = ":help"});
    sync_menu_bar(bar_, registry_);
}

void Editor::update_menu() {
    bar_.current = menu_bar_find(bar_, "Edit");
    if (help_.open) bar_.current = menu_bar_find(bar_, "Help");
    else if (const auto p = panes_.find(focused_); p != panes_.end())
        bar_.current = menu_bar_find(bar_, p->second.kind == PaneKind::explorer ? "Files" : "Showcase");
    if (menu_state_.open >= static_cast<int>(bar_.menus.size())) menu_bar_close(menu_state_);
    sync_menu_bar(bar_, registry_);
}

void Editor::build_frame(Canvas& canvas, int width, int height) {
    const auto& theme = canvas.theme();
    const auto& m = canvas.metrics();
    update_menu();
    const int cmd_h = command_line_height(m), status_h = status_line_height(theme, m);
    const int menu_h = std::min(height, menu_bar_height(theme, m));
    menu_layout_ = layout_menu_bar(bar_, menu_state_, {0, 0, width, menu_h},
                                   {0, 0, width, height}, theme, m);
    draw_menu_bar(canvas, menu_layout_);
    const Rect area{0, menu_h, width, std::max(0, height - menu_h - status_h - cmd_h)};
    area_ = area;
    cell_w_ = m.cell_w();
    cell_h_ = m.cell_h();
    grid_ = grid_for(area, m);
    layout_ = tree_.layout(grid_);
    const auto views = draw_split_view(canvas, layout_, grid_, area);
    for (const auto& view : views) {
        const auto it = buffers_.find(view.id);
        if (it == buffers_.end()) continue;
        if (session_ && session_->alive()) show_result(it->second->resize(view.cells.cols, view.cells.rows));
        const bool focused = view.id == focused_ && !input_.console_open() &&
                             !input_.host_command_active() && !help_.open;
        draw_text_view(canvas, it->second->state(), view.px, focused,
                       blink_.visible(theme, input_.mode(), focused, now_));
    }
    draw_panes(canvas, views);
    if (!input_.console_open()) draw_focus_outline(canvas, views, focused_);
    StatusLine status;
    status.mode = input_.mode();
    const auto text = current_text();
    status.name = text && !text->state().path.empty() ?
                  std::filesystem::path(text->state().path).filename().string() : "[No Name]";
    status.dirty = text && text->state().modified;
    if (text) status.fields = {std::to_string(text->state().line) + ":" +
                              std::to_string(text->state().column)};
    if (const auto p = panes_.find(focused_); p != panes_.end()) {
        if (p->second.kind == PaneKind::explorer && files_) {
            status.name = "[explorer] " + files_->root().filename().string() + "/";
            status.fields = {std::to_string(files_->view().items.size()) + " items"};
        } else {
            status.name = "[showcase]";
            status.fields = {std::to_string(showcase_implemented_count()) + " of " +
                             std::to_string(showcase_catalog().size()) + " components"};
        }
    }
    const Rect status_rect{0, area.bottom(), width, status_h};
    draw_status_line(canvas, layout_status_line(status, status_rect, theme, m));
    auto command = command_line_view(input_);
    if (session_ && session_->prompt().visible && !input_.host_command_active() && !input_.console_open()) {
        const auto& prompt = session_->prompt();
        command.mode = Mode::command;
        command.text = prompt.prefix + prompt.text;
        command.cursor = codepoint_count(prompt.prefix + prompt.text.substr(0, static_cast<std::size_t>(prompt.cursor)));
    }
    const Rect command_rect{0, status_rect.bottom(), width, cmd_h};
    draw_command_line(canvas, layout_command_line(command, command_rect, theme, m));
    if (session_ && session_->popup().visible && !input_.console_open()) {
        const auto& popup = session_->popup();
        const auto it = std::find_if(views.begin(), views.end(), [&](const WindowView& v) { return v.id == focused_; });
        if (it != views.end()) {
            const int rows = std::min(static_cast<int>(popup.entries.size()), it->cells.rows);
            const int first = std::max(0, popup.selected - rows + 1);
            const int y0 = it->px.y + std::clamp(popup.row + 1, 0, std::max(0, it->cells.rows - rows)) * m.cell_h();
            for (int row = 0; row < rows; ++row) {
                const int index = first + row;
                if (index >= static_cast<int>(popup.entries.size())) break;
                const Rect rect{it->px.x, y0 + row * m.cell_h(), it->px.w, m.cell_h()};
                canvas.fill(rect, index == popup.selected ? Token::line : Token::chrome);
                canvas.text(rect.x, rect.y, rect.h, FontRole::grid, Token::text,
                            ellipsize((index == popup.selected ? "> " : "  ") + popup.entries[static_cast<std::size_t>(index)],
                                      it->cells.cols));
            }
        }
    }
    if (input_.console_open())
        draw_console(canvas, layout_console(input_.console_log(), input_.console_input(),
                                            {0, 0, width, height}, theme, m));
    if (help_.open) {
        help_layout_ = layout_key_help(help_, {0, 0, width, height}, theme, m);
        help_.scroll = help_layout_.scroll;
        draw_key_help(canvas, help_layout_);
    }
    if (wk_.open) {
        Rect anchor{0, menu_h, width, area.h};
        for (const auto& v : views)
            if (v.id == focused_) anchor = v.px;
        wk_layout_ = layout_which_key(wk_, anchor, {0, 0, width, height}, theme, m);
        draw_which_key(canvas, wk_layout_);
    } else {
        wk_layout_ = {};
    }
    draw_menu_popup(canvas, menu_layout_);
}

}
