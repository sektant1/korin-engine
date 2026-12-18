#include "korin/ui/file_tree.h"

#include <algorithm>
#include <cctype>
#include <set>
#include <system_error>

namespace kr::ui {

namespace fs = std::filesystem;

namespace {

std::string lower(std::string s) {
    for (auto& c : s) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return s;
}

struct Entry {
    fs::path path;
    std::string name;
    bool dir;
};

std::vector<Entry> list_dir(const fs::path& dir, bool show_hidden) {
    std::vector<Entry> out;
    std::error_code ec;
    fs::directory_iterator it(dir, ec), end;
    for (; !ec && it != end; it.increment(ec)) {
        std::string name = it->path().filename().string();
        if (!show_hidden && name.starts_with(".")) {
            continue;
        }
        std::error_code dec;
        out.push_back({it->path(), std::move(name), it->is_directory(dec)});
    }
    std::sort(out.begin(), out.end(), [](const Entry& a, const Entry& b) {
        if (a.dir != b.dir) {
            return a.dir;
        }
        const auto la = lower(a.name), lb = lower(b.name);
        return la != lb ? la < lb : a.name < b.name;
    });
    return out;
}

} // namespace

FileTree::FileTree(fs::path root, FileTreeOptions options) : root_(std::move(root)), options_(options) {
    read_into(0, root_, 0);
}

const fs::path& FileTree::path(int item) const {
    return paths_.at(static_cast<std::size_t>(item));
}

int FileTree::find(const fs::path& p) const {
    const auto it = std::find(paths_.begin(), paths_.end(), p);
    return it == paths_.end() ? -1 : static_cast<int>(it - paths_.begin());
}

void FileTree::read_into(std::size_t at, const fs::path& dir, int depth) {
    std::vector<TreeItem> items;
    std::vector<fs::path> paths;
    for (auto& e : list_dir(dir, options_.show_hidden)) {
        items.push_back({e.dir ? e.name + "/" : e.name, depth, e.dir, false});
        paths.push_back(std::move(e.path));
    }
    const int old_size = static_cast<int>(view_.items.size());
    const auto off = static_cast<std::ptrdiff_t>(at);
    view_.items.insert(view_.items.begin() + off, items.begin(), items.end());
    paths_.insert(paths_.begin() + off, paths.begin(), paths.end());
    loaded_.insert(loaded_.begin() + off, items.size(), false);

    // Items at or after the insertion point moved down.
    const int n = static_cast<int>(items.size());
    for (int* i : {&view_.cursor, &view_.active}) {
        if (*i >= static_cast<int>(at) && *i < old_size) {
            *i += n;
        }
    }
}

void FileTree::load_opened() {
    for (std::size_t i = 0; i < view_.items.size(); ++i) {
        if (view_.items[i].folder && view_.items[i].open && !loaded_[i]) {
            loaded_[i] = true;
            read_into(i + 1, paths_[i], view_.items[i].depth + 1);
        }
    }
}

FileTreeKeyResult FileTree::key(const KeyEvent& ev) {
    const TreeKeyResult r = tree_view_key(view_, ev);
    load_opened();
    // zR: every folder opens, so read them all, depth first, up to a cap (a build
    // folder can hold more files than anyone wants to scroll). Folders past the cap
    // stay closed.
    if (r.expanded_all) {
        for (std::size_t i = 0; i < view_.items.size(); ++i) {
            auto& item = view_.items[i];
            if (!item.folder || loaded_[i]) {
                continue;
            }
            if (view_.items.size() >= kFileTreeExpandCap) {
                item.open = false;
                continue;
            }
            loaded_[i] = true;
            read_into(i + 1, paths_[i], item.depth + 1); // children follow: visited next
            view_.items[i].open = true;
        }
    }
    FileTreeKeyResult out;
    out.handled = r.handled;
    out.not_found = r.not_found;
    if (r.activated >= 0) {
        out.opened = path(r.activated);
    }
    return out;
}

void FileTree::set_dirty(const fs::path& p, bool dirty) {
    if (const int i = find(p); i >= 0) {
        view_.items[static_cast<std::size_t>(i)].dirty = dirty;
    }
}

void FileTree::refresh() {
    std::set<fs::path> open, dirty;
    for (std::size_t i = 0; i < view_.items.size(); ++i) {
        if (view_.items[i].open) {
            open.insert(paths_[i]);
        }
        if (view_.items[i].dirty) {
            dirty.insert(paths_[i]);
        }
    }
    const auto valid = [&](int i) { return i >= 0 && i < static_cast<int>(paths_.size()); };
    const fs::path cursor = valid(view_.cursor) ? paths_[static_cast<std::size_t>(view_.cursor)] : fs::path{};
    const fs::path active = valid(view_.active) ? paths_[static_cast<std::size_t>(view_.active)] : fs::path{};

    view_.items.clear();
    paths_.clear();
    loaded_.clear();
    view_.cursor = 0;
    view_.active = -1;
    read_into(0, root_, 0);
    // Open what was open, outermost first; each read can reveal deeper ones.
    for (std::size_t i = 0; i < view_.items.size(); ++i) {
        if (view_.items[i].folder && open.contains(paths_[i])) {
            view_.items[i].open = true;
            loaded_[i] = true;
            read_into(i + 1, paths_[i], view_.items[i].depth + 1);
        }
        if (dirty.contains(paths_[i])) {
            view_.items[i].dirty = true;
        }
    }
    view_.cursor = std::max(0, find(cursor));
    view_.active = active.empty() ? -1 : find(active);
}

} // namespace kr::ui
