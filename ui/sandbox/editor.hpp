#pragma once

#include "vimkorin/file_tree.hpp"
#include "vimkorin/key_help.hpp"
#include "vimkorin/layout_tree.hpp"
#include "vimkorin/lua/runtime.hpp"
#include "vimkorin/modal_input.hpp"
#include "vimkorin/neovim/session.hpp"
#include "vimkorin/showcase.hpp"
#include "vimkorin/split_view.hpp"
#include "vimkorin/text_view.hpp"

#include <filesystem>
#include <map>
#include <memory>

namespace vimkorin {

class Editor {
public:
    explicit Editor(std::string config, std::string file = {}, neovim::SessionOptions options = {});
    ModalInput& input() { return input_; }
    bool quit() const { return quit_; }
    std::size_t window_count() const { return tree_.window_count(); }
    std::shared_ptr<TextBuffer> current_text() const;
    void key(const KeyEvent&, std::int64_t now_ms);
    bool tick(std::int64_t now_ms);
    std::int64_t next_deadline(const Theme&, std::int64_t now_ms) const;
    // Whether the text cursor is drawn at `now_ms` (the Insert block blinks).
    bool cursor_visible(const Theme&, std::int64_t now_ms) const;
    void build_frame(Canvas&, int width, int height);
    CommandResult request_quit(bool force = false);
    // The keymap popup (<leader>? or :Keymaps).
    void open_key_help();
    const KeyHelp& key_help() const { return help_; }
    // The file explorer: a full-height window at the left (:Explore, <leader>e).
    CommandResult explore(std::string dir = {}, bool take_focus = true);
    CommandResult toggle_explorer();
    // Opens `path` in the last focused text window (made if there is none).
    CommandResult open_file(const std::filesystem::path& path);
    // The component showcase in a new window (:Showcase).
    CommandResult showcase();
    WindowId focused_window() const { return focused_; }
    bool is_explorer(WindowId id) const;
    const FileTree* files() const { return files_.get(); }
private:
    CommandResult focus(WindowId);
    CommandResult split(SplitAxis, std::string_view path = {});
    CommandResult close(bool force = false);
    CommandResult only(bool force = false);
    CommandResult wincmd(std::string_view, int count);
    void add_commands();
    void add_mappings();
    void load_config();
    void update_cursor(std::int64_t);
    void show_result(const CommandResult&);
    void map_key_help();
    bool pane_key(const KeyEvent&);
    void sync_explorer();
    void draw_panes(Canvas&, const std::vector<WindowView>&);

    LayoutTree tree_;
    WindowId focused_ = 1;
    CellRect grid_{0, 0, 80, 24};
    Layout layout_;
    CommandRegistry registry_;
    ModalInput input_{registry_};
    std::string config_;
    std::unique_ptr<neovim::Session> session_;
    std::map<WindowId, std::shared_ptr<TextBuffer>> buffers_;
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
