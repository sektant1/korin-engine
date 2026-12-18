// Workspace: the whole editor UI behind a few per-frame calls, like Dear ImGui's
// NewFrame/Render. It owns the window layout (LayoutTree), focus, ModalInput and the
// one CommandRegistry, the menu bar, status line, command line, console, which-key and
// keymap popups, and Vim's window commands (<C-w>…, :sp :vsp :close :only :q :resize).
//
//   kr::ui::Workspace ws;
//   ws.attach_text(std::make_unique<kr::ui::neovim::Session>());  // optional
//   ws.open(std::make_shared<MyGameView>(engine));                  // host buffers
//   ws.commands().add("BuildGame", ...);
//
//   // every event / frame:
//   if (!ws.key(ev, now_ms)) game.key(ev);   // false: the UI did not take the key
//   ws.tick(now_ms);
//   draw_list.clear();
//   kr::ui::Canvas canvas(theme, metrics, draw_list);
//   ws.frame(canvas, width_px, height_px);
//   renderer.prepare(...); renderer.draw(...);
//   // sleep until ws.next_deadline(theme, now_ms) or the next event: the UI is still.
//
// A window shows either a text view (from the TextBackend: the embedded Neovim) or a
// Buffer (korin/ui/buffer.h: game view, hierarchy, inspector...). Nothing here needs a
// window, GPU, Neovim or Lua: tests drive it with an in-memory TextBackend. The file
// explorer is built in; the component showcase (kr::ui::ShowcaseBuffer) and every
// other Buffer is the host's to open.
#pragma once

#include "korin/ui/buffer.h"
#include "korin/ui/canvas.h"
#include "korin/ui/clipboard.h"
#include "korin/ui/command_registry.h"
#include "korin/ui/file_tree.h"
#include "korin/ui/finder.h"
#include "korin/ui/input.h"
#include "korin/ui/key_help.h"
#include "korin/ui/layout_tree.h"
#include "korin/ui/menu_bar.h"
#include "korin/ui/modal_input.h"
#include "korin/ui/settings.h"
#include "korin/ui/split_view.h"
#include "korin/ui/status_line.h"
#include "korin/ui/text_buffer.h"
#include "korin/ui/text_view.h"
#include "korin/ui/which_key.h"

#include <deque>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace kr::ui {

struct WorkspaceOptions {
    std::string name = "vim-korin"; // the menu bar's app name
    std::string tagline;            // muted text right of the menus
    InputOptions input;
    std::string layout_file = "layout.korin-ui"; // :SaveLayout / :LoadLayout default
};

// Makes a Buffer again from the state Buffer::save() wrote; null if it can't.
using BufferFactory = std::function<std::shared_ptr<Buffer>(std::string_view state)>;

struct WorkspacePage {
    std::string name, center, right;
    int right_width = 38;
    bool operator==(const WorkspacePage&) const = default;
};

struct ResourceRoute {
    std::string extension{}, workspace{};
    std::function<CommandResult(const std::filesystem::path&)> open{};
};

struct AssetCatalog {
    std::function<std::vector<std::filesystem::path>()> paths{};
    std::function<bool(const std::filesystem::path&)> dirty{};
};

// One host action (Workspace::register_action): an uppercase command plus, optionally, a
// menu item and a Normal-mode shortcut, all dispatching through the command registry.
struct Action {
    std::string name{};  // command name, uppercase: "BuildGame"
    std::string label{}; // menu label and Actions finder text; empty: the name
    std::string menu{};  // menu title; empty: no menu item
    std::string keys{};  // Normal-mode shortcut ("<leader>b", "<F5>"); empty: none
    std::string help{};  // one line for :help; empty: the label
    CommandFn run{};
};

// User settings for a registered action (Lua vk.action.configure). Unset fields keep
// the C++ default; an empty string hides the menu item or clears the shortcut.
struct ActionSettings {
    std::optional<std::string> keys{}, menu{}, label{};
    bool operator==(const ActionSettings&) const = default;
};

