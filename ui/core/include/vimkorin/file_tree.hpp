// File tree: a folder on disk as a TreeView, vim-korin's own explorer (no oil.nvim).
//
//   FileTree files("project/");
//   files.view().focused = true;
//   if (auto r = files.key(ev); r.handled && r.opened) open_file(*r.opened);
//   auto L = layout_tree_view(files.view(), rect, theme, metrics);
//   files.view().scroll = L.scroll;
//
// Folders come first, then files, each sorted by name ignoring case; folder names end
// in "/". A folder's entries are read the first time it opens. Hidden entries (names
// starting with ".") are left out unless asked for. Errors reading a folder leave it
// empty. `refresh()` reads the disk again and keeps open folders, cursor and active
// item by path.
#pragma once

#include "vimkorin/tree_view.hpp"

#include <filesystem>
#include <optional>
#include <vector>

namespace vimkorin {

// zR reads folders until the tree holds this many items.
inline constexpr std::size_t kFileTreeExpandCap = 5000;

struct FileTreeOptions {
    bool show_hidden = false;
};

struct FileTreeKeyResult {
    bool handled = false;
    std::optional<std::filesystem::path> opened;  // a file <CR> activated
    bool not_found = false;                       // a search or n/N found nothing
};

class FileTree {
public:
    explicit FileTree(std::filesystem::path root, FileTreeOptions options = {});

    const std::filesystem::path& root() const { return root_; }
    TreeView& view() { return view_; }
    const TreeView& view() const { return view_; }

    // Path of an item of view().items.
    const std::filesystem::path& path(int item) const;
    // Index of the item at `p`, if it has been read; -1 otherwise.
    int find(const std::filesystem::path& p) const;

    FileTreeKeyResult key(const KeyEvent& ev);
    // Marks a file `[+]` (unsaved in some buffer). Ignored if it isn't in the tree.
    void set_dirty(const std::filesystem::path& p, bool dirty);
    void refresh();

private:
    void read_into(std::size_t at, const std::filesystem::path& dir, int depth);
    void load_opened();

    std::filesystem::path root_;
    FileTreeOptions options_;
    TreeView view_;
    std::vector<std::filesystem::path> paths_;  // parallel to view_.items
    std::vector<bool> loaded_;                   // folders whose entries were read
};

}  // namespace vimkorin
