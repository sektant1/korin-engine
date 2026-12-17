#pragma once

#include "vimkorin/file_tree.hpp"
#include "vimkorin/key_help.hpp"
#include "vimkorin/layout_tree.hpp"
#include "vimkorin/lua/runtime.hpp"
#include "vimkorin/menu_bar.hpp"
#include "vimkorin/modal_input.hpp"
#include "vimkorin/neovim/session.hpp"
#include "vimkorin/showcase.hpp"
#include "vimkorin/split_view.hpp"
#include "vimkorin/text_view.hpp"
#include "vimkorin/which_key.hpp"

#include <filesystem>
#include <map>
#include <memory>
#include <optional>

namespace vimkorin {

class Editor {
public:
    explicit Editor(std::string config, std::string file = {}, neovim::SessionOptions options = {});
    ModalInput& input() { return input_; }
    bool quit() const { return quit_; }
    std::size_t window_count() const { return tree_.window_count(); }
    std::shared_ptr<TextBuffer> current_text() const;
    void key(const KeyEvent&, std::int64_t now_ms);
    void mouse(const MouseEvent&, std::int64_t now_ms);
    bool tick(std::int64_t now_ms);
    std::int64_t next_deadline(const Theme&, std::int64_t now_ms) const;
    // Whether the text cursor is drawn at `now_ms` (the Insert block blinks).
    bool cursor_visible(const Theme&, std::int64_t now_ms) const;
    void build_frame(Canvas&, int width, int height);
    CommandResult request_quit(bool force = false);
    // The keymap popup (<leader>? or :Keymaps).
    void open_key_help();
    const KeyHelp& key_help() const { return help_; }
    // The which-key popup: the keys that can follow `prefix` (Normal mode). Opens by
    // itself once a sequence has been pending for kWhichKeyDelayMs, and on <leader>?.
    void open_which_key(std::vector<KeyEvent> prefix, int count = 0);
    const WhichKey& which_key() const { return wk_; }
    const MenuBar& menu_bar() const { return bar_; }
    const MenuBarState& menu_state() const { return menu_state_; }
    // The file explorer: a full-height window at the left (:Explore, <leader>e).
    CommandResult explore(std::string dir = {}, bool take_focus = true);
    CommandResult toggle_explorer();
    // Opens `path` in the last focused text window (made if there is none).
    CommandResult open_file(const std::filesystem::path& path);
    // The component showcase in a new window (:Showcase).
    CommandResult showcase();
    WindowId focused_window() const { return focused_; }
    const Layout& layout() const { return layout_; }
    bool is_explorer(WindowId id) const;
    const FileTree* files() const { return files_.get(); }
private:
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
    void add_commands();
    void add_mappings();
    void load_config();
    void update_cursor(std::int64_t);
    void show_result(const CommandResult&);
    void map_key_help();
    bool which_key_key(const KeyEvent&, std::int64_t now);
    std::int64_t which_key_deadline() const;  // -1 when no sequence is waiting for it
    bool pane_key(const KeyEvent&);
    void sync_explorer();
    void draw_panes(Canvas&, const std::vector<WindowView>&);
    void init_menu();
    void update_menu();
    void run_command(std::string_view line);

    LayoutTree tree_;
    WindowId focused_ = 1;
    WindowId previous_ = kNoWindow;  // <C-w>p
    Rect area_;                      // the windows' pixel area, from the last frame
    int cell_w_ = 1, cell_h_ = 1;
    struct Drag {
        std::size_t separator = 0;
        SplitAxis axis = SplitAxis::vertical;
        int last = 0;  // cell (column or row) the pointer was last applied at
    };
    std::optional<Drag> drag_;       // a separator being dragged with the mouse
    CellRect grid_{0, 0, 80, 24};
    Layout layout_;
    CommandRegistry registry_;
    ModalInput input_{registry_};
    std::string config_;
    std::unique_ptr<neovim::Session> session_;
    std::map<WindowId, std::shared_ptr<TextBuffer>> buffers_;
    MenuBar bar_;
    MenuBarState menu_state_;
    MenuBarLayout menu_layout_;
    std::unique_ptr<lua::Runtime> lua_;
    CursorBlink blink_;
    TextCursor last_cursor_;
    Mode last_mode_ = Mode::normal;
    WindowId last_focus_ = kNoWindow;
    std::int64_t now_ = 0;
    std::string backend_message_;
    bool reload_pending_ = false, quit_ = false;
    KeyHelp help_;
    KeyHelpLayout help_layout_;
    WhichKey wk_;
    WhichKeyLayout wk_layout_;
    int wk_count_ = 0;  // the count typed before the prefix
    std::string help_lhs_;  // the leader the popup and explorer keys were mapped with

    // Windows that show something other than text.
    enum class PaneKind { explorer, showcase };
    struct Pane {
        PaneKind kind;
        ShowcaseState showcase;
        ShowcaseLayout showcase_layout;
    };
    std::map<WindowId, Pane> panes_;
    std::unique_ptr<FileTree> files_;  // the one explorer's tree
    WindowId last_text_ = kNoWindow;   // where the explorer opens files
};

}