struct WorkspaceLayout {
    std::vector<std::string> tabs{"explorer"};
    std::string initial = "explorer";
    int width = 30;
    std::vector<WorkspacePage> pages;
    bool open_sidebar = true;
    bool operator==(const WorkspaceLayout&) const = default;
};

class Workspace {
  public:
    explicit Workspace(WorkspaceOptions options = {});
    virtual ~Workspace();
    Workspace(const Workspace&) = delete;
    Workspace& operator=(const Workspace&) = delete;

    // --- per frame ------------------------------------------------------------
    // true when the UI took the event; false when the host (the game) should get it.
    bool key(const KeyEvent&, std::int64_t now_ms);
    bool mouse(const MouseEvent&, std::int64_t now_ms);

    // Whether the last mouse() changed what the UI shows (pointer motion mostly doesn't).
    bool mouse_changed() const { return mouse_changed_; }

    void cancel_drag() { drag_.reset(); }

    // Timeouts, the which-key delay and text backend redraws; true if the screen changed.
    bool tick(std::int64_t now_ms);
    // When tick() has work next (-1: only on input). The host may sleep until then.
    std::int64_t next_deadline(const Theme&, std::int64_t now_ms) const;
    // Whether the text cursor is drawn at `now_ms` (the Insert block blinks).
    bool cursor_visible(const Theme&, std::int64_t now_ms) const;

    // Lays out and draws everything into a width x height px surface, in order:
    // menu bar, windows, focus outline, status line, command line, then the overlays:
    // text popup, console, keymap popup, which-key, menu popup.
    void frame(Canvas& canvas, int width, int height) { frame(canvas, canvas, width, height); }

    // The same in two layers, for hosts that draw something between them (Dear ImGui
    // panels): `windows` gets everything up to the command line, `overlays` the rest.
    // Render `windows`, then the panels, then `overlays` (Renderer targets 0 and 1).
    void frame(Canvas& windows, Canvas& overlays, int width, int height);

    bool quit() const { return quit_; }

    CommandResult request_quit(bool force = false);

    // --- setup ----------------------------------------------------------------
    // Text windows come from `backend` (the embedded Neovim). The current window gets
    // a view if it has no content. Throws what the backend throws.
    void attach_text(std::unique_ptr<TextBackend> backend);

    TextBackend* text_backend() const { return text_.get(); }

    // Runs on reload_config() and :ReloadConfig (after the key that asked for it).
    void set_config_loader(std::function<CommandResult()> loader);
    CommandResult reload_config();

    ModalInput& input() { return input_; }

    const ModalInput& input() const { return input_; }

    CommandRegistry& commands() { return registry_; }

    MenuBar& menu_bar() { return bar_; }

    const MenuBar& menu_bar() const { return bar_; }

    const MenuBarState& menu_state() const { return menu_state_; }

    // --- layout files -----------------------------------------------------------
    // Windows, their sizes and what each shows: text views by path, the explorer by
    // folder, Buffers by type() + save(). :SaveLayout [file] and :LoadLayout[!] [file]
    // use them with options.layout_file.
    //
    //   korin-ui-layout 1
    //   focus 3
    //   text 3 src/player.lua
    //   explorer 2 /home/me/game
    //   buffer 4 hierarchy
    //   empty 5
    //   tree
    //   pinned 2 30 ... (LayoutTree::serialize)
    std::string save_layout() const;
    // Replaces every window. Unsaved text refuses it unless `force`; Buffers whose type
    // has no factory come back as empty windows (reported in the result).
    CommandResult load_layout(std::string_view text, bool force = false);
    void register_buffer(std::string type, BufferFactory factory);
    void register_sidebar_tab(std::string type, BufferFactory factory);
    CommandResult show_sidebar_tab(std::string_view type);
    void register_workspace_tab(std::string name, std::string center, std::string right = {});
    CommandResult configure_layout(const WorkspaceLayout&);

