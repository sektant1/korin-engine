#include "editor.hpp"
#include "vimkorin/command_line.hpp"
#include "vimkorin/console.hpp"
#include "vimkorin/focus.hpp"
#include "vimkorin/key_notation.hpp"
#include "vimkorin/split_view.hpp"
#include "vimkorin/status_line.hpp"
#include "vimkorin/tree_view.hpp"

#include <algorithm>
#include <filesystem>
#include <set>

namespace vimkorin {

Editor::Editor(std::string config, std::string file, neovim::SessionOptions options)
    : config_(std::move(config)) {
    layout_ = tree_.layout(grid_);
    add_commands();
    add_mappings();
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
    lua_ = std::make_unique<lua::Runtime>(input_);
    if (!config_.empty()) show_result(lua_->load_config(config_));
    map_key_help();
}

// <leader>? with the leader the config chose; mapped again after every config load.
void Editor::map_key_help() {
    if (!help_lhs_.empty()) {
        input_.unmap(Mode::normal, help_lhs_ + "?");
        input_.unmap(Mode::normal, help_lhs_ + "e");
    }
    help_lhs_ = key_notation({input_.options().leader});
    input_.map(Mode::normal, help_lhs_ + "?", [this](int) { open_key_help(); return CommandResult{}; },
               "show all keymaps");
    input_.map(Mode::normal, help_lhs_ + "e", [this](int) { return toggle_explorer(); },
               "toggle the file explorer");
}

void Editor::open_key_help() {
    auto extra = modal_input_builtin_keys();
    for (const auto& [keys, desc] : std::initializer_list<std::pair<const char*, const char*>>{
             {"j k", "explorer: move"}, {"gg G", "explorer: first, last"},
             {"l h", "explorer: open, close folder"}, {"<CR>", "explorer: open file or folder"},
             {"R", "explorer: read the disk again"}, {"j k", "showcase: scroll"}})
        extra.push_back({"n", keys, desc});
    help_.entries = key_help_entries(input_, std::move(extra));
    help_.scroll = 0;
    help_.pending_g = false;
    help_.open = true;
}

void Editor::key(const KeyEvent& key, std::int64_t now) {
    tick(now);
    if (key_help_key(help_, key, help_layout_)) return;  // the popup is modal
    if (pane_key(key)) {
        tick(now);
        return;
    }
    input_.handle(key, now);
    if (reload_pending_) { reload_pending_ = false; load_config(); }
    tick(now);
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
    focused_ = id;
    if (buffers_.contains(id)) last_text_ = id;
    input_.set_text_buffer(current_text().get());
    update_cursor(now_);
    return {};
}

CommandResult Editor::split(SplitAxis axis, std::string_view path) {
    const auto previous = focused_;
    std::shared_ptr<TextBuffer> view;
    try {
        if (session_) view = current_text() ? session_->split_view(*current_text())
                                            : session_->create_view();
    } catch (const std::exception& e) { return {false, e.what()}; }
    const auto id = tree_.split(focused_, axis);
    if (id == kNoWindow) {
        if (view) session_->close(*view, true);
        return {false, "E36: Not enough room"};
    }
    if (view) buffers_[id] = view;
    layout_ = tree_.layout(grid_);
    auto result = focus(id);
    if (result.ok && view && !path.empty()) result = view->edit(path);
    if (!result.ok) {
        if (view) session_->close(*view, true);
        buffers_.erase(id);
        tree_.close(id);
        layout_ = tree_.layout(grid_);
        focus(previous);
    }
    return result;
}

CommandResult Editor::close(bool force) {
    if (tree_.window_count() == 1) return {false, "E444: Cannot close last window"};
    if (auto text = current_text(); text && session_) {
        const auto result = session_->close(*text, force);
        if (!result.ok) return result;
    }
    const auto order = tree_.windows();
    const auto it = std::find(order.begin(), order.end(), focused_);
    const auto next = it + 1 == order.end() ? *(it - 1) : *(it + 1);
    input_.set_text_buffer(nullptr);
    buffers_.erase(focused_);
    panes_.erase(focused_);
    tree_.close(focused_);
    layout_ = tree_.layout(grid_);
    return focus(next);
}

CommandResult Editor::only(bool force) {
    const auto text = current_text();
    if (!force) {
        for (const auto& [id, view] : buffers_)
            if (id != focused_ && view->state().modified &&
                (!text || view->state().document != text->state().document))
                return {false, "E37: No write since last change"};
    }
    for (const auto id : tree_.windows()) {
        if (id == focused_) continue;
        if (auto it = buffers_.find(id); it != buffers_.end() && session_) {
            auto result = session_->close(*it->second, true);
            if (!result.ok) return result;
            buffers_.erase(it);
        }
        panes_.erase(id);
        tree_.close(id);
    }
    layout_ = tree_.layout(grid_);
    return focus(focused_);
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

CommandResult Editor::wincmd(std::string_view arg, int count) {
    if (arg.size() != 1) return {false, "E471: Argument required"};
    auto move = [&](Direction direction) {
        auto target = focused_;
        for (int i = 0; i < std::max(1, count); ++i)
            target = focus_neighbor(layout_, target, direction);
        return focus(target);
    };
    switch (arg[0]) {
        case 'h': return move(Direction::left);
        case 'j': return move(Direction::down);
        case 'k': return move(Direction::up);
        case 'l': return move(Direction::right);
        case 's': return split(SplitAxis::horizontal);
        case 'v': return split(SplitAxis::vertical);
        case 'c': return close();
        case 'o': return only();
        default: return {false, "E474: Invalid argument"};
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
        return tree_.window_count() == 1 ? request_quit(a.bang) : close(a.bang);
    }, {.min_abbrev = 1, .help = "close window or quit"});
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
    registry_.add("ReloadConfig", [this](const CommandArgs&) {
        reload_pending_ = true; return CommandResult{};
    }, {.help = "reload host Lua config"});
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
        input_.map(Mode::normal, std::string("<C-") + c + ">", fn, "focus window");
        input_.map(Mode::normal, std::string("<C-w>") + c, fn, "focus window");
    }
    for (char c : std::string("svco"))
        input_.map(Mode::normal, std::string("<C-w>") + c,
                   [this, c](int count) { return wincmd(std::string(1, c), count); }, "window command");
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
    const WindowId id = tree_.split_root(SplitAxis::vertical, 30);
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
        // Every text window was closed: the explorer moves left, a text window takes its place.
        if (!session_) return {false, "No text backend"};
        const WindowId explorer = focused_;
        const WindowId side = tree_.split(explorer, SplitAxis::vertical, 30);
        if (side == kNoWindow) return {false, "E36: Not enough room"};
        panes_[side] = panes_[explorer];
        panes_.erase(explorer);
        try {
            buffers_[explorer] = session_->create_view();
        } catch (const std::exception& e) { return {false, e.what()}; }
        layout_ = tree_.layout(grid_);
        target = explorer;
    }
    if (auto r = focus(target); !r.ok) return r;
    return current_text()->edit(path.string());
}

CommandResult Editor::showcase() {
    const WindowId id = tree_.split(focused_, SplitAxis::vertical);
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
    if (key.mods == mod_none && key.key == U'R') {
        files_->refresh();
        return true;
    }
    const auto r = files_->key(key);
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

void Editor::build_frame(Canvas& canvas, int width, int height) {
    const auto& theme = canvas.theme();
    const auto& m = canvas.metrics();
    const int cmd_h = command_line_height(m), status_h = status_line_height(theme, m);
    const Rect area{0, 0, width, std::max(0, height - status_h - cmd_h)};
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
}

}
