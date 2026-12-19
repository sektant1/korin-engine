// Workspace: the whole editor UI behind a few per-frame calls, like Dear ImGui's
// NewFrame/Render. It owns the window layout (LayoutTree), focus, ModalInput and the
// one CommandRegistry, the menu bar, status line, command line, console, which-key and
// keymap popups, and Vim's window commands (<C-w>…, :sp :vsp :close :only :q :resize).
//
//   kr::ui::Workspace ws;
//   ws.attachText(std::make_unique<kr::ui::neovim::Session>());  // optional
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
//   // sleep until ws.nextDeadline(theme, now_ms) or the next event: the UI is still.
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
    std::string name = "korin"; // the menu bar's app name
    std::string tagline;        // muted text right of the menus
    InputOptions input;
    std::string layoutFile = "layout.korin-ui"; // :SaveLayout / :LoadLayout default
};

// Makes a Buffer again from the state Buffer::save() wrote; null if it can't.
using BufferFactory = std::function<std::shared_ptr<Buffer>(std::string_view state)>;

struct WorkspacePage {
    std::string name, center, right;
    int rightWidth = 38;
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

// One host action (Workspace::registerAction): an uppercase command plus, optionally, a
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
    bool openSidebar = true;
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
    bool key(const KeyEvent&, std::int64_t nowMs);
    bool mouse(const MouseEvent&, std::int64_t nowMs);

    // Whether the last mouse() changed what the UI shows (pointer motion mostly doesn't).
    bool mouseChanged() const { return m_mouseChanged; }

    void cancelDrag() { m_drag.reset(); }

    // Timeouts, the which-key delay and text backend redraws; true if the screen changed.
    bool tick(std::int64_t nowMs);
    // When tick() has work next (-1: only on input). The host may sleep until then.
    std::int64_t nextDeadline(const Theme&, std::int64_t nowMs) const;
    // Whether the text cursor is drawn at `nowMs` (the Insert block blinks).
    bool cursorVisible(const Theme&, std::int64_t nowMs) const;

    // Lays out and draws everything into a width x height px surface, in order:
    // menu bar, windows, focus outline, status line, command line, then the overlays:
    // text popup, console, keymap popup, which-key, menu popup.
    void frame(Canvas& canvas, int width, int height) { frame(canvas, canvas, width, height); }

    // The same in two layers, for hosts that draw something between them (Dear ImGui
    // panels): `windows` gets everything up to the command line, `overlays` the rest.
    // Render `windows`, then the panels, then `overlays` (Renderer targets 0 and 1).
    void frame(Canvas& windows, Canvas& overlays, int width, int height);

    bool quit() const { return m_quit; }

    CommandResult requestQuit(bool force = false);

    // --- setup ----------------------------------------------------------------
    // Text windows come from `backend` (the embedded Neovim). The current window gets
    // a view if it has no content. Throws what the backend throws.
    void attachText(std::unique_ptr<TextBackend> backend);

    TextBackend* textBackend() const { return m_text.get(); }

    // Runs on reloadConfig() and :ReloadConfig (after the key that asked for it).
    void setConfigLoader(std::function<CommandResult()> loader);
    CommandResult reloadConfig();

    ModalInput& input() { return m_input; }

    const ModalInput& input() const { return m_input; }

    CommandRegistry& commands() { return m_registry; }

    MenuBar& menuBar() { return m_bar; }

    const MenuBar& menuBar() const { return m_bar; }

    const MenuBarState& menuState() const { return m_menuState; }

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
    std::string saveLayout() const;
    // Replaces every window. Unsaved text refuses it unless `force`; Buffers whose type
    // has no factory come back as empty windows (reported in the result).
    CommandResult loadLayout(std::string_view text, bool force = false);
    void registerBuffer(std::string type, BufferFactory factory);
    void registerSidebarTab(std::string type, BufferFactory factory);
    CommandResult showSidebarTab(std::string_view type);
    void registerWorkspaceTab(std::string name, std::string center, std::string right = {});
    CommandResult configureLayout(const WorkspaceLayout&);

