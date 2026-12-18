#include "korin/ui/workspace.h"

#include "korin/ui/command_line.h"
#include "korin/ui/console.h"
#include "korin/ui/focus.h"
#include "korin/ui/key_notation.h"
#include "korin/ui/tree_view.h"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <set>
#include <sstream>

#include "exceptions.h"

namespace kr::ui {

namespace {

std::string_view trim(std::string_view s) {
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.front()))) {
        s.remove_prefix(1);
    }
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back()))) {
        s.remove_suffix(1);
    }
    return s;
}

bool same_ci(std::string_view a, std::string_view b) {
    return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(), [](char x, char y) {
               return std::tolower(static_cast<unsigned char>(x)) ==
                      std::tolower(static_cast<unsigned char>(y));
           });
}

std::vector<HelpKey> explorer_help() {
    return {{"j k", "down / up"},
            {"gg G", "first / last item"},
            {"l h", "open / close the folder"},
            {"<CR>", "open the file or folder"},
            {"R", "reload from disk"},
            {"-", "parent folder"},
            {"za", "open / close the folder"},
            {"zM zR", "close / open every folder"},
            {"/", "search names"},
            {"n N", "next / previous match"}};
}

// Names for the key groups the which-key popup shows.
WhichKeyGroups which_key_groups(char32_t leader) {
    WhichKeyGroups g;
    g[{KeyEvent{U'w', mod_ctrl}}] = "windows";
    g[{KeyEvent{leader}}] = "leader";
    g[{KeyEvent{U'g'}}] = "go";
    g[{KeyEvent{U'z'}}] = "folds";
    return g;
}

} // namespace

// The file explorer: the Workspace's FileTree in the window pinned at the left.
class Workspace::Explorer final : public Buffer {
  public:
    explicit Explorer(Workspace& ws) : ws_(ws) {}

    std::string title() const override { return "explorer"; }

    std::string menu() const override { return "Files"; }

    std::vector<HelpKey> help() const override { return explorer_help(); }

    StatusLine status() const override {
        StatusLine s;
        s.name = "[explorer] " + ws_.files_->root().filename().string() + "/";
        s.fields = {std::to_string(ws_.files_->view().items.size()) + " items"};
        return s;
    }

    bool key(const KeyEvent& key) override {
        FileTree& files = *ws_.files_;
        const TreeView& tree = files.view();
        if (key.mods == mod_none && key.key == U'R' && !tree.pending_z && !tree.searching) {
            files.refresh();
            return true;
        }
        const bool was_searching = tree.searching;
        const auto r = files.key(key);
        if (tree.searching) {
            ws_.input_.echo("/" + tree.search); // the pattern as it is typed
        } else if (r.not_found) {
            ws_.input_.echo("E486: Pattern not found: " + tree.search, false);
        } else if (was_searching) {
            ws_.input_.echo("");
        }
        if (r.opened) {
            ws_.show_result(ws_.open_resource(*r.opened));
        }
        return r.handled;
    }

    void draw(Canvas& canvas, Rect px, bool focused) override {
        ws_.sync_explorer();
        canvas.fill(px, Token::chrome); // a side panel
        FileTree& files = *ws_.files_;
        files.view().focused = focused;
        const auto L = layout_tree_view(files.view(), px, canvas.theme(), canvas.metrics());
        files.view().scroll = L.scroll;
        draw_tree_view(canvas, L);
        if (files.view().items.empty()) { // say so instead of an empty panel
            const auto& m = canvas.metrics();
            const int x = px.x + m.cell_w() * 2;
            canvas.text(x, px.y, m.cell_h(), FontRole::grid, Token::muted, "(empty folder)");
            canvas.text(
                x, px.y + m.cell_h(), m.cell_h(), FontRole::small, Token::muted, "- parent · R refresh");
        }
    }

  private:
    Workspace& ws_;
};

Workspace::Workspace(WorkspaceOptions options)
    : options_(std::move(options)), input_(registry_, options_.input) {
    layout_ = tree_.layout(grid_);
    pages_.push_back(Page{"Editor"});
    add_commands();
    add_mappings();
    init_menu();
    map_key_help();
    add_settings();
}

Workspace::~Workspace() = default;

void Workspace::attach_text(std::unique_ptr<TextBackend> backend) {
    discard_hidden();
    for (auto& [id, view] : texts_) {
        if (text_) {
            text_->close(*view, true);
        }
    }
    texts_.clear();
    input_.set_text_buffer(nullptr);
    text_ = std::move(backend);
    if (!text_) {
        return;
    }
    if (tree_.contains(focused_) && !buffers_.contains(focused_)) {
        texts_[focused_] = text_->create_view();
        last_text_ = focused_;
        input_.set_text_buffer(current_text().get());
    }
    for (const auto* option : {"number", "relativenumber"}) { // settings made before the backend
        if (const auto* e = settings_.find(std::string("Text.") + option); e && settings_.changed(*e)) {
            set_text_option(option, std::get<bool>(settings_.value(*e)));
        }
    }
}

void Workspace::set_config_loader(std::function<CommandResult()> loader) {
    config_loader_ = std::move(loader);
}

CommandResult Workspace::reload_config() {
    CommandResult result;
    if (config_loader_) {
        result = config_loader_();
    }
    show_result(result);
    sync_menu_bar(bar_, registry_);
    map_key_help();
    if (finder_mode_) {
        map_finder();
    }
    return result;
}

std::shared_ptr<TextBuffer> Workspace::current_text() const {
    return buffer(focused_) ? nullptr : text(focused_);
}

std::shared_ptr<TextBuffer> Workspace::text(WindowId id) const {
    const auto it = texts_.find(id);
    return it == texts_.end() ? nullptr : it->second;
}

Buffer* Workspace::buffer(WindowId id) const {
    if (is_explorer(id) && sidebar_index_) {
        return sidebar_[sidebar_index_ - 1].get();
    }
    const auto it = buffers_.find(id);
    return it == buffers_.end() ? nullptr : it->second.get();
}

void Workspace::show_result(const CommandResult& result) {
    if (!result.ok || !result.message.empty()) {
        input_.echo(result.message, result.ok);
    }
}

// A key or command may have asked for a config reload: it runs once the key is done,
// never from inside the config's own callback.
void Workspace::after_input() {
    if (!reload_pending_) {
        return;
    }
    reload_pending_ = false;
    reload_config();
}

// <leader>? with the leader the config chose; mapped again after every config load.
void Workspace::map_key_help() {
    if (!help_lhs_.empty()) {
        input_.unmap(Mode::normal, help_lhs_ + "?");
        input_.unmap(Mode::normal, help_lhs_ + "e");
    }
    help_lhs_ = key_notation({input_.options().leader});
    input_.map(
        Mode::normal,
        help_lhs_ + "?",
        [this](int) {
            open_which_key({KeyEvent{input_.options().leader}});
            return CommandResult{};
        },
        "show the keys after the leader");
    input_.map(
        Mode::normal, help_lhs_ + "e", [this](int) { return toggle_explorer(); }, "toggle the file explorer");
}

void Workspace::open_key_help() {
    auto extra = modal_input_builtin_keys();
    std::vector<std::pair<std::string, std::vector<HelpKey>>> groups{{"explorer", explorer_help()}};
    for (const auto& tab : sidebar_) {
        groups.emplace_back(tab->title(), tab->help());
    }
    for (const auto& [id, buffer] : buffers_) {
        const auto title = buffer->title();
        if (std::none_of(groups.begin(), groups.end(), [&](const auto& g) { return g.first == title; })) {
            groups.emplace_back(title, buffer->help());
        }
    }
    for (const auto& [title, keys] : groups) {
        for (const auto& k : keys) {
            extra.push_back({"n", k.keys, title + ": " + k.desc});
        }
    }
    help_.entries = key_help_entries(input_, std::move(extra));
    // The catch-all <C-w> keys (unknown ones, <C-w><C-x> twins) have no description.
    std::erase_if(help_.entries, [](const KeyHelpEntry& e) {
        return e.keys.starts_with("<C-w>") && e.desc == "<function>";
    });
    help_.scroll = 0;
    help_.pending_g = false;
    help_.open = true;
}

void Workspace::open_which_key(std::vector<KeyEvent> prefix, int count) {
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
    wk_.prefix_text =
        (count > 0 ? std::to_string(count) : std::string()) +
        (prefix.size() == 1 && prefix[0].key == U' ' && prefix[0].mods == mod_none ? std::string("Space")
                                                                                   : keys_notation(prefix));
    if (const Buffer* b = buffer(focused_)) {
        wk_.title = b->title();
    } else if (const auto t = current_text(); t && !t->state().path.empty()) {
        wk_.title = std::filesystem::path(t->state().path).filename().string();
    } else {
        wk_.title = "[No Name]";
    }
    wk_.prefix = std::move(prefix);
}