    bool layout_declared() const { return declaration_.has_value(); }

    CommandResult show_workspace_tab(std::string_view name);
    CommandResult focus_buffer(std::string_view type);
    CommandResult show_view(std::string_view type);
    // Registers an action. Rejects duplicate or invalid names, invalid keys and shortcuts
    // already mapped in Normal mode, changing nothing.
    CommandResult register_action(Action action);
    // Replaces every action setting at once (names not given go back to their defaults).
    // The whole set is validated first, so shortcuts can swap; failure changes nothing.
    CommandResult configure_actions(std::map<std::string, ActionSettings> settings);

    const std::map<std::string, ActionSettings>& action_settings() const { return action_settings_; }

    // Owner of the commands, menu items and mappings that actions add (for scripts that
    // must not replace them).
    const void* action_owner() const { return &actions_; }

    // Palette overrides by token name (token_name()). Before lock_palette() they replace
    // the previous set; after it a different set is kept for the next start (ok, with a
    // restart note) and the active one stays.
    CommandResult configure_palette(std::map<std::string, Rgb8> overrides);
    Palette palette(Palette base) const;

    const std::map<std::string, Rgb8>& palette_overrides() const { return palette_; }

    void lock_palette() { palette_locked_ = true; }

    // The editor's settings (Shortcuts, Editor, Finder, Text) and the host's own:
    // :Settings shows them, :w there writes settings().file.
    Settings& settings() { return settings_; }

    const Settings& settings() const { return settings_; }

    CommandResult register_finder(FinderScope scope);
    CommandResult open_finder(std::string_view scope = "workspaces");

    // The system clipboard (platform backends make one: sdl3::clipboard,
    // glfw::clipboard). In the `:` line, the console, the finder query and a Buffer's
    // text field, <C-r>+ / <C-r>* (as in Vim) and <C-S-v> paste its first line;
    // <C-y> in the finder copies the selected item. Unset: those keys do nothing.
    void set_clipboard(Clipboard clipboard) { clipboard_ = std::move(clipboard); }

    const Clipboard& clipboard() const { return clipboard_; }

    // Pastes into whichever line is taking text; false (and nothing changes) if none is.
    bool paste(std::string_view utf8);

    bool finder_open() const { return finder_scope_.has_value(); }

    const Finder& finder() const { return finder_; }

    std::string_view workspace_tab() const { return pages_[page_].name; }

    // --- windows --------------------------------------------------------------
    // `buffer` in a new window split off the current one, focused.
    CommandResult open(std::shared_ptr<Buffer> buffer, SplitAxis axis = SplitAxis::vertical);
    // The file explorer: a full-height window at the left (:Explore, <leader>e).
    CommandResult explore(std::string dir = {}, bool take_focus = true);
    CommandResult toggle_explorer();
    // Opens `path` in the last focused text window (made if there is none).
    CommandResult open_file(const std::filesystem::path& path);
    CommandResult configure_navigation(std::filesystem::path root,
                                       std::vector<ResourceRoute> routes = {},
                                       AssetCatalog catalog = {});
    CommandResult open_resource(const std::filesystem::path&);

    WindowId focused_window() const { return focused_; }

    std::size_t window_count() const { return tree_.window_count(); }

    const Layout& layout() const { return layout_; }

    // Each window's cells and pixels, from the last frame().
    const std::vector<WindowView>& views() const { return views_; }

    std::shared_ptr<TextBuffer> current_text() const;
    std::shared_ptr<TextBuffer> text(WindowId) const;
    Buffer* buffer(WindowId) const;
    bool is_explorer(WindowId id) const;

    const FileTree* files() const { return files_.get(); }

    // --- popups ---------------------------------------------------------------
    // The keymap popup (<leader>? then ?, or :Keymaps).
    void open_key_help();

    const KeyHelp& key_help() const { return help_; }