    bool layoutDeclared() const { return m_declaration.has_value(); }

    CommandResult showWorkspaceTab(std::string_view name);
    CommandResult focusBuffer(std::string_view type);
    CommandResult showView(std::string_view type);
    // Registers an action. Rejects duplicate or invalid names, invalid keys and shortcuts
    // already mapped in Normal mode, changing nothing.
    CommandResult registerAction(Action action);
    // Replaces every action setting at once (names not given go back to their defaults).
    // The whole set is validated first, so shortcuts can swap; failure changes nothing.
    CommandResult configureActions(std::map<std::string, ActionSettings> settings);

    const std::map<std::string, ActionSettings>& actionSettings() const { return m_actionSettings; }

    // Owner of the commands, menu items and mappings that actions add (for scripts that
    // must not replace them).
    const void* actionOwner() const { return &m_actions; }

    // Palette overrides by token name (tokenName()). Before lockPalette() they replace
    // the previous set; after it a different set is kept for the next start (ok, with a
    // restart note) and the active one stays.
    CommandResult configurePalette(std::map<std::string, Rgb8> overrides);
    Palette palette(Palette base) const;

    const std::map<std::string, Rgb8>& paletteOverrides() const { return m_palette; }

    void lockPalette() { m_paletteLocked = true; }

    // The editor's settings (Shortcuts, Editor, Finder, Text) and the host's own:
    // :Settings shows them, :w there writes settings().file.
    Settings& settings() { return m_settings; }

    const Settings& settings() const { return m_settings; }

    CommandResult registerFinder(FinderScope scope);
    CommandResult openFinder(std::string_view scope = "workspaces");

    // The system clipboard (platform backends make one: sdl3::clipboard,
    // glfw::clipboard). In the `:` line, the console, the finder query and a Buffer's
    // text field, <C-r>+ / <C-r>* (as in Vim) and <C-S-v> paste its first line;
    // <C-y> in the finder copies the selected item. Unset: those keys do nothing.
    void setClipboard(Clipboard clipboard) { m_clipboard = std::move(clipboard); }

    const Clipboard& clipboard() const { return m_clipboard; }

    // Pastes into whichever line is taking text; false (and nothing changes) if none is.
    bool paste(std::string_view utf8);

    bool finderOpen() const { return m_finderScope.has_value(); }

    const Finder& finder() const { return m_finder; }

    std::string_view workspaceTab() const { return m_pages[m_page].name; }

    // --- windows --------------------------------------------------------------
    // `buffer` in a new window split off the current one, focused.
    CommandResult open(std::shared_ptr<Buffer> buffer, SplitAxis axis = SplitAxis::Vertical);
    // The file explorer: a full-height window at the left (:Explore, <leader>e).
    CommandResult explore(std::string dir = {}, bool takeFocus = true);
    CommandResult toggleExplorer();
    // Opens `path` in the last focused text window (made if there is none).
    CommandResult openFile(const std::filesystem::path& path);
    CommandResult configureNavigation(std::filesystem::path root,
                                      std::vector<ResourceRoute> routes = {},
                                      AssetCatalog catalog = {});
    CommandResult openResource(const std::filesystem::path&);

    WindowId focusedWindow() const { return m_focused; }

    std::size_t windowCount() const { return m_tree.windowCount(); }

    const Layout& layout() const { return m_layout; }

    // Each window's cells and pixels, from the last frame().
    const std::vector<WindowView>& views() const { return m_views; }

    std::shared_ptr<TextBuffer> currentText() const;
    std::shared_ptr<TextBuffer> text(WindowId) const;
    Buffer* buffer(WindowId) const;
    bool isExplorer(WindowId id) const;

    const FileTree* files() const { return m_files.get(); }

    // --- popups ---------------------------------------------------------------
    // The keymap popup (<leader>? then ?, or :Keymaps).
    void openKeyHelp();

    const KeyHelp& keyHelp() const { return m_help; }

