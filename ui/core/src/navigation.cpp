#include "korin/ui/workspace.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdio>

namespace kr::ui {
namespace fs = std::filesystem;

namespace {
std::string lower(std::string s) {
    for (char& c : s) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return s;
}
} // namespace

CommandResult
Workspace::configureNavigation(fs::path root, std::vector<ResourceRoute> routes, AssetCatalog catalog) {
    std::error_code ec;
    root = root.empty() ? fs::current_path(ec) : fs::absolute(root, ec);
    if (ec || !fs::is_directory(root, ec)) {
        return {false, "Invalid project root: " + root.string()};
    }
    std::map<std::string, ResourceRoute> next;
    for (const auto& route : routes) {
        const auto ext = lower(route.extension);
        if (!route.open || ext.size() < 2 || ext.front() != '.' || !next.emplace(ext, route).second) {
            return {false, "Invalid or duplicate extension: " + ext};
        }
        if (std::none_of(
                m_pages.begin() + 1, m_pages.end(), [&](auto& p) { return p.name == route.workspace; })) {
            return {false, "Unknown resource workspace: " + route.workspace};
        }
    }
    m_root = root.lexically_normal();
    m_routes = std::move(next);
    m_catalog = std::move(catalog);
    if (m_files) {
        m_files = std::make_unique<FileTree>(m_root);
    }
    enableFinder();
    m_registry.add("Open",
                   [this](const CommandArgs& a) { return openResource(a.args); },
                   {.help = "open a project resource"});
    m_registry.add("Back", [this](auto&) { return travel(false); }, {.help = "previous location"});
    m_registry.add("Forward", [this](auto&) { return travel(true); }, {.help = "next location"});
    m_registry.add("NextDocument", [this](auto&) { return document(1); });
    m_registry.add("PreviousDocument", [this](auto&) { return document(-1); });
    m_registry.add("CloseDocument", [this](auto& a) { return document(0, a.bang); });
    m_registry.add("NextSidebar", [this](auto&) {
        if (auto r = explore({}, false); !r.ok) {
            return r;
        }
        return selectSidebar(sidebarAt((sidebarSlot(m_sidebarIndex) + 1) % (m_sidebar.size() + 1)));
    });
    m_registry.add("PreviousSidebar", [this](auto&) {
        if (auto r = explore({}, false); !r.ok) {
            return r;
        }
        return selectSidebar(
            sidebarAt((sidebarSlot(m_sidebarIndex) + m_sidebar.size()) % (m_sidebar.size() + 1)));
    });
    m_input.map(Mode::Normal, "<M-Left>", [this](int) { return travel(false); }, "previous location");
    m_input.map(Mode::Normal, "<M-Right>", [this](int) { return travel(true); }, "next location");
    return {};
}

bool Workspace::hiddenDirty(WindowId keep) const {
    for (const auto& [id, docs] : m_hidden) {
        if (id != keep) {
            for (const auto& t : docs) {
                if (t->state().modified) {
                    return true;
                }
            }
        }
    }
    return false;
}

void Workspace::discardHidden() {
    for (auto& [id, docs] : m_hidden) {
        for (auto& t : docs) {
            m_text->close(*t, true);
        }
    }
    m_hidden.clear();
}

CommandResult Workspace::activateDocument(WindowId id, std::size_t index) {
    auto& docs = m_hidden.at(id);
    if (auto r = m_text->focus(*docs[index]); !r.ok) {
        return r;
    }
    docs.push_back(std::exchange(m_texts.at(id), docs[index]));
    docs.erase(docs.begin() + static_cast<std::ptrdiff_t>(index));
    return focus(id);
}

CommandResult Workspace::document(int delta, bool force) {
    auto t = currentText();
    if (!t) {
        return {false, "No text document"};
    }
    auto& docs = m_hidden[m_focused];
    if (docs.empty()) {
        if (delta) {
            return {false, "No other document"};
        }
        return t->command(force ? "enew!" : "enew");
    }
    auto before = currentVisit();
    if (delta == 0) {
        if (auto r = m_text->close(*t, force); !r.ok) {
            return r;
        }
        m_texts[m_focused] = docs.back();
        docs.pop_back();
        std::erase(m_back, before);
        std::erase(m_forward, before);
        return focus(m_focused);
    }
    if (auto r = activateDocument(m_focused, delta > 0 ? 0 : docs.size() - 1); !r.ok) {
        return r;
    }
    if (delta < 0) {
        std::rotate(docs.begin(), docs.end() - 1, docs.end());
    }
    recordVisit(before);
    return {};
}

Workspace::Visit Workspace::currentVisit() const {
    auto id = workWindow();
    const auto& p = m_pages[m_page];
    if (m_page && isExplorer(m_focused)) {
        id = p.right.empty() ? 1 : 2;
    }
    Visit v{p.name, id, {}};
    if (auto t = text(id)) {
        v.path = t->state().path;
    } else if (auto it = m_assets.find(p.name); it != m_assets.end()) {
        v.path = it->second;
    }
    return v;
}

void Workspace::recordVisit(const Visit& before) {
    if (!m_finderMode || before == currentVisit()) {
        return;
    }
    if (m_back.empty() || m_back.back() != before) {
        m_back.push_back(before);
    }
    if (m_back.size() > 100) {
        m_back.erase(m_back.begin());
    }
    m_forward.clear();
}

CommandResult Workspace::travel(bool forward) {
    auto& from = forward ? m_forward : m_back;
    auto& to = forward ? m_back : m_forward;
    if (from.empty()) {
        return {false, "No navigation history"};
    }
    auto before = currentVisit();
    auto target = from.back();
    auto result = target.path.empty() ? switchPage(target.page) : navigate(target.path);
    if (!result.ok) {
        return result;
    }
    if (m_tree.contains(target.window)) {
        focus(target.window);
    }
    to.push_back(before);
    from.pop_back();
    return {};
}

CommandResult Workspace::openResource(const fs::path& path) {
    if (!m_finderMode) {
        return openText(path);
    }
    if (path.empty()) {
        return {false, "Open needs a path"};
    }
    const auto before = currentVisit();
    auto result = navigate((m_root / path).lexically_normal());
    if (result.ok) {
        recordVisit(before);
    }
    return result;
}

CommandResult Workspace::navigate(const fs::path& path) {
    const auto before = m_pages[m_page].name;
    const auto savedFocus = m_focused;
    auto recent = m_recent;
    CommandResult result;
    auto route = m_routes.find(lower(path.extension().string()));
    if (route == m_routes.end()) {
        if (!m_text) {
            return {false, "No text backend"};
        }
        result = openText(path);
    } else {
        auto target = route->second;
        if (auto r = switchPage(target.workspace); !r.ok) {
            return r;
        }
        result = target.open(path);
        if (result.ok) {
            m_assets[target.workspace] = path;
            focus(m_pages[m_page].right.empty() ? 1 : 2);
        }
    }
    if (!result.ok) {
        switchPage(before);
        focus(savedFocus);
        m_recent = std::move(recent);
    }
    return result;
}

CommandResult Workspace::openInSplit(const fs::path& path, SplitAxis axis) {
    // Assets open in their workspace; only text splits.
    if (m_routes.contains(lower(path.extension().string()))) {
        return openResource(path);
    }
    if (!m_text) {
        return {false, "No text backend"};
    }
    const auto before = currentVisit();
    auto result = split(axis, (m_root / path).lexically_normal().string());
    if (result.ok) {
        recordVisit(before);
    }
    return result;
}

FinderItem Workspace::fileItem(const fs::path& path, int rank) const {
    const auto relative = path.lexically_relative(m_root).generic_string();
    auto it = m_routes.find(lower(path.extension().string()));
    const std::string dest = it == m_routes.end() ? "Editor" : it->second.workspace;
    const bool dirty = m_catalog.dirty && m_catalog.dirty(path);
    const auto slash = relative.rfind('/');
    std::string preview = "folder  " +
                          (slash == std::string::npos ? std::string(".") : relative.substr(0, slash)) +
                          "\nopens in " + dest;
    std::error_code ec;
    if (const auto size = fs::file_size(path, ec); !ec) {
        const char* units[] = {"B", "KB", "MB", "GB"};
        double n = static_cast<double>(size);
        int u = 0;
        for (; n >= 1024 && u < 3; ++u) {
            n /= 1024;
        }
        char buf[32];
        std::snprintf(buf, sizeof buf, u ? "%.1f %s" : "%.0f %s", n, units[u]);
        preview += "\nsize    " + std::string(buf);
    }
    // the right column: [+] for unsaved, else the workspace an asset opens in
    FinderItem item{path.string(),
                    relative,
                    dirty                  ? "+"
                    : it == m_routes.end() ? ""
                                           : dest,
                    preview,
                    true,
                    rank};
    if (rank == 0) {
        item.rank = static_cast<int>(std::count(relative.begin(), relative.end(), '/')) + 1;
    }
    return item;
}

std::vector<FinderItem> Workspace::fileItems() const {
    std::vector<FinderItem> result;
    std::unordered_set<std::string> seen;
    // open documents first: unsaved ones on top
    auto add = [&](const fs::path& path, bool open, bool dirty) {
        if (path.empty()) {
            return;
        }
        auto full = (m_root / path).lexically_normal();
        if (!seen.insert(full.string()).second) {
            return;
        }
        auto item = fileItem(full, dirty ? -2 : open ? -1 : 0);
        if (dirty) {
            item.detail = "+";
        } else if (open && item.detail.empty()) {
            item.detail = "open";
        }
        result.push_back(std::move(item));
    };
    for (const auto& [id, t] : m_page ? m_pages.front().texts : m_texts) {
        add(t->state().path, true, t->state().modified);
    }
    for (const auto& [id, docs] : m_hidden) {
        for (const auto& t : docs) {
            add(t->state().path, true, t->state().modified);
        }
    }
    for (const auto& [page, path] : m_assets) {
        add(path, true, false);
    }
    if (m_catalog.paths) {
        for (const auto& path : m_catalog.paths()) {
            add(path, false, false);
        }
    }
    return result;
}

bool Workspace::scanning() const {
    return m_dir != fs::directory_iterator{} || !m_dirs.empty() || m_cacheAt < m_fileCache.size();
}

// Breadth first, 128 entries per call: the root's files arrive before deep ones and the
// tree is never walked on draw.
bool Workspace::scanFiles() {
    std::vector<FinderItem> batch;
    std::error_code ec;
    // At most 2 ms or 512 entries per tick, so a large tree never costs a frame.
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(2);
    // first the last listing, in blocks: shown at once without a long first frame
    const bool fromCache = m_cacheAt < m_fileCache.size();
    for (int i = 0; i < 2048 && m_cacheAt < m_fileCache.size(); ++i, ++m_cacheAt) {
        if (m_listed.insert(m_fileCache[m_cacheAt].id).second) {
            batch.push_back(m_fileCache[m_cacheAt]);
        }
    }
    for (int i = 0;
         !fromCache && i < 512 && scanning() && (i % 32 || std::chrono::steady_clock::now() < deadline);
         ++i) {
        if (m_dir == fs::directory_iterator{}) {
            m_dir = fs::directory_iterator(m_dirs.front(), fs::directory_options::skip_permission_denied, ec);
            m_dirs.pop_front();
            if (ec) {
                m_dir = {};
                ec.clear();
            }
            continue;
        }
        const auto entry = *m_dir;
        const auto name = entry.path().filename().string();
        const bool skip = skipped(name) || entry.is_symlink(ec);
        if (!skip && entry.is_directory(ec)) {
            m_dirs.push_back(entry.path());
        } else if (!skip && entry.is_regular_file(ec)) {
            auto item = fileItem(entry.path());
            m_scanned.push_back(item);
            if (m_listed.insert(item.id).second) {
                batch.push_back(std::move(item));
            }
        }
        m_dir.increment(ec);
        if (ec) {
            m_dir = {};
        }
    }
    m_finder.busy = scanning();
    if (!scanning()) {
        m_fileCache = std::exchange(m_scanned, {});
        m_cacheAt = m_fileCache.size();
    } // the next open shows it at once
    if (!batch.empty()) {
        showResult(m_finder.append(std::move(batch)));
    }
    return true;
}
} // namespace kr::ui