    // The which-key popup: the keys that can follow `prefix` (Normal mode). Opens by
    // itself once a sequence has been pending for kWhichKeyDelayMs, and on <leader>?.
    void open_which_key(std::vector<KeyEvent> prefix, int count = 0);

    const WhichKey& which_key() const { return wk_; }

  protected:
    void enable_finder();
    bool accepts_unmapped_keys() const;
    void replace_panels(std::string_view type, const BufferFactory& factory);

  private:
    class Explorer;
    Settings settings_;
    std::optional<int> sidebar_width_;
    std::vector<std::string> skip_{"build", "build-*", "out", "node_modules"};
    void add_settings();
    void add_action_setting(const Action&);
    void set_text_option(const std::string& name, bool on);
    bool skipped(const std::string& name) const;
    bool mouse_changed_ = true;
    bool mouse_event(const MouseEvent&, std::int64_t now, bool poll);
    std::vector<Action> actions_;
    std::map<std::string, ActionSettings> action_settings_;
    std::map<std::string, Rgb8> palette_;
    bool palette_locked_ = false;
    std::vector<Action> effective_actions(const std::vector<Action>&,
                                          const std::map<std::string, ActionSettings>&) const;
    CommandResult check_actions(const std::vector<Action>&) const;
    void bind_actions(const std::vector<Action>&);
    Finder finder_;
    std::vector<FinderScope> scopes_;
    std::optional<std::size_t> finder_scope_;
    bool finder_mode_ = false;
    Rect workspace_button_;
    std::vector<std::string> recent_;
    void finder_key(KeyEvent);
    void finder_mouse(MouseEvent);
    void confirm_finder(int alternate = -1);
    CommandResult open_in_split(const std::filesystem::path&, SplitAxis);
    void map_finder();
    std::vector<FinderItem> file_items() const;
    std::vector<FinderItem> action_items() const;

    struct Visit {
        std::string page;
        WindowId window;
        std::filesystem::path path;
        bool operator==(const Visit&) const = default;
    };

    Visit current_visit() const;
    void record_visit(const Visit&);
    CommandResult travel(bool forward);
    CommandResult switch_page(std::string_view);
    CommandResult open_text(const std::filesystem::path&);
    std::map<WindowId, std::vector<std::shared_ptr<TextBuffer>>> hidden_;
    bool hidden_dirty(WindowId keep = kNoWindow) const;
    void discard_hidden();
    CommandResult document(int delta, bool force = false);
    CommandResult activate_document(WindowId, std::size_t);
    CommandResult navigate(const std::filesystem::path&);
    std::vector<Visit> back_, forward_;
    std::filesystem::path root_;
    AssetCatalog catalog_;
    std::map<std::string, ResourceRoute> routes_;
    std::map<std::string, std::filesystem::path> assets_;
    std::deque<std::filesystem::path> dirs_;  // folders still to scan for Files
    std::filesystem::directory_iterator dir_; // the folder being scanned
    std::unordered_set<std::string> listed_;
    // The last complete project listing, shown while a fresh scan runs; and that scan's.
    std::vector<FinderItem> file_cache_, scanned_;
    std::size_t cache_at_ = 0; // next cached item to show
    bool scanning() const;
    bool scan_files();
    FinderItem file_item(const std::filesystem::path&, int rank = 0) const;

    CommandResult focus(WindowId);
    CommandResult split(SplitAxis, std::string_view path = {});
    CommandResult close(bool force = false);
    CommandResult only(bool force = false);
    CommandResult wincmd(std::string_view, int count);
    // The window a split, :only or a new text window works from: the focused one,
    // or the last text window when the explorer has focus (it never splits).
    WindowId work_window() const;
    // Windows other than the explorer: one of them always stays open.
    std::size_t main_window_count() const;
    // Where focus goes when `closing` goes away: the previous window, else a neighbour.
    WindowId focus_after_close(WindowId closing) const;
    CommandResult resize(SplitAxis, std::string_view arg);