    // The which-key popup: the keys that can follow `prefix` (Normal mode). Opens by
    // itself once a sequence has been pending for kWhichKeyDelayMs, and on <leader>?.
    void openWhichKey(std::vector<KeyEvent> prefix, int count = 0);

    const WhichKey& whichKey() const { return m_wk; }

  protected:
    void enableFinder();
    bool acceptsUnmappedKeys() const;
    void replacePanels(std::string_view type, const BufferFactory& factory);

  private:
    class Explorer;
    Settings m_settings;
    std::optional<int> m_sidebarWidth;
    std::vector<std::string> m_skip{"build", "build-*", "out", "node_modules"};
    void addSettings();
    void addActionSetting(const Action&);
    void setTextOption(const std::string& name, bool on);
    bool skipped(const std::string& name) const;
    bool m_mouseChanged = true;
    bool mouseEvent(const MouseEvent&, std::int64_t now, bool poll);
    std::vector<Action> m_actions;
    std::map<std::string, ActionSettings> m_actionSettings;
    std::map<std::string, Rgb8> m_palette;
    bool m_paletteLocked = false;
    std::vector<Action> effectiveActions(const std::vector<Action>&,
                                         const std::map<std::string, ActionSettings>&) const;
    CommandResult checkActions(const std::vector<Action>&) const;
    void bindActions(const std::vector<Action>&);
    Finder m_finder;
    std::vector<FinderScope> m_scopes;
    std::optional<std::size_t> m_finderScope;
    bool m_finderMode = false;
    Rect m_workspaceButton;
    std::vector<std::string> m_recent;
    void finderKey(KeyEvent);
    void finderMouse(MouseEvent);
    void confirmFinder(int alternate = -1);
    CommandResult openInSplit(const std::filesystem::path&, SplitAxis);
    void mapFinder();
    std::vector<FinderItem> fileItems() const;
    std::vector<FinderItem> actionItems() const;

    struct Visit {
        std::string page;
        WindowId window;
        std::filesystem::path path;
        bool operator==(const Visit&) const = default;
    };

    Visit currentVisit() const;
    void recordVisit(const Visit&);
    CommandResult travel(bool forward);
    CommandResult switchPage(std::string_view);
    CommandResult openText(const std::filesystem::path&);
    std::map<WindowId, std::vector<std::shared_ptr<TextBuffer>>> m_hidden;
    bool hiddenDirty(WindowId keep = kNoWindow) const;
    void discardHidden();
    CommandResult document(int delta, bool force = false);
    CommandResult activateDocument(WindowId, std::size_t);
    CommandResult navigate(const std::filesystem::path&);
    std::vector<Visit> m_back, m_forward;
    std::filesystem::path m_root;
    AssetCatalog m_catalog;
    std::map<std::string, ResourceRoute> m_routes;
    std::map<std::string, std::filesystem::path> m_assets;
    std::deque<std::filesystem::path> m_dirs;  // folders still to scan for Files
    std::filesystem::directory_iterator m_dir; // the folder being scanned
    std::unordered_set<std::string> m_listed;
    // The last complete project listing, shown while a fresh scan runs; and that scan's.
    std::vector<FinderItem> m_fileCache, m_scanned;
    std::size_t m_cacheAt = 0; // next cached item to show
    bool scanning() const;
    bool scanFiles();
    FinderItem fileItem(const std::filesystem::path&, int rank = 0) const;

    CommandResult focus(WindowId);
    CommandResult split(SplitAxis, std::string_view path = {});
    CommandResult close(bool force = false);
    CommandResult only(bool force = false);
    CommandResult wincmd(std::string_view, int count);
    // The window a split, :only or a new text window works from: the focused one,
    // or the last text window when the explorer has focus (it never splits).
    WindowId workWindow() const;
    // Windows other than the explorer: one of them always stays open.
    std::size_t mainWindowCount() const;
    // Where focus goes when `closing` goes away: the previous window, else a neighbour.
    WindowId focusAfterClose(WindowId closing) const;
    CommandResult resize(SplitAxis, std::string_view arg);

