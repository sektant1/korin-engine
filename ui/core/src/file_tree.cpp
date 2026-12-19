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

std::vector<Entry> listDir(const fs::path& dir, bool showHidden) {
    std::vector<Entry> out;
    std::error_code ec;
    fs::directory_iterator it(dir, ec), end;
    for (; !ec && it != end; it.increment(ec)) {
        std::string name = it->path().filename().string();
        if (!showHidden && name.starts_with(".")) {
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

FileTree::FileTree(fs::path root, FileTreeOptions options) : m_root(std::move(root)), m_options(options) {
    readInto(0, m_root, 0);
}

const fs::path& FileTree::path(int item) const {
    return m_paths.at(static_cast<std::size_t>(item));
}

int FileTree::find(const fs::path& p) const {
    const auto it = std::find(m_paths.begin(), m_paths.end(), p);
    return it == m_paths.end() ? -1 : static_cast<int>(it - m_paths.begin());
}

void FileTree::readInto(std::size_t at, const fs::path& dir, int depth) {
    std::vector<TreeItem> items;
    std::vector<fs::path> paths;
    for (auto& e : listDir(dir, m_options.showHidden)) {
        items.push_back({e.dir ? e.name + "/" : e.name, depth, e.dir, false});
        paths.push_back(std::move(e.path));
    }
    const int oldSize = static_cast<int>(m_view.items.size());
    const auto off = static_cast<std::ptrdiff_t>(at);
    m_view.items.insert(m_view.items.begin() + off, items.begin(), items.end());
    m_paths.insert(m_paths.begin() + off, paths.begin(), paths.end());
    m_loaded.insert(m_loaded.begin() + off, items.size(), false);

    // Items at or after the insertion point moved down.
    const int n = static_cast<int>(items.size());
    for (int* i : {&m_view.cursor, &m_view.active}) {
        if (*i >= static_cast<int>(at) && *i < oldSize) {
            *i += n;
        }
    }
}

void FileTree::loadOpened() {
    for (std::size_t i = 0; i < m_view.items.size(); ++i) {
        if (m_view.items[i].folder && m_view.items[i].open && !m_loaded[i]) {
            m_loaded[i] = true;
            readInto(i + 1, m_paths[i], m_view.items[i].depth + 1);
        }
    }
}

FileTreeKeyResult FileTree::key(const KeyEvent& ev) {
    const TreeKeyResult r = treeViewKey(m_view, ev);
    loadOpened();
    // zR: every folder opens, so read them all, depth first, up to a cap (a build
    // folder can hold more files than anyone wants to scroll). Folders past the cap
    // stay closed.
    if (r.expandedAll) {
        for (std::size_t i = 0; i < m_view.items.size(); ++i) {
            auto& item = m_view.items[i];
            if (!item.folder || m_loaded[i]) {
                continue;
            }
            if (m_view.items.size() >= kFileTreeExpandCap) {
                item.open = false;
                continue;
            }
            m_loaded[i] = true;
            readInto(i + 1, m_paths[i], item.depth + 1); // children follow: visited next
            m_view.items[i].open = true;
        }
    }
    FileTreeKeyResult out;
    out.handled = r.handled;
    out.notFound = r.notFound;
    if (r.activated >= 0) {
        out.opened = path(r.activated);
    }
    return out;
}

void FileTree::setDirty(const fs::path& p, bool dirty) {
    if (const int i = find(p); i >= 0) {
        m_view.items[static_cast<std::size_t>(i)].dirty = dirty;
    }
}

void FileTree::refresh() {
    std::set<fs::path> open, dirty;
    for (std::size_t i = 0; i < m_view.items.size(); ++i) {
        if (m_view.items[i].open) {
            open.insert(m_paths[i]);
        }
        if (m_view.items[i].dirty) {
            dirty.insert(m_paths[i]);
        }
    }
    const auto valid = [&](int i) { return i >= 0 && i < static_cast<int>(m_paths.size()); };
    const fs::path cursor =
        valid(m_view.cursor) ? m_paths[static_cast<std::size_t>(m_view.cursor)] : fs::path{};
    const fs::path active =
        valid(m_view.active) ? m_paths[static_cast<std::size_t>(m_view.active)] : fs::path{};

    m_view.items.clear();
    m_paths.clear();
    m_loaded.clear();
    m_view.cursor = 0;
    m_view.active = -1;
    readInto(0, m_root, 0);
    // Open what was open, outermost first; each read can reveal deeper ones.
    for (std::size_t i = 0; i < m_view.items.size(); ++i) {
        if (m_view.items[i].folder && open.contains(m_paths[i])) {
            m_view.items[i].open = true;
            m_loaded[i] = true;
            readInto(i + 1, m_paths[i], m_view.items[i].depth + 1);
        }
        if (dirty.contains(m_paths[i])) {
            m_view.items[i].dirty = true;
        }
    }
    m_view.cursor = std::max(0, find(cursor));
    m_view.active = active.empty() ? -1 : find(active);
}

} // namespace kr::ui