    void relayout() { layout_ = tree_.layout(grid_); }

    void forget(WindowId);
    void add_commands();
    void add_mappings();
    void update_cursor(std::int64_t);
    void show_result(const CommandResult&);
    void map_key_help();
    void after_input();
    bool which_key_key(const KeyEvent&, std::int64_t now);
    std::int64_t which_key_deadline() const; // -1 when no sequence is waiting for it
    bool buffer_key(const KeyEvent&);
    bool clipboard_key(const KeyEvent&);
    bool text_input_open();
    bool passes_through(const KeyEvent&) const;
    void sync_explorer();
    void init_menu();
    void update_menu();
    void run_command(std::string_view line);
    void draw_text_popup(Canvas&, const CellMetrics&) const;

    LayoutTree tree_;
    WindowId focused_ = 1;
    WindowId previous_ = kNoWindow; // <C-w>p
    Rect area_;                     // the windows' pixel area, from the last frame
    int cell_w_ = 1, cell_h_ = 1;

    struct Drag {
        std::size_t separator = 0;
        SplitAxis axis = SplitAxis::vertical;
        int last = 0; // cell (column or row) the pointer was last applied at
    };

    std::optional<Drag> drag_; // a separator being dragged with the mouse
    CellRect grid_{0, 0, 80, 24};
    Layout layout_;
    std::vector<WindowView> views_;
    WorkspaceOptions options_;
    CommandRegistry registry_;
    ModalInput input_;
    std::unique_ptr<TextBackend> text_;
    std::map<WindowId, std::shared_ptr<TextBuffer>> texts_;
    std::map<WindowId, std::shared_ptr<Buffer>> buffers_;
    std::vector<std::shared_ptr<Buffer>> sidebar_;
    std::size_t sidebar_index_ = 0;

    struct Page {
        std::string name, center, right;
        int right_width = 38;
        bool size_pending = false;
        LayoutTree tree;
        WindowId focus = 1, previous = kNoWindow, explorer = kNoWindow, last_text = kNoWindow;
        std::map<WindowId, std::shared_ptr<Buffer>> buffers;
        std::map<WindowId, std::shared_ptr<TextBuffer>> texts;
    };

    std::vector<Page> pages_;
    std::optional<WorkspaceLayout> declaration_;
    std::size_t explorer_slot_ = 0;
    std::size_t sidebar_slot(std::size_t index) const;
    std::size_t sidebar_at(std::size_t slot) const;
    std::size_t page_ = 0;
    std::vector<Rect> page_rects_;
    void swap_page(Page&);
    void draw_workspace_tabs(Canvas&);
    std::vector<std::string> sidebar_types_;
    void setup_sidebar();
    CommandResult select_sidebar(std::size_t index);
    void draw_tabs(Canvas& canvas, WindowView& view) const;
    MenuBar bar_;
    MenuBarState menu_state_;
    MenuBarLayout menu_layout_;
    std::function<CommandResult()> config_loader_;
    CursorBlink blink_;
    TextCursor last_cursor_;
    Mode last_mode_ = Mode::normal;
    WindowId last_focus_ = kNoWindow;
    std::int64_t now_ = 0;
    std::string backend_message_;
    bool reload_pending_ = false, quit_ = false;
    Clipboard clipboard_;
    bool register_pending_ = false; // <C-r> typed in a line: the register comes next
    KeyHelp help_;
    KeyHelpLayout help_layout_;
    WhichKey wk_;
    WhichKeyLayout wk_layout_;
    int wk_count_ = 0;     // the count typed before the prefix
    std::string help_lhs_; // the leader the popup and explorer keys were mapped with
    std::map<std::string, BufferFactory, std::less<>> factories_;
    std::unique_ptr<FileTree> files_; // the one explorer's tree, kept while it is closed
    WindowId explorer_ = kNoWindow;
    WindowId last_text_ = kNoWindow; // where the explorer opens files
};

} // namespace kr::ui