    void relayout() { m_layout = m_tree.layout(m_grid); }

    void forget(WindowId);
    void addCommands();
    void addMappings();
    void updateCursor(std::int64_t);
    void showResult(const CommandResult&);
    void mapKeyHelp();
    void afterInput();
    bool whichKeyKey(const KeyEvent&, std::int64_t now);
    std::int64_t whichKeyDeadline() const; // -1 when no sequence is waiting for it
    bool bufferKey(const KeyEvent&);
    bool clipboardKey(const KeyEvent&);
    bool textInputOpen();
    bool passesThrough(const KeyEvent&) const;
    void syncExplorer();
    void initMenu();
    void updateMenu();
    void runCommand(std::string_view line);
    void drawTextPopup(Canvas&, const CellMetrics&) const;

    LayoutTree m_tree;
    WindowId m_focused = 1;
    WindowId m_previous = kNoWindow; // <C-w>p
    Rect m_area;                     // the windows' pixel area, from the last frame
    int m_cellW = 1, m_cellH = 1;

    struct Drag {
        std::size_t separator = 0;
        SplitAxis axis = SplitAxis::Vertical;
        int last = 0; // cell (column or row) the pointer was last applied at
    };

    std::optional<Drag> m_drag; // a separator being dragged with the mouse
    CellRect m_grid{0, 0, 80, 24};
    Layout m_layout;
    std::vector<WindowView> m_views;
    WorkspaceOptions m_options;
    CommandRegistry m_registry;
    ModalInput m_input;
    std::unique_ptr<TextBackend> m_text;
    std::map<WindowId, std::shared_ptr<TextBuffer>> m_texts;
    std::map<WindowId, std::shared_ptr<Buffer>> m_buffers;
    std::vector<std::shared_ptr<Buffer>> m_sidebar;
    std::size_t m_sidebarIndex = 0;

    struct Page {
        std::string name, center, right;
        int rightWidth = 38;
        bool sizePending = false;
        LayoutTree tree;
        WindowId focus = 1, previous = kNoWindow, explorer = kNoWindow, lastText = kNoWindow;
        std::map<WindowId, std::shared_ptr<Buffer>> buffers;
        std::map<WindowId, std::shared_ptr<TextBuffer>> texts;
    };

    std::vector<Page> m_pages;
    std::optional<WorkspaceLayout> m_declaration;
    std::size_t m_explorerSlot = 0;
    std::size_t sidebarSlot(std::size_t index) const;
    std::size_t sidebarAt(std::size_t slot) const;
    std::size_t m_page = 0;
    std::vector<Rect> m_pageRects;
    void swapPage(Page&);
    void drawWorkspaceTabs(Canvas&);
    std::vector<std::string> m_sidebarTypes;
    void setupSidebar();
    CommandResult selectSidebar(std::size_t index);
    void drawTabs(Canvas& canvas, WindowView& view) const;
    MenuBar m_bar;
    MenuBarState m_menuState;
    MenuBarLayout m_menuLayout;
    std::function<CommandResult()> m_configLoader;
    CursorBlink m_blink;
    TextCursor m_lastCursor;
    Mode m_lastMode = Mode::Normal;
    WindowId m_lastFocus = kNoWindow;
    std::int64_t m_now = 0;
    std::string m_backendMessage;
    bool m_reloadPending = false, m_quit = false;
    Clipboard m_clipboard;
    bool m_registerPending = false; // <C-r> typed in a line: the register comes next
    KeyHelp m_help;
    KeyHelpLayout m_helpLayout;
    WhichKey m_wk;
    WhichKeyLayout m_wkLayout;
    int m_wkCount = 0;     // the count typed before the prefix
    std::string m_helpLhs; // the leader the popup and explorer keys were mapped with
    std::map<std::string, BufferFactory, std::less<>> m_factories;
    std::unique_ptr<FileTree> m_files; // the one explorer's tree, kept while it is closed
    WindowId m_explorer = kNoWindow;
    WindowId m_lastText = kNoWindow; // where the explorer opens files
};

} // namespace kr::ui