// While open the popup is modal: <Esc> closes it, <BS> goes up a level, a group key
// goes down one and any other key runs its mapping (or closes the popup).
bool Workspace::which_key_key(const KeyEvent& key, std::int64_t now) {
    if (!wk_.open) {
        return false;
    }
    if (key.mods == mod_none && key.key == key::escape) {
        wk_.open = false;
        return true;
    }
    if (key.mods == mod_none && key.key == key::backspace) {
        auto up = wk_.prefix;
        up.pop_back();
        if (up.empty()) {
            wk_.open = false;
        } else {
            open_which_key(std::move(up), wk_count_);
        }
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
    if (!map || (!map->find(seq) && !map->has_longer(seq))) {
        return true; // nothing there
    }
    // Typed again, count first; a sequence that is also a prefix resolves at once.
    for (char c : wk_count_ > 0 ? std::to_string(wk_count_) : std::string()) {
        input_.handle(KeyEvent{static_cast<char32_t>(c)}, now);
    }
    for (const auto& k : seq) {
        input_.handle(k, now);
    }
    if (!input_.pending_sequence().empty()) {
        input_.tick(input_.next_deadline());
    }
    after_input();
    return true;
}

std::int64_t Workspace::which_key_deadline() const {
    if (wk_.open || help_.open || input_.mode() != Mode::normal || input_.console_open() ||
        input_.pending_sequence().empty() || menu_state_.is_open()) {
        return -1;
    }
    return input_.pending_since() + kWhichKeyDelayMs;
}

// Keys for the focused Buffer, in Normal mode with no host sequence pending; anything
// it doesn't take goes on to ModalInput (`:`, <C-w>, <leader>...).
bool Workspace::buffer_key(const KeyEvent& key) {
    Buffer* b = buffer(focused_);
    if (!b || input_.mode() != Mode::normal || input_.console_open() || !input_.pending_keys().empty()) {
        return false;
    }
    return b->key(key);
}

// A key a passthrough buffer left alone that no mapping or built-in Normal key wants.
bool Workspace::accepts_unmapped_keys() const {
    const Buffer* b = buffer(focused_);
    return b && b->passthrough() && input_.mode() == Mode::normal && !input_.console_open() &&
           !input_.host_command_active() && input_.pending_keys().empty() && !help_.open && !wk_.open &&
           !menu_state_.is_open() && !finder_open();
}

bool Workspace::passes_through(const KeyEvent& key) const {
    if (!accepts_unmapped_keys()) {
        return false;
    }
    if (key.mods == mod_none && (key.key == U':' || key.key == U'`' || key.key == U'~')) {
        return false;
    }
    const auto* map = input_.keymap(Mode::normal);
    const std::vector<KeyEvent> seq{key};
    return !map || (!map->find(seq) && !map->has_longer(seq));
}

bool Workspace::key(const KeyEvent& key, std::int64_t now) {
    tick(now);
    if (clipboard_key(key)) {
        after_input();
        return true;
    }
    if (finder_open()) {
        finder_key(key);
        after_input();
        return true;
    }
    const bool sidebar_focus = !finder_mode_ && is_explorer(focused_) && !sidebar_.empty();
    const bool reverse = finder_mode_ && key.mods == (mod_ctrl | mod_shift);
    if (key.key == key::tab && (key.mods == mod_ctrl || reverse) && (pages_.size() > 1 || sidebar_focus) &&
        input_.mode() == Mode::normal && !input_.console_open() && !input_.host_command_active() &&
        !menu_state_.is_open() && !help_.open && input_.pending_keys().empty()) {
        if (sidebar_focus) {
            show_result(
                select_sidebar(sidebar_at((sidebar_slot(sidebar_index_) + 1) % (sidebar_.size() + 1))));
        } else {
            show_result(
                show_workspace_tab(pages_[(page_ + (reverse ? pages_.size() - 1 : 1)) % pages_.size()].name));
        }
        return true;
    }
    if (which_key_key(key, now)) {
        tick(now);
        return true;
    }
    const bool menu_keys =
        menu_state_.is_open() || (input_.mode() == Mode::normal && !input_.console_open() &&
                                  !input_.host_command_active() && !help_.open);
    if (menu_keys) {
        const auto action = menu_bar_key(bar_, menu_state_, key);
        if (action.consumed) {
            if (!action.command.empty()) {
                run_command(action.command);
            }
            tick(now);
            return true;
        }
    }
    if (key_help_key(help_, key, help_layout_)) {
        return true; // the popup is modal
    }
    if (buffer_key(key)) {
        tick(now);
        return true;
    }
    if (passes_through(key)) {
        return false;
    }
    input_.handle(key, now);
    after_input();
    tick(now);
    return true;
}

bool Workspace::mouse(const MouseEvent& ev, std::int64_t now) {
    // Motion without a drag only changes the menu bar's hover: it neither polls the text
    // backend nor asks the host for a frame unless that changes.
    if (ev.kind == MouseEvent::Kind::move && !drag_) {
        const auto before = menu_state_;
        const bool took = mouse_event(ev, now, false);
        mouse_changed_ = before.open != menu_state_.open || before.selected != menu_state_.selected ||
                         before.hover != menu_state_.hover;
        return took;
    }
    mouse_changed_ = true;
    return mouse_event(ev, now, true);
}

bool Workspace::mouse_event(const MouseEvent& ev, std::int64_t now, bool poll) {
    if (poll) {
        tick(now);
    }
    if (finder_open()) {
        finder_mouse(ev);
        after_input();
        return true;
    }
    if (finder_mode_ && ev.kind == MouseEvent::Kind::down && ev.button == MouseButton::left &&
        ev.x >= workspace_button_.x && ev.x < workspace_button_.right() && ev.y >= workspace_button_.y &&
        ev.y < workspace_button_.bottom()) {
        show_result(open_finder());
        return true;
    }
    if (!menu_state_.is_open() && (input_.mode() != Mode::normal || input_.console_open() ||
                                   input_.host_command_active() || help_.open)) {
        return true;
    }
    if (!drag_) {
        const auto action = menu_bar_mouse(bar_, menu_state_, menu_layout_, ev);
        if (action.consumed) {
            if (!action.command.empty()) {
                run_command(action.command);
            }
            if (poll) {
                tick(now);
            }
            return true;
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
        return ev.x >= area_.x && ev.y >= area_.y && col >= r.col && col < r.right() && row >= r.row &&
               row < r.bottom();
    };
    // The pointer over the focused passthrough buffer belongs to the host.
    const auto host_owns = [&] {
        const Buffer* b = buffer(focused_);
        const WindowRect* w = layout_.find(focused_);
        return !drag_ && b && b->passthrough() && w && in_cells(w->rect);
    };
    switch (ev.kind) {
    case MouseEvent::Kind::down:
        if (ev.button != MouseButton::left) {
            return !host_owns();
        }
        for (std::size_t i = 0; i < page_rects_.size(); ++i) {
            const auto r = page_rects_[i];
            if (ev.x >= r.x && ev.x < r.right() && ev.y >= r.y && ev.y < r.bottom()) {
                show_result(show_workspace_tab(pages_[i].name));
                return true;
            }
        }
        for (const auto& v : views_) {
            if (!is_explorer(v.id) || sidebar_.empty() || v.cells.rows < 2 || ev.x < v.px.x ||
                ev.x >= v.px.right() || ev.y < v.px.y || ev.y >= v.px.y + cell_h_) {
                continue;
            }
            const auto n = sidebar_.size() + 1;
            const auto index = (static_cast<std::size_t>(ev.x - v.px.x + 1) * n - 1) / v.px.w;
            show_result(select_sidebar(sidebar_at(index)));
            return true;
        }
        for (std::size_t i = 0; i < layout_.separators.size(); ++i) {
            const auto& sep = layout_.separators[i];
            if (!in_cells(sep.rect)) {
                continue;
            }
            drag_ = Drag{i, sep.axis, cell_at(sep.axis)};
            return true;
        }
        if (host_owns()) {
            return false;
        }
        for (const auto& w : layout_.windows) {
            if (in_cells(w.rect) && w.id != focused_) {
                show_result(focus(w.id));
                break;
            }
        }
        if (host_owns()) {
            return false;
        }
        if (auto* b = buffer(focused_)) {
            b->mouse(ev);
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
        } else if (host_owns()) {
            return false;
        }
        break;
    case MouseEvent::Kind::up:
        if (!drag_ && host_owns()) {
            return false;
        }
        drag_.reset();
        break;
    case MouseEvent::Kind::wheel:
        if (host_owns()) {
            return false;
        }
        if (auto* b = buffer(focused_)) {
            b->mouse(ev);
        }
        break;
    }
    if (poll) {
        tick(now);
    }
    return true;
}

void Workspace::run_command(std::string_view line) {
    input_.execute(line);
    after_input();
}

void Workspace::update_cursor(std::int64_t now) {
    const auto text = current_text();
    if (!text) {
        return;
    }
    if (last_cursor_ != text->state().cursor || last_mode_ != input_.mode() || last_focus_ != focused_) {
        blink_.reset(now);
        last_cursor_ = text->state().cursor;
        last_mode_ = input_.mode();
        last_focus_ = focused_;
    }
}

bool Workspace::tick(std::int64_t now) {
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
    if (finder_open() && scanning()) {
        changed |= scan_files();
    }
    if (text_ && text_->alive()) {
        detail::guarded(
            [&] {
                changed |= text_->poll();
                if (auto text = current_text()) {
                    input_.sync_text_mode(text->state().mode);
                }
                const auto& message = text_->message();
                if (!message.message.empty() && message.message != backend_message_) {
                    backend_message_ = message.message;
                    show_result(message);
                }
            },
            [&](const char* what) {
                input_.echo(what, false);
                input_.set_text_buffer(nullptr);
                changed = true;
            });
    }
    update_cursor(now);
    return changed;
}

std::int64_t Workspace::next_deadline(const Theme& theme, std::int64_t now) const {
    auto deadline = input_.next_deadline();
    auto include = [&](std::int64_t other) {
        if (other >= 0 && (deadline < 0 || other < deadline)) {
            deadline = other;
        }
    };
    include(blink_.next_deadline(theme, input_.mode(), !input_.console_open(), now));
    include(which_key_deadline());
    if (finder_open() && scanning()) {
        include(now + 1);
    }
    if (text_ && text_->alive()) {
        include(now + 16);
    }
    return deadline;
}

bool Workspace::cursor_visible(const Theme& theme, std::int64_t now) const {
    return blink_.visible(theme, input_.mode(), !input_.console_open(), now);
}

CommandResult Workspace::focus(WindowId id) {
    if (id == kNoWindow) {
        return {};
    }
    if (auto view = text(id); view && text_ && !buffer(id)) {
        auto result = text_->focus(*view);
        if (!result.ok) {
            return result;
        }
    }
    if (id != focused_ && tree_.contains(focused_)) {
        previous_ = focused_;
    }
    focused_ = id;
    if (texts_.contains(id)) {
        last_text_ = id;
    }
    input_.set_text_buffer(current_text().get());
    update_cursor(now_);
    return {};
}

WindowId Workspace::work_window() const {
    if (!is_explorer(focused_)) {
        return focused_;
    }
    if (tree_.contains(last_text_)) {
        return last_text_;
    }
    for (const WindowId id : tree_.windows()) {
        if (!is_explorer(id)) {
            return id;
        }
    }
    return kNoWindow;
}

std::size_t Workspace::main_window_count() const {
    std::size_t n = 0;
    for (const WindowId id : tree_.windows()) {
        n += is_explorer(id) ? 0 : 1;
    }
    return n;
}

WindowId Workspace::focus_after_close(WindowId closing) const {
    if (previous_ != closing && tree_.contains(previous_) && !is_explorer(previous_)) {
        return previous_;
    }
    // The nearest window in tree order that isn't the explorer, else whatever is left.
    const auto order = tree_.windows();
    const auto it = std::find(order.begin(), order.end(), closing);
    const auto at = static_cast<std::ptrdiff_t>(it - order.begin());
    for (std::ptrdiff_t d = 1; d < static_cast<std::ptrdiff_t>(order.size()); ++d) {
        for (const std::ptrdiff_t i : {at + d, at - d}) {
            if (i >= 0 && i < static_cast<std::ptrdiff_t>(order.size()) &&
                !is_explorer(order[static_cast<std::size_t>(i)])) {
                return order[static_cast<std::size_t>(i)];
            }
        }
    }
    for (const WindowId id : order) {
        if (id != closing) {
            return id;
        }
    }
    return kNoWindow;
}

// Drops what window `id` showed, after the tree closed it or before it does.
void Workspace::forget(WindowId id) {
    if (auto it = hidden_.find(id); it != hidden_.end()) {
        for (auto& t : it->second) {
            text_->close(*t, true);
        }
        hidden_.erase(it);
    }
    auto closed = [&](const Visit& v) { return v.page == "Editor" && v.window == id; };
    std::erase_if(back_, closed);
    std::erase_if(forward_, closed);
    texts_.erase(id);
    buffers_.erase(id);
    if (explorer_ == id) {
        explorer_ = kNoWindow;
    }
}

CommandResult Workspace::split(SplitAxis axis, std::string_view path) {
    if (page_) {
        if (auto result = show_workspace_tab("Editor"); !result.ok) {
            return result;
        }
    }
    const auto previous = focused_;
    const WindowId from = work_window();
    std::shared_ptr<TextBuffer> view;
    if (auto r = detail::guarded(
            [&] {
                if (text_) {
                    const auto source = text(from);
                    view = source ? text_->split_view(*source) : text_->create_view();
                }
                return CommandResult{};
            },
            [](const char* what) { return CommandResult{false, what}; });
        !r.ok) {
        return r;
    }
    // With no window but the explorer, the new one goes to its right.
    const auto id = from == kNoWindow ? tree_.split_root(SplitAxis::vertical) : tree_.split(from, axis);
    if (id == kNoWindow) {
        if (view) {
            text_->close(*view, true);
        }
        return {false, "E36: Not enough room"};
    }
    if (view) {
        texts_[id] = view;
    }
    relayout();
    auto result = focus(id);
    if (result.ok && view && !path.empty()) {
        result = view->edit(path);
    }
    if (!result.ok) {
        if (view) {
            text_->close(*view, true);
        }
        forget(id);
        tree_.close(id);
        relayout();
        focus(previous);
    }
    return result;
}

CommandResult Workspace::open(std::shared_ptr<Buffer> buffer, SplitAxis axis) {
    if (!buffer) {
        return {false, "E499: No buffer"};
    }
    const WindowId from = work_window();
    const WindowId id = from == kNoWindow ? tree_.split_root(SplitAxis::vertical) : tree_.split(from, axis);
    if (id == kNoWindow) {
        return {false, "E36: Not enough room"};
    }
    buffers_[id] = std::move(buffer);
    relayout();
    return focus(id);
}

CommandResult Workspace::close(bool force) {
    if (page_ && !is_explorer(focused_)) {
        return show_workspace_tab("Editor");
    }
    if (tree_.window_count() == 1 || (!is_explorer(focused_) && main_window_count() == 1)) {
        return {false, "E444: Cannot close last window"};
    }
    if (auto view = current_text(); view && text_) {
        if (!force && hidden_.contains(focused_)) {
            for (auto& t : hidden_.at(focused_)) {
                if (t->state().modified) {
                    return {false, "E37: Hidden document has unsaved changes"};
                }
            }
        }
        const auto result = text_->close(*view, force);
        if (!result.ok) {
            return result;
        }
    }
    const WindowId closing = focused_;
    const WindowId next = focus_after_close(closing);
    input_.set_text_buffer(nullptr);
    forget(closing);
    tree_.close(closing);
    if (previous_ == closing) {
        previous_ = kNoWindow;
    }
    relayout();
    focused_ = kNoWindow; // `closing` is gone: don't remember it as the previous window
    return focus(next);
}

CommandResult Workspace::only(bool force) {
    if (page_) {
        return show_workspace_tab("Editor");
    }
    // The explorer stays: from it, :only keeps the last text window too.
    const WindowId keep = work_window();
    const auto kept = [&](WindowId id) { return id == keep || is_explorer(id); };
    const auto kept_text = text(keep);
    if (!force && hidden_dirty(keep)) {
        return {false, "E37: Hidden document has unsaved changes"};
    }
    if (!force) {
        for (const auto& [id, view] : texts_) {
            if (!kept(id) && view->state().modified &&
                (!kept_text || view->state().document != kept_text->state().document)) {
                return {false, "E37: No write since last change"};
            }
        }
    }
    for (const auto id : tree_.windows()) {
        if (kept(id)) {
            continue;
        }
        if (auto view = text(id); view && text_) {
            auto result = text_->close(*view, true);
            if (!result.ok) {
                return result;
            }
        }
        forget(id);
        tree_.close(id);
    }
    if (!tree_.contains(previous_)) {
        previous_ = kNoWindow;
    }
    relayout();
    return focus(tree_.contains(focused_) ? focused_ : keep);
}

CommandResult Workspace::request_quit(bool force) {
    if (!force && hidden_dirty()) {
        return {false, "E37: Hidden document has unsaved changes"};
    }
    if (!force) {
        for (const auto& [id, view] : page_ ? pages_.front().texts : texts_) {
            if (view->state().modified) {
                CommandResult result{false, "E37: No write since last change"};
                show_result(result);
                return result;
            }
        }
    }
    quit_ = true;
    return {};
}

CommandResult Workspace::resize(SplitAxis axis, std::string_view arg) {
    arg = trim(arg);
    const auto have = [&] {
        const WindowRect* w = layout_.find(focused_);
        return w ? (axis == SplitAxis::vertical ? w->rect.cols : w->rect.rows) : 0;
    }();
    if (arg.empty()) { // :resize alone maximizes, as in Vim
        tree_.set_size(focused_, axis, 1 << 20, grid_);
        relayout();
        return {};
    }
    const bool relative = arg.front() == '+' || arg.front() == '-';
    const auto parsed = detail::parse_int<int>(arg);
    if (!parsed) {
        return {false, "E475: Invalid argument: " + std::string(arg)};
    }
    const int n = *parsed;
    tree_.resize(focused_, axis, relative ? n : n - have, grid_);
    relayout();
    return {};
}

CommandResult Workspace::wincmd(std::string_view arg, int count) {
    if (arg.empty()) {
        return {false, "E471: Argument required"};
    }
    const int n = std::max(1, count);
    auto go = [&](WindowId id) { return id == kNoWindow ? CommandResult{} : focus(id); };
    auto move = [&](Direction direction) {
        auto target = focused_;
        for (int i = 0; i < n; ++i) {
            target = focus_neighbor(layout_, target, direction);
        }
        return go(target);
    };
    auto sized = [&](SplitAxis axis, int delta) {
        tree_.resize(focused_, axis, delta, grid_);
        relayout();
        return CommandResult{};
    };
    auto to_edge = [&](SplitAxis axis, bool first) -> CommandResult {
        if (is_explorer(focused_)) {
            return {false, "E443: The explorer stays at the left"};
        }
        tree_.move_to_edge(focused_, axis, first);
        relayout();
        return {};
    };
    const auto order = tree_.windows();
    const auto at = std::find(order.begin(), order.end(), focused_) - order.begin();
    const auto size = static_cast<std::ptrdiff_t>(order.size());
    switch (arg[0]) {
    case 'h':
        return move(Direction::left);
    case 'j':
        return move(Direction::down);
    case 'k':
        return move(Direction::up);
    case 'l':
        return move(Direction::right);
    case 'w': // next window, or window N
        if (count > 0) {
            return go(order[static_cast<std::size_t>(std::min<std::ptrdiff_t>(count, size) - 1)]);
        }
        return go(order[static_cast<std::size_t>((at + 1) % size)]);
    case 'W':
        if (count > 0) {
            return go(order[static_cast<std::size_t>(std::min<std::ptrdiff_t>(count, size) - 1)]);
        }
        return go(order[static_cast<std::size_t>((at - 1 + size) % size)]);
    case 't':
        return go(order.front());
    case 'b':
        return go(order.back());
    case 'p':
        if (!tree_.contains(previous_)) {
            return {false, "E441: There is no previous window"};
        }
        return go(previous_);
    case 's':
        return split(SplitAxis::horizontal);
    case 'v':
        return split(SplitAxis::vertical);
    case 'n': {
        auto r = split(SplitAxis::horizontal);
        if (r.ok && current_text()) {
            r = current_text()->command("enew");
        }
        return r;
    }
    case 'c':
        return close();
    case 'q': // like :quit: the last window quits the editor
        return !page_ && !is_explorer(focused_) && main_window_count() == 1 ? request_quit() : close();
    case 'o':
        return only();
    case 'x': {
        if (is_explorer(focused_)) {
            return {false, "E443: The explorer stays at the left"};
        }
        if (tree_.exchange(focused_) == kNoWindow) {
            return {false, "E443: No window to exchange with"};
        }
        relayout();
        return {};
    }
    case 'H':
        return to_edge(SplitAxis::vertical, true);
    case 'L':
        return to_edge(SplitAxis::vertical, false);
    case 'K':
        return to_edge(SplitAxis::horizontal, true);
    case 'J':
        return to_edge(SplitAxis::horizontal, false);
    case '=':
        tree_.equalize();
        relayout();
        return {};
    case '>':
        return sized(SplitAxis::vertical, n);
    case '<':
        return sized(SplitAxis::vertical, -n);
    case '+':
        return sized(SplitAxis::horizontal, n);
    case '-':
        return sized(SplitAxis::horizontal, -n);
    case '|':
        tree_.set_size(focused_, SplitAxis::vertical, count > 0 ? count : 1 << 20, grid_);
        relayout();
        return {};
    case '_':
        tree_.set_size(focused_, SplitAxis::horizontal, count > 0 ? count : 1 << 20, grid_);
        relayout();
        return {};
    default:
        return {false, "E474: Invalid argument: <C-w>" + std::string(arg)};
    }
}

void Workspace::add_commands() {
    auto with_text = [this](auto fn) -> CommandResult {
        auto text = current_text();
        return text ? fn(*text) : CommandResult{false, "No text backend"};
    };
    registry_.set_fallback([with_text](std::string_view line) {
        return with_text([&](TextBuffer& text) { return text.command(line); });
    });
    registry_.add("edit",
                  [with_text](const CommandArgs& a) {
                      return with_text([&](TextBuffer& text) { return text.edit(a.args, a.bang); });
                  },
                  {.min_abbrev = 1, .help = "open a file; ! discards unsaved changes"});
    registry_.add("enew",
                  [with_text](const CommandArgs& a) {
                      return with_text(
                          [&](TextBuffer& text) { return text.command(a.bang ? "enew!" : "enew"); });
                  },
                  {.min_abbrev = 3, .help = "new scratch document"});
    auto write = [this, with_text](const CommandArgs& a) {
        if (auto* b = buffer(focused_); b && a.args.empty()) {
            return b->write();
        }
        return with_text([&](TextBuffer& text) { return text.write(a.args, a.bang); });
    };
    registry_.add("write", write, {.min_abbrev = 1, .help = "save file, or save as a new path"});
    registry_.add("saveas", write, {.min_abbrev = 3, .help = "save under a new name"});
    registry_.add("wq",
                  [this, write](const CommandArgs& a) {
                      auto result = write(a);
                      if (!result.ok) {
                          return result;
                      }
                      return tree_.window_count() == 1 ? request_quit() : close();
                  },
                  {.help = "write and close"});
    registry_.add("split",
                  [this](const CommandArgs& a) { return split(SplitAxis::horizontal, a.args); },
                  {.min_abbrev = 2, .help = "split window"});
    registry_.add("vsplit",
                  [this](const CommandArgs& a) { return split(SplitAxis::vertical, a.args); },
                  {.min_abbrev = 2, .help = "vertical split"});
    registry_.add("close",
                  [this](const CommandArgs& a) { return close(a.bang); },
                  {.min_abbrev = 3, .help = "close window"});
    registry_.add("only",
                  [this](const CommandArgs& a) { return only(a.bang); },
                  {.min_abbrev = 2, .help = "close other windows"});
    registry_.add("quit",
                  [this](const CommandArgs& a) {
                      // The last window that isn't the explorer quits, like Vim's last window.
                      const bool last =
                          tree_.window_count() == 1 || (!is_explorer(focused_) && main_window_count() == 1);
                      if (page_) {
                          return close(a.bang);
                      }
                      return last ? request_quit(a.bang) : close(a.bang);
                  },
                  {.min_abbrev = 1, .help = "close window or quit"});
    registry_.add("resize",
                  [this](const CommandArgs& a) { return resize(SplitAxis::horizontal, a.args); },
                  {.min_abbrev = 3, .help = "window height: N, +N, -N; empty maximizes"});
    registry_.add("vertical",
                  [this](const CommandArgs& a) -> CommandResult {
                      const std::string_view rest = trim(a.args);
                      const auto space = rest.find(' ');
                      const std::string_view cmd = rest.substr(0, space);
                      const std::string_view args =
                          space == std::string_view::npos ? "" : rest.substr(space + 1);
                      if (!cmd.empty() && std::string_view("resize").starts_with(cmd) && cmd.size() >= 3) {
                          return resize(SplitAxis::vertical, args);
                      }
                      if (!cmd.empty() && std::string_view("split").starts_with(cmd) && cmd.size() >= 2) {
                          return split(SplitAxis::vertical, trim(args));
                      }
                      if (!cmd.empty() && std::string_view("new").starts_with(cmd) && cmd.size() >= 3) {
                          return wincmd("v", 0).ok
                                     ? current_text() ? current_text()->command("enew") : CommandResult{}
                                     : CommandResult{false, "E36: Not enough room"};
                      }
                      return {false, "E492: Not an editor command: vertical " + std::string(rest)};
                  },
                  {.min_abbrev = 4, .help = "vertical resize N, vertical split, vertical new"});
    registry_.add("qall",
                  [this](const CommandArgs& a) { return request_quit(a.bang); },
                  {.min_abbrev = 2, .help = "quit all windows"});
    registry_.add("wincmd",
                  [this](const CommandArgs& a) { return wincmd(a.args, 1); },
                  {.min_abbrev = 4, .help = "window command h j k l s v c o"});
    registry_.add("echo",
                  [](const CommandArgs& a) { return CommandResult{true, std::string(a.args)}; },
                  {.min_abbrev = 2, .help = "show text"});
    registry_.add("help",
                  [this](const CommandArgs&) {
                      input_.set_console_open(true);
                      const auto commands = registry_.list();
                      std::size_t width = 0;
                      for (const auto* c : commands) {
                          width = std::max(width, c->name.size());
                      }
                      for (const auto* c : commands) { // :name  help, the help in one column
                          input_.print(":" + c->name + std::string(width - c->name.size() + 2, ' ') +
                                       c->help);
                      }
                      input_.print(std::to_string(commands.size()) + " commands · <Space>? keymaps · "
                                                                     "<Space><Space> find");
                      return CommandResult{};
                  },
                  {.min_abbrev = 1, .help = "list commands"});
    registry_.add("clear",
                  [this](const CommandArgs&) {
                      input_.clear_console();
                      return CommandResult{};
                  },
                  {.help = "clear console"});
    registry_.add(
        "map",
        [this](const CommandArgs&) {
            input_.set_console_open(true);
            struct Line {
                std::string mode, lhs, rhs;
            };
            std::vector<Line> lines;
            std::size_t lhs_w = 0;
            for (auto mode : {Mode::normal, Mode::insert, Mode::command}) {
                const char* m = mode == Mode::normal ? "n" : mode == Mode::insert ? "i" : "c";
                for (const auto& [lhs, action] : input_.keymap(mode)->all()) {
                    auto rhs = action.desc.empty()
                                   ? (action.fn ? std::string("<callback>") : keys_notation(action.keys))
                                   : action.desc;
                    lines.push_back({m, keys_notation(lhs), std::move(rhs)});
                    lhs_w = std::max(lhs_w, lines.back().lhs.size());
                }
            }
            for (const auto& l : lines) { // n  <leader>e   toggle explorer
                input_.print(l.mode + "  " + l.lhs + std::string(lhs_w - l.lhs.size() + 2, ' ') + l.rhs);
            }
            return CommandResult{};
        },
        {.min_abbrev = 3, .help = "list host mappings"});
    registry_.add("set",
                  [this, with_text](const CommandArgs& a) -> CommandResult {
                      const std::string arg(a.args);
                      if (arg.empty() || arg == "timeoutlen?" || arg == "timeoutlen") {
                          return {true, "timeoutlen=" + std::to_string(input_.options().timeout_ms)};
                      }
                      if (arg.starts_with("timeoutlen=")) {
                          const auto ms = detail::parse_int<int>(std::string_view(arg).substr(11));
                          if (!ms) {
                              return {false, "E521: Number required"};
                          }
                          input_.options().timeout_ms = std::max(0, *ms);
                          return {};
                      }
                      return with_text([&](TextBuffer& text) { return text.command("set " + arg); });
                  },
                  {.min_abbrev = 2, .help = "set host timeout or editor options"});
    registry_.add("Explore",
                  [this](const CommandArgs& a) { return explore(std::string(a.args)); },
                  {.min_abbrev = 2, .help = "file explorer at the left; optional folder"});
    registry_.add("Keymaps",
                  [this](const CommandArgs&) {
                      open_key_help();
                      return CommandResult{};
                  },
                  {.help = "show all keymaps in a popup"});
    registry_.add("WhichKey",
                  [this](const CommandArgs& a) {
                      const auto keys = trim(a.args).empty()
                                            ? std::vector<KeyEvent>{KeyEvent{input_.options().leader}}
                                            : parse_keys(trim(a.args));
                      open_which_key(keys);
                      return wk_.open ? CommandResult{}
                                      : CommandResult{false, "no mappings after " + keys_notation(keys)};
                  },
                  {.help = "the keys after a prefix (default: the leader)"});
    registry_.add("ReloadConfig",
                  [this](const CommandArgs&) {
                      if (!config_loader_) {
                          return CommandResult{false, "E484: No config to reload"};
                      }
                      reload_pending_ = true;
                      return CommandResult{};
                  },
                  {.help = "reload host Lua config"});
    registry_.add("SaveLayout",
                  [this](const CommandArgs& a) -> CommandResult {
                      const std::string file =
                          trim(a.args).empty() ? options_.layout_file : std::string(trim(a.args));
                      const std::string text = save_layout();
                      if (text.empty()) {
                          return {false, "E9010: A path holds a line break; layout not saved"};
                      }
                      std::ofstream out(file, std::ios::binary | std::ios::trunc);
                      if (!(out << text)) {
                          return {false, "E212: Can't open file for writing: " + file};
                      }
                      return {true, "layout saved: " + file};
                  },
                  {.help = "save windows and what they show (default: options.layout_file)"});
    registry_.add("LoadLayout",
                  [this](const CommandArgs& a) -> CommandResult {
                      const std::string file =
                          trim(a.args).empty() ? options_.layout_file : std::string(trim(a.args));
                      std::ifstream in(file, std::ios::binary);
                      if (!in) {
                          return {false, "E484: Can't open file " + file};
                      }
                      std::ostringstream text;
                      text << in.rdbuf();
                      return load_layout(text.str(), a.bang);
                  },
                  {.help = "load a saved layout; ! drops unsaved changes"});
    registry_.add("Menu",
                  [this](const CommandArgs& a) -> CommandResult {
                      const std::string_view arg = trim(a.args);
                      if (arg.empty()) {
                          if (bar_.menus.empty()) {
                              return {false, "E154: No menus"};
                          }
                          if (menu_state_.is_open()) {
                              menu_bar_close(menu_state_);
                          } else {
                              menu_bar_open(bar_, menu_state_, 0);
                          }
                          return {};
                      }
                      const auto sep = arg.find_first_of(">/");
                      if (sep != std::string_view::npos) {
                          const auto menu_name = trim(arg.substr(0, sep));
                          const auto entry_name = trim(arg.substr(sep + 1));
                          const int mi = menu_bar_find(bar_, menu_name);
                          if (mi < 0) {
                              return {false, "E154: Menu not found: " + std::string(menu_name)};
                          }
                          for (const auto& e : bar_.menus[static_cast<std::size_t>(mi)].entries) {
                              if (e.separator || !same_ci(e.label, entry_name)) {
                                  continue;
                              }
                              if (!e.enabled) {
                                  return {false, "E154: Menu entry disabled: " + std::string(entry_name)};
                              }
                              return registry_.run(e.command);
                          }
                          return {false, "E154: Menu entry not found: " + std::string(entry_name)};
                      }
                      const int mi = menu_bar_find(bar_, arg);
                      if (mi < 0) {
                          return {false, "E154: Menu not found: " + std::string(arg)};
                      }
                      menu_bar_open(bar_, menu_state_, mi);
                      return {};
                  },
                  {.help = "open a menu, or run an entry: :Menu Build>Build game"});
}

void Workspace::add_mappings() {
    for (char c : std::string("hjkl")) {
        auto fn = [this, c](int count) { return wincmd(std::string(1, c), count); };
        input_.map(Mode::normal,
                   std::string("<C-") + c + ">",
                   fn,
                   std::string(c == 'h'   ? "focus the window to the left"
                               : c == 'j' ? "focus the window below"
                               : c == 'k' ? "focus the window above"
                                          : "focus the window to the right"));
    }
    // Every <C-w> key is ours, known or not, so none falls through to Neovim and moves
    // its hidden windows. <C-w><C-x> does what <C-w>x does, as in Vim.
    const std::string known = "hjklwWtbpsvncqoxHJKL=<>+-_|";
    auto describe = [](char c) -> const char* {
        switch (c) {
        case 'h':
            return "focus the window to the left";
        case 'j':
            return "focus the window below";
        case 'k':
            return "focus the window above";
        case 'l':
            return "focus the window to the right";
        case 'w':
            return "next window (N: window N)";
        case 'W':
            return "previous window (N: window N)";
        case 't':
            return "top-left window";
        case 'b':
            return "bottom-right window";
        case 'p':
            return "last used window";
        case 's':
            return "split: new window below";
        case 'v':
            return "split: new window to the right";
        case 'n':
            return "new empty window";
        case 'c':
            return "close the window";
        case 'q':
            return "quit the window";
        case 'o':
            return "only this window (and the explorer)";
        case 'x':
            return "swap with the next window";
        case 'H':
            return "move the window to the far left";
        case 'J':
            return "move the window to the bottom";
        case 'K':
            return "move the window to the top";
        case 'L':
            return "move the window to the far right";
        case '=':
            return "make all windows the same size";
        case '<':
            return "narrower by N columns";
        case '>':
            return "wider by N columns";
        case '+':
            return "taller by N rows";
        case '-':
            return "shorter by N rows";
        case '_':
            return "maximize the height (N: set it)";
        case '|':
            return "maximize the width (N: set it)";
        default:
            return "";
        }
    };
    for (char32_t c = 0x21; c < 0x7F; ++c) {
        const char ch = static_cast<char>(c);
        const std::string lhs = "<C-w>" + key_notation({c});
        auto fn = [this, ch](int count) { return wincmd(std::string(1, ch), count); };
        if (known.find(ch) != std::string::npos) {
            input_.map(Mode::normal, lhs, fn, describe(ch));
        } else {
            input_.map(Mode::normal, lhs, fn, "");
        }
        if (ch >= 'a' && ch <= 'z') {
            input_.map(Mode::normal, "<C-w>" + key_notation({c, mod_ctrl}), fn, "");
        }
    }
    auto nothing = [](int) { return CommandResult{}; };
    input_.map(Mode::normal, "<C-w>", nothing, ""); // timed out: nothing
    input_.map(Mode::normal, "<C-w><Esc>", nothing, "");
    input_.map(Mode::normal, "<C-w><Space>", nothing, "");
    for (const char* k : {"<C-w><Left>", "<C-w><Down>", "<C-w><Up>", "<C-w><Right>"}) {
        const char c = std::string_view(k) == "<C-w><Left>"   ? 'h'
                       : std::string_view(k) == "<C-w><Down>" ? 'j'
                       : std::string_view(k) == "<C-w><Up>"   ? 'k'
                                                              : 'l';
        input_.map(Mode::normal, k, [this, c](int count) { return wincmd(std::string(1, c), count); }, "");
    }
}

bool Workspace::is_explorer(WindowId id) const {
    return id != kNoWindow && id == explorer_;
}

CommandResult Workspace::configure_layout(const WorkspaceLayout& spec) {
    if (declaration_ == spec) {
        return {};
    }
    if (page_ || explorer_ != kNoWindow || !sidebar_.empty() ||
        std::any_of(pages_.begin(), pages_.end(), [](const Page& p) { return !p.buffers.empty(); })) {
        return {false, "Layout already in use"};
    }
    auto valid = [](const std::string& s) {
        return !trim(s).empty() && s.find_first_of("\r\n") == std::string::npos;
    };
    auto width = [](int n) { return n > 0 && n <= 65535; };
    if (!width(spec.width)) {
        return {false, "Invalid sidebar width"};
    }
    std::set<std::string> names;
    std::vector<std::string> types;
    std::size_t explorer_slot = 0;
    for (const auto& type : spec.tabs) {
        if (!valid(type) || !names.insert(type).second) {
            return {false, "Invalid sidebar tab: " + type};
        }
        if (type == "explorer") {
            explorer_slot = types.size();
        } else {
            types.push_back(type);
        }
    }
    if (!names.contains("explorer") || !names.contains(spec.initial)) {
        return {false, "Missing explorer or initial tab"};
    }
    names = {"Editor"};
    std::vector<Page> next;
    next.push_back(Page{"Editor"});
    for (const auto& p : spec.pages) {
        if (!valid(p.name) || !names.insert(p.name).second || !valid(p.center) ||
            (!p.right.empty() && !valid(p.right)) || !width(p.right_width)) {
            return {false, "Invalid workspace page: " + p.name};
        }
        next.push_back(Page{p.name, p.center, p.right, p.right_width});
    }
    settings_.set_default("Editor.sidebar_width", spec.width);
    auto previous = std::exchange(declaration_, spec);
    pages_.swap(next);
    sidebar_types_.swap(types);
    std::swap(explorer_slot_, explorer_slot);
    if (spec.open_sidebar) {
        auto result = explore({}, false);
        if (!result.ok) {
            declaration_ = std::move(previous);
            pages_.swap(next);
            sidebar_types_.swap(types);
            explorer_slot_ = explorer_slot;
            sidebar_.clear();
            return result;
        }
    }
    page_rects_.clear();
    return {};
}

std::size_t Workspace::sidebar_slot(std::size_t index) const {
    if (!index) {
        return std::min(explorer_slot_, sidebar_.size());
    }
    return index <= explorer_slot_ ? index - 1 : index;
}

std::size_t Workspace::sidebar_at(std::size_t slot) const {
    if (slot == sidebar_slot(0)) {
        return 0;
    }
    return slot < explorer_slot_ ? slot + 1 : slot;
}

void Workspace::register_sidebar_tab(std::string type, BufferFactory factory) {
    register_buffer(type, std::move(factory));
    if (declaration_ &&
        std::find(sidebar_types_.begin(), sidebar_types_.end(), type) == sidebar_types_.end()) {
        return;
    }
    if (std::find(sidebar_types_.begin(), sidebar_types_.end(), type) == sidebar_types_.end()) {
        sidebar_types_.push_back(type);
    }
    if (explorer_ != kNoWindow) {
        setup_sidebar();
    }
}

void Workspace::setup_sidebar() {
    for (const auto& type : sidebar_types_) {
        if (std::any_of(sidebar_.begin(), sidebar_.end(), [&](const auto& b) { return b->type() == type; })) {
            continue;
        }
        if (auto& make = factories_[type]; make) {
            if (auto tab = make({}); tab && tab->type() == type) {
                sidebar_.push_back(std::move(tab));
            }
        }
    }
}

CommandResult Workspace::select_sidebar(std::size_t index) {
    sidebar_index_ = index;
    return focus(explorer_);
}

CommandResult Workspace::show_sidebar_tab(std::string_view type) {
    if (explorer_ == kNoWindow) {
        if (auto r = explore({}, false); !r.ok) {
            return r;
        }
    }
    if (type == "explorer") {
        return select_sidebar(0);
    }
    for (std::size_t i = 0; i < sidebar_.size(); ++i) {
        if (sidebar_[i]->type() == type) {
            return select_sidebar(i + 1);
        }
    }
    return {false, "Unknown sidebar tab"};
}

CommandResult Workspace::focus_buffer(std::string_view type) {
    for (const auto& [id, b] : buffers_) {
        if (b->type() == type) {
            return focus(id);
        }
    }
    return {false, "Buffer not open: " + std::string(type)};
}

void Workspace::register_workspace_tab(std::string name, std::string center, std::string right) {
    if (name.empty() || name.find('\n') != std::string::npos || center.empty()) {
        return;
    }
    for (const auto& p : pages_) {
        if (p.name == name) {
            return;
        }
    }
    pages_.push_back(Page{std::move(name), std::move(center), std::move(right)});
}

void Workspace::swap_page(Page& p) {
    std::swap(tree_, p.tree);
    std::swap(focused_, p.focus);
    std::swap(previous_, p.previous);
    std::swap(explorer_, p.explorer);
    std::swap(last_text_, p.last_text);
    buffers_.swap(p.buffers);
    texts_.swap(p.texts);
}

CommandResult Workspace::show_workspace_tab(std::string_view name) {
    auto before = current_visit();
    auto result = switch_page(name);
    if (result.ok) {
        record_visit(before);
    }
    return result;
}

CommandResult Workspace::switch_page(std::string_view name) {
    auto it = std::find_if(pages_.begin(), pages_.end(), [&](const Page& p) { return p.name == name; });
    if (it == pages_.end()) {
        return {false, "Unknown workspace: " + std::string(name)};
    }
    const auto next = static_cast<std::size_t>(it - pages_.begin());
    if (next == page_) {
        return {};
    }
    const bool create = next && it->buffers.empty();
    if (create) {
        auto make = [&](const std::string& type) -> std::shared_ptr<Buffer> {
            const auto f = factories_.find(type);
            return f != factories_.end() && f->second ? f->second({}) : nullptr;
        };
        auto center = make(it->center);
        if (!center) {
            return {false, "Unavailable buffer: " + it->center};
        }
        auto right = it->right.empty() ? nullptr : make(it->right);
        if (!right && !it->right.empty() && declaration_) {
            return {false, "Unavailable buffer: " + it->right};
        }
        if (right) {
            it->buffers[1] = std::move(right);
            it->focus = it->tree.vsplit(1);
            it->size_pending = true;
        }
        it->buffers[it->focus] = std::move(center);
    }
    input_.set_text_buffer(nullptr);
    drag_.reset();
    views_.clear();
    const auto previous_page = page_;
    swap_page(pages_[page_]);
    page_ = next;
    swap_page(*it);
    if (page_ && explorer_ == kNoWindow) {
        if (auto r = explore({}, false); !r.ok) {
            swap_page(*it);
            page_ = previous_page;
            swap_page(pages_[page_]);
            relayout();
            focus(focused_);
            return r;
        }
    }
    relayout();
    auto result =
        focus(!page_ && is_explorer(focused_) && texts_.contains(last_text_) ? last_text_ : focused_);
    if (result.ok && finder_mode_) {
        const auto& old = pages_[previous_page].name;
        std::erase(recent_, old);
        recent_.insert(recent_.begin(), old);
    }
    return result;
}

void Workspace::draw_workspace_tabs(Canvas& canvas) {
    page_rects_.clear();
    if (pages_.size() == 1) {
        return;
    }
    const int h = canvas.metrics().cell_h(), w = canvas.metrics().cell_w();
    int x = area_.right(), end = area_.x;
    for (auto& view : views_) {
        if (is_explorer(view.id) || view.cells.row != grid_.row || view.cells.rows < 2) {
            continue;
        }
        if (page_ && view.id == 1 && buffer(view.id) && buffer(view.id)->type() == pages_[page_].right) {
            continue;
        }
        x = std::min(x, view.px.x);
        end = std::max(end, view.px.right());
        view.px.y += h;
        view.px.h -= h;
        ++view.cells.row;
        --view.cells.rows;
    }
    if (x >= end) {
        return;
    }
    const int width = end - x, top = area_.y;
    canvas.fill({x, top, width, h}, Token::bar);
    for (std::size_t i = 0; i < pages_.size(); ++i) {
        const int cols =
            std::min(codepoint_count(pages_[i].name) + 5, width / w / static_cast<int>(pages_.size()));
        Rect r{x, top, cols * w, h};
        page_rects_.push_back(r);
        const bool active = i == page_;
        if (active) {
            canvas.fill(r, Token::raised);
        }
        const bool compact = cols < codepoint_count(pages_[i].name) + 3;
        const std::string prefix = compact ? (active ? ">" : "") : (active ? " > " : "   ");
        canvas.text(x,
                    top,
                    h,
                    FontRole::grid,
                    active ? Token::text : Token::muted,
                    ellipsize(prefix + pages_[i].name, cols),
                    active);
        x += r.w;
    }
}

void Workspace::draw_tabs(Canvas& canvas, WindowView& view) const {
    const int count = static_cast<int>(sidebar_.size()) + 1;
    for (int i = 0; i < count; ++i) {
        const int x = view.px.w * i / count;
        const Rect r{view.px.x + x, view.px.y, view.px.w * (i + 1) / count - x, cell_h_};
        const auto index = sidebar_at(static_cast<std::size_t>(i));
        const bool active = index == sidebar_index_;
        const auto title = index ? sidebar_[index - 1]->title() : "explorer";
        canvas.fill(r, active ? Token::raised : Token::bar);
        canvas.text(r.x,
                    r.y,
                    r.h,
                    FontRole::grid,
                    active ? Token::text : Token::muted,
                    ellipsize((active ? " > " : "   ") + title, r.w / cell_w_),
                    active);
    }
    view.px.y += cell_h_;
    view.px.h -= cell_h_;
    ++view.cells.row;
    --view.cells.rows;
}

CommandResult Workspace::explore(std::string dir, bool take_focus) {
    namespace fs = std::filesystem;
    const bool first = sidebar_.empty();
    if (explorer_ == kNoWindow) {
        setup_sidebar();
        if (declaration_ && sidebar_.size() != sidebar_types_.size()) {
            if (first) {
                sidebar_.clear();
            }
            return {false, "Unavailable sidebar buffer"};
        }
    }
    if (!dir.empty() || !files_) {
        std::error_code ec;
        fs::path root = dir.empty() ? (root_.empty() ? fs::current_path(ec) : root_) : fs::absolute(dir, ec);
        if (ec || !fs::is_directory(root, ec)) {
            return {false, "E344: Can't find directory \"" + dir + "\""};
        }
        files_ = std::make_unique<FileTree>(root.lexically_normal());
    }
    if (explorer_ != kNoWindow) {
        return take_focus ? select_sidebar(0) : CommandResult{};
    }
    if (declaration_ && first) {
        for (std::size_t i = 0; i < sidebar_.size(); ++i) {
            if (sidebar_[i]->type() == declaration_->initial) {
                sidebar_index_ = i + 1;
            }
        }
    }
    explorer_ = tree_.pin_left(sidebar_width_.value_or(declaration_ ? declaration_->width : 30));
    buffers_[explorer_] = std::make_shared<Explorer>(*this);
    relayout();
    return take_focus ? select_sidebar(0) : CommandResult{};
}

CommandResult Workspace::toggle_explorer() {
    if (is_explorer(focused_) && buffer(focused_) == buffers_.at(explorer_).get()) {
        return close();
    }
    return explore();
}

CommandResult Workspace::open_file(const std::filesystem::path& path) {
    if (finder_mode_) {
        return open_resource(path);
    }
    return open_text(path);
}

CommandResult Workspace::open_text(const std::filesystem::path& path) {
    if (page_) {
        if (auto r = switch_page("Editor"); !r.ok) {
            return r;
        }
    }
    WindowId target = texts_.contains(last_text_) ? last_text_
                      : texts_.empty()            ? kNoWindow
                                                  : texts_.begin()->first;
    if (finder_mode_) {
        auto same = [&](const auto& t) {
            return !t->state().path.empty() && (root_ / t->state().path).lexically_normal() == path;
        };
        if (target && same(texts_.at(target))) {
            return focus(target);
        }
        for (const auto& [id, t] : texts_) {
            if (same(t)) {
                return focus(id);
            }
        }
        for (auto& [id, docs] : hidden_) {
            for (std::size_t i = 0; i < docs.size(); ++i) {
                if (same(docs[i])) {
                    return activate_document(id, i);
                }
            }
        }
        if (target && (!texts_.at(target)->state().path.empty() || texts_.at(target)->state().modified)) {
            std::shared_ptr<TextBuffer> next;
            if (auto r = detail::guarded(
                    [&] {
                        next = text_->create_view();
                        return CommandResult{};
                    },
                    [](const char* what) { return CommandResult{false, what}; });
                !r.ok) {
                return r;
            }
            if (auto r = next->edit(path.string()); !r.ok) {
                text_->close(*next, true);
                focus(target);
                return r;
            }
            auto& docs = hidden_[target];
            docs.push_back(next);
            return activate_document(target, docs.size() - 1);
        }
    }
    if (target == kNoWindow) {
        // No text window: a new one opens right of the explorer.
        if (!text_) {
            return {false, "No text backend"};
        }
        std::shared_ptr<TextBuffer> view;
        if (auto r = detail::guarded(
                [&] {
                    view = text_->create_view();
                    return CommandResult{};
                },
                [](const char* what) { return CommandResult{false, what}; });
            !r.ok) {
            return r;
        }
        target = tree_.split_root(SplitAxis::vertical);
        texts_[target] = view;
        relayout();
    }
    if (auto r = focus(target); !r.ok) {
        return r;
    }
    return current_text()->edit(path.string());
}

// The explorer marks the file of the last text window active and unsaved files [+].
void Workspace::sync_explorer() {
    if (!files_) {
        return;
    }
    for (auto& item : files_->view().items) {
        item.dirty = false;
    }
    for (const auto& [id, docs] : hidden_) {
        for (const auto& t : docs) {
            if (t->state().modified && !t->state().path.empty()) {
                files_->set_dirty(std::filesystem::path(t->state().path).lexically_normal(), true);
            }
        }
    }
    const auto& texts = page_ ? pages_.front().texts : texts_;
    for (const auto& [id, view] : texts) {
        if (view->state().modified && !view->state().path.empty()) {
            files_->set_dirty(std::filesystem::path(view->state().path).lexically_normal(), true);
        }
    }
    if (auto it = texts.find(page_ ? pages_.front().last_text : last_text_);
        it != texts.end() && !it->second->state().path.empty()) {
        files_->view().active =
            files_->find(std::filesystem::path(it->second->state().path).lexically_normal());
    }
}

void Workspace::init_menu() {
    bar_ = MenuBar{};
    bar_.name = options_.name;
    bar_.tagline = options_.tagline;
    bar_.add("Edit", {.label = "Split window", .command = "split", .keys = "<C-w>s"});
    bar_.add("Edit", {.label = "Split vertically", .command = "vsplit", .keys = "<C-w>v"});
    bar_.add_separator("Edit");
    bar_.add("Edit", {.label = "Close window", .command = "close", .keys = "<C-w>c"});
    bar_.add("Edit", {.label = "Only this window", .command = "only", .keys = "<C-w>o"});
    bar_.add_separator("Edit");
    bar_.add("Edit", {.label = "Quit", .command = "qall", .keys = ":qa"});
    bar_.add("Files", {.label = "Explorer", .command = "Explore", .keys = "<leader>e"});
    bar_.add("Files", {.label = "Settings", .command = "Settings"});
    bar_.add("Files", {.label = "Reload config", .command = "ReloadConfig"});
    bar_.add("Help", {.label = "Which key", .command = "WhichKey", .keys = "<leader>?"});
    bar_.add("Help", {.label = "Keymaps", .command = "Keymaps"});
    bar_.add("Help", {.label = "Command list", .command = "help", .keys = ":help"});
    sync_menu_bar(bar_, registry_);
}

void Workspace::update_menu() {
    bar_.current = menu_bar_find(bar_, "Edit");
    if (help_.open) {
        bar_.current = menu_bar_find(bar_, "Help");
    } else if (const Buffer* b = buffer(focused_); b && !b->menu().empty()) {
        bar_.current = menu_bar_find(bar_, b->menu());
    }
    if (menu_state_.open >= static_cast<int>(bar_.menus.size())) {
        menu_bar_close(menu_state_);
    }
    sync_menu_bar(bar_, registry_);
}

// The text backend's completion popup under the cursor row of the focused window.
void Workspace::draw_text_popup(Canvas& canvas, const CellMetrics& m) const {
    if (!text_ || !current_text() || !text_->popup().visible || input_.console_open()) {
        return;
    }
    const auto& popup = text_->popup();
    const auto it =
        std::find_if(views_.begin(), views_.end(), [&](const WindowView& v) { return v.id == focused_; });
    if (it == views_.end()) {
        return;
    }
    const int rows = std::min(static_cast<int>(popup.entries.size()), it->cells.rows);
    const int first = std::max(0, popup.selected - rows + 1);
    const int y0 = it->px.y + std::clamp(popup.row + 1, 0, std::max(0, it->cells.rows - rows)) * m.cell_h();
    for (int row = 0; row < rows; ++row) {
        const int index = first + row;
        if (index >= static_cast<int>(popup.entries.size())) {
            break;
        }
        const Rect rect{it->px.x, y0 + row * m.cell_h(), it->px.w, m.cell_h()};
        canvas.fill(rect, index == popup.selected ? Token::line : Token::chrome);
        canvas.text(rect.x,
                    rect.y,
                    rect.h,
                    FontRole::grid,
                    Token::text,
                    ellipsize((index == popup.selected ? "> " : "  ") +
                                  popup.entries[static_cast<std::size_t>(index)],
                              it->cells.cols));
    }
}

void Workspace::frame(Canvas& canvas, Canvas& over, int width, int height) {
    const auto& theme = canvas.theme();
    const auto& m = canvas.metrics();
    update_menu();
    const int cmd_h = command_line_height(m), status_h = status_line_height(theme, m);
    const int menu_h = std::min(height, menu_bar_height(theme, m));
    menu_layout_ = layout_menu_bar(bar_, menu_state_, {0, 0, width, menu_h}, {0, 0, width, height}, theme, m);
    draw_menu_bar(canvas, menu_layout_);
    const Rect area{0, menu_h, width, std::max(0, height - menu_h - status_h - cmd_h)};
    area_ = area;
    cell_w_ = m.cell_w();
    cell_h_ = m.cell_h();
    grid_ = grid_for(area, m);
    auto& page = pages_[page_];
    if (page.size_pending && grid_.cols > 0) {
        const auto before = tree_.layout(grid_);
        if (const auto* right = before.find(1);
            right && (declaration_ || right->rect.cols > page.right_width)) {
            const auto* center = before.find(focused_);
            const auto maximum = center && center->id != 1 && !is_explorer(center->id)
                                     ? std::max(right->rect.cols, right->rect.cols + center->rect.cols - 18)
                                     : right->rect.cols;
            tree_.set_size(1, SplitAxis::vertical, std::min(page.right_width, maximum), grid_);
        }
        page.size_pending = false;
    }
    layout_ = tree_.layout(grid_);
    views_ = draw_split_view(canvas, layout_, grid_, area);
    if (!finder_mode_) {
        draw_workspace_tabs(canvas);
    }
    const bool overlay = input_.console_open() || input_.host_command_active() || help_.open || finder_open();
    for (auto view : views_) {
        if (is_explorer(view.id) && !sidebar_.empty() && view.cells.rows >= 2) {
            draw_tabs(canvas, view);
        }
        const bool focused = view.id == focused_ && !overlay;
        if (const auto t = text(view.id); t && !buffer(view.id)) {
            if (text_ && text_->alive()) {
                show_result(t->resize(view.cells.cols, view.cells.rows));
            }
            draw_text_view(
                canvas, t->state(), view.px, focused, blink_.visible(theme, input_.mode(), focused, now_));
        } else if (Buffer* b = buffer(view.id)) {
            b->draw(canvas, view.px, focused);
        }
    }
    if (!input_.console_open()) {
        draw_focus_outline(canvas, views_, focused_);
    }

    StatusLine status;
    if (const Buffer* b = buffer(focused_)) {
        status = b->status();
    } else {
        const auto t = current_text();
        status.name = t && !t->state().path.empty()
                          ? std::filesystem::path(t->state().path).filename().string()
                          : "[No Name]";
        status.dirty = t && t->state().modified;
        if (t) {
            status.fields = {std::to_string(t->state().line) + ":" + std::to_string(t->state().column)};
        }
    }
    status.mode = input_.mode();
    const Rect status_rect{0, area.bottom(), width, status_h};
    if (finder_mode_) {
        status.fields.insert(status.fields.begin(), "[" + pages_[page_].name + "]");
        if (auto it = assets_.find(pages_[page_].name); it != assets_.end()) {
            status.name = it->second.lexically_relative(root_).string();
            status.dirty = catalog_.dirty && catalog_.dirty(it->second);
        }
    }
    const auto status_layout = layout_status_line(status, status_rect, theme, m);
    workspace_button_ = finder_mode_ && status_layout.cells.size() > 2 ? status_layout.cells[2].rect : Rect{};
    draw_status_line(canvas, status_layout);

    auto command = command_line_view(input_);
    if (text_ && text_->prompt().visible && !input_.host_command_active() && !input_.console_open()) {
        const auto& prompt = text_->prompt();
        command.mode = Mode::command;
        command.text = prompt.prefix + prompt.text;
        command.cursor =
            codepoint_count(prompt.prefix + prompt.text.substr(0, static_cast<std::size_t>(prompt.cursor)));
    }
    const Rect command_rect{0, status_rect.bottom(), width, cmd_h};
    draw_command_line(canvas, layout_command_line(command, command_rect, theme, m));
    draw_text_popup(over, m);
    if (input_.console_open()) {
        draw_console(
            over,
            layout_console(input_.console_log(), input_.console_input(), {0, 0, width, height}, theme, m));
    }
    if (help_.open) {
        help_layout_ = layout_key_help(help_, {0, 0, width, height}, theme, m);
        help_.scroll = help_layout_.scroll;
        draw_key_help(over, help_layout_);
    }
    if (wk_.open) {
        Rect anchor{0, menu_h, width, area.h};
        for (const auto& v : views_) {
            if (v.id == focused_) {
                anchor = v.px;
            }
        }
        wk_layout_ = layout_which_key(wk_, anchor, {0, 0, width, height}, theme, m);
        draw_which_key(over, wk_layout_);
    } else {
        wk_layout_ = {};
    }
    draw_menu_popup(over, menu_layout_);
    if (finder_open()) {
        finder_.draw(over, area, scopes_, *finder_scope_);
    }
}

void Workspace::register_buffer(std::string type, BufferFactory factory) {
    factories_[std::move(type)] = std::move(factory);
}

void Workspace::replace_panels(std::string_view type, const BufferFactory& factory) {
    auto replace = [&](auto& buffers) {
        for (auto& [id, panel] : buffers) {
            if (panel && panel->type() == type) {
                panel = factory({});
            }
        }
    };
    replace(buffers_);
    for (auto& page : pages_) {
        replace(page.buffers);
    }
}

std::string Workspace::save_layout() const {
    const auto& editor = pages_.front();
    const auto& tree = page_ ? editor.tree : tree_;
    const auto& texts = page_ ? editor.texts : texts_;
    const auto& buffers = page_ ? editor.buffers : buffers_;
    const auto focus_id = page_ ? editor.focus : focused_;
    const auto side = page_ ? editor.explorer : explorer_;
    std::ostringstream out;
    out << "korin-ui-layout 1\n";
    if (page_) {
        out << "page 1 " << workspace_tab() << '\n';
    }
    if (tree.contains(focus_id)) {
        out << "focus " << focus_id << '\n';
    }
    for (const WindowId id : tree.windows()) {
        std::string line;
        if (texts.contains(id)) {
            line = "text " + std::to_string(id) + " " + texts.at(id)->state().path;
        } else if (id == side && files_) {
            line = "explorer " + std::to_string(id) + " " + files_->root().string();
        } else if (const Buffer* b = buffers.contains(id) ? buffers.at(id).get() : nullptr;
                   b && !b->type().empty()) {
            line = "buffer " + std::to_string(id) + " " + b->type();
            if (const auto state = b->save(); !state.empty()) {
                line += " " + state;
            }
        } else {
            line = "empty " + std::to_string(id);
        }
        if (line.find('\n') != std::string::npos) {
            return {}; // would break the file
        }
        out << line << '\n';
        if (id == side && sidebar_index_) {
            out << "active " << id << " " << sidebar_[sidebar_index_ - 1]->type() << '\n';
        }
    }
    out << "tree\n" << tree.serialize();
    return out.str();
}

CommandResult Workspace::load_layout(std::string_view text, bool force) {
    constexpr std::string_view kBad = "E9011: Not a korin layout";

    struct Entry {
        std::string kind, rest; // rest: path, folder, or "type state"
    };

    std::map<WindowId, Entry> entries;
    std::string page = "Editor";
    std::map<WindowId, std::string> active;
    WindowId want_focus = kNoWindow;
    std::istringstream in{std::string(text)};
    std::string line;
    if (!std::getline(in, line) || trim(line) != "korin-ui-layout 1") {
        return {false, std::string(kBad)};
    }
    bool tree_found = false;
    while (std::getline(in, line)) {
        if (trim(line) == "tree") {
            tree_found = true;
            break;
        }
        const auto sp = line.find(' ');
        const std::string kind = line.substr(0, sp);
        std::string rest = sp == std::string::npos ? "" : line.substr(sp + 1);
        const auto sp2 = rest.find(' ');
        const auto parsed_id = detail::parse_int<long long>(std::string_view(rest).substr(0, sp2));
        if (!parsed_id) {
            return {false, std::string(kBad)};
        }
        const long long id = *parsed_id;
        if (id <= 0 || id > 0xFFFFFFFFll) {
            return {false, std::string(kBad)};
        }
        const std::string tail = sp2 == std::string::npos ? "" : rest.substr(sp2 + 1);
        if (kind == "focus") {
            want_focus = static_cast<WindowId>(id);
        } else if (kind == "page") {
            page = tail;
        } else if (kind == "active") {
            active[static_cast<WindowId>(id)] = tail;
        } else if (kind == "text" || kind == "explorer" || kind == "buffer" || kind == "empty") {
            entries[static_cast<WindowId>(id)] = {kind, tail};
        } else {
            return {false, std::string(kBad)};
        }
    }
    if (!tree_found) {
        return {false, std::string(kBad)};
    }
    std::ostringstream tree_text;
    tree_text << in.rdbuf();
    auto tree = LayoutTree::parse(tree_text.str());
    if (!tree) {
        return {false, std::string(kBad) + ": bad window tree"};
    }
    if (!force && hidden_dirty()) {
        return {false, "E37: Hidden document has unsaved changes"};
    }

    if (!force) {
        for (const auto& [id, view] : page_ ? pages_.front().texts : texts_) {
            if (view->state().modified) {
                return {false, "E37: No write since last change (add ! to override)"};
            }
        }
    }

    if (auto result = show_workspace_tab("Editor"); !result.ok) {
        return result;
    }
    for (std::size_t i = 1; i < pages_.size(); ++i) {
        auto& p = pages_[i];
        p = Page{p.name, p.center, p.right, p.right_width};
    }
    // Everything shown now goes; the file's windows replace it.
    discard_hidden();
    input_.set_text_buffer(nullptr);
    for (const auto& [id, view] : texts_) {
        if (text_) {
            text_->close(*view, true);
        }
    }
    texts_.clear();
    buffers_.clear();
    sidebar_index_ = 0;
    explorer_ = previous_ = last_text_ = kNoWindow;
    help_.open = wk_.open = false;
    tree_ = std::move(*tree);
    relayout();

    std::vector<std::string> problems;
    const auto new_text = [&](WindowId id, const std::string& path) {
        if (!text_) {
            return;
        }
        detail::guarded(
            [&] {
                auto view = text_->create_view();
                texts_[id] = view;
                if (last_text_ == kNoWindow) {
                    last_text_ = id;
                }
                if (!path.empty()) {
                    if (auto r = view->edit(path); !r.ok) {
                        problems.push_back(r.message);
                    }
                }
            },
            [&](const char* what) { problems.push_back(what); });
    };
    for (const WindowId id : tree_.windows()) {
        const auto it = entries.find(id);
        const Entry e = it == entries.end() ? Entry{"empty", ""} : it->second;
        if (e.kind == "text") {
            new_text(id, e.rest);
        } else if (e.kind == "explorer" && explorer_ == kNoWindow) {
            namespace fs = std::filesystem;
            std::error_code ec;
            const fs::path root = fs::is_directory(e.rest, ec) ? fs::path(e.rest) : fs::current_path(ec);
            files_ = std::make_unique<FileTree>(root.lexically_normal());
            explorer_ = id;
            buffers_[id] = std::make_shared<Explorer>(*this);
            setup_sidebar();
        } else if (e.kind == "buffer") {
            const auto sp = e.rest.find(' ');
            const std::string type = e.rest.substr(0, sp);
            const std::string state = sp == std::string::npos ? "" : e.rest.substr(sp + 1);
            std::shared_ptr<Buffer> b;
            if (const auto f = factories_.find(type); f != factories_.end() && f->second) {
                b = f->second(state);
            }
            if (b) {
                buffers_[id] = std::move(b);
            } else {
                problems.push_back("no buffer type \"" + type + "\"");
                new_text(id, {});
            }
        } else {
            new_text(id, {});
        }
        if (is_explorer(id) && active.contains(id)) {
            for (std::size_t i = 0; i < sidebar_.size(); ++i) {
                if (sidebar_[i]->type() == active.at(id)) {
                    sidebar_index_ = i + 1;
                }
            }
        }
    }
    focused_ = kNoWindow;
    const WindowId first = tree_.windows().front();
    WindowId target = tree_.contains(want_focus) ? want_focus : first;
    focus(target);
    if (auto result = show_workspace_tab(page); !result.ok) {
        problems.push_back(result.message);
    }
    back_.clear();
    forward_.clear();
    assets_.clear();
    recent_.clear();
    if (!problems.empty()) {
        std::string msg = "layout loaded with problems: " + problems.front();
        if (problems.size() > 1) {
            msg += " (+" + std::to_string(problems.size() - 1) + " more)";
        }
        return {false, msg};
    }
    return {true, "layout loaded: " + std::to_string(tree_.window_count()) + " windows"};
}

} // namespace kr::ui
