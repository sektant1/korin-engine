// File tree: a folder on disk as a TreeView, Korin UI's own explorer (no oil.nvim).
//
//   FileTree files("project/");
//   files.view().focused = true;
//   if (auto r = files.key(ev); r.handled && r.opened) openFile(*r.opened);
//   auto L = layoutTreeView(files.view(), rect, theme, metrics);
//   files.view().scroll = L.scroll;
//
// Folders come first, then files, each sorted by name ignoring case; folder names end
// in "/". A folder's entries are read the first time it opens. Hidden entries (names
// starting with ".") are left out unless asked for. Errors reading a folder leave it
// empty. `refresh()` reads the disk again and keeps open folders, cursor and active
// item by path.
#pragma once

#include "korin/ui/tree_view.h"

#include <filesystem>
#include <optional>
#include <vector>

namespace kr::ui {

// zR reads folders until the tree holds this many items.
inline constexpr std::size_t kFileTreeExpandCap = 5000;

struct FileTreeOptions {
    bool showHidden = false;
};

struct FileTreeKeyResult {
    bool handled = false;
    std::optional<std::filesystem::path> opened; // a file <CR> activated
    bool notFound = false;                       // a search or n/N found nothing
};

class FileTree {
  public:
    explicit FileTree(std::filesystem::path root, FileTreeOptions options = {});

    const std::filesystem::path& root() const { return m_root; }

    TreeView& view() { return m_view; }

    const TreeView& view() const { return m_view; }

    // Path of an item of view().items.
    const std::filesystem::path& path(int item) const;
    // Index of the item at `p`, if it has been read; -1 otherwise.
    int find(const std::filesystem::path& p) const;

    FileTreeKeyResult key(const KeyEvent& ev);
    // Marks a file `[+]` (unsaved in some buffer). Ignored if it isn't in the tree.
    void setDirty(const std::filesystem::path& p, bool dirty);
    void refresh();

  private:
    void readInto(std::size_t at, const std::filesystem::path& dir, int depth);
    void loadOpened();

    std::filesystem::path m_root;
    FileTreeOptions m_options;
    TreeView m_view;
    std::vector<std::filesystem::path> m_paths; // parallel to view_.items
    std::vector<bool> m_loaded;                 // folders whose entries were read
};

} // namespace kr::ui
