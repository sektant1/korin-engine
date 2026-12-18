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
Workspace::configure_navigation(fs::path root, std::vector<ResourceRoute> routes, AssetCatalog catalog) {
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
                pages_.begin() + 1, pages_.end(), [&](auto& p) { return p.name == route.workspace; })) {
            return {false, "Unknown resource workspace: " + route.workspace};
        }
    }
    root_ = root.lexically_normal();
    routes_ = std::move(next);
    catalog_ = std::move(catalog);
    if (files_) {
        files_ = std::make_unique<FileTree>(root_);
    }
    enable_finder();
    registry_.add("Open",
                  [this](const CommandArgs& a) { return open_resource(a.args); },
                  {.help = "open a project resource"});
    registry_.add("Back", [this](auto&) { return travel(false); }, {.help = "previous location"});
    registry_.add("Forward", [this](auto&) { return travel(true); }, {.help = "next location"});
    registry_.add("NextDocument", [this](auto&) { return document(1); });
    registry_.add("PreviousDocument", [this](auto&) { return document(-1); });
    registry_.add("CloseDocument", [this](auto& a) { return document(0, a.bang); });
    registry_.add("NextSidebar", [this](auto&) {
        if (auto r = explore({}, false); !r.ok) {
            return r;
        }
        return select_sidebar(sidebar_at((sidebar_slot(sidebar_index_) + 1) % (sidebar_.size() + 1)));
    });
    registry_.add("PreviousSidebar", [this](auto&) {
        if (auto r = explore({}, false); !r.ok) {
            return r;
        }
        return select_sidebar(
            sidebar_at((sidebar_slot(sidebar_index_) + sidebar_.size()) % (sidebar_.size() + 1)));
    });
    input_.map(Mode::normal, "<M-Left>", [this](int) { return travel(false); }, "previous location");
    input_.map(Mode::normal, "<M-Right>", [this](int) { return travel(true); }, "next location");
    return {};
}

bool Workspace::hidden_dirty(WindowId keep) const {
    for (const auto& [id, docs] : hidden_) {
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

void Workspace::discard_hidden() {
    for (auto& [id, docs] : hidden_) {
        for (auto& t : docs) {
            text_->close(*t, true);
        }
    }
    hidden_.clear();
}

CommandResult Workspace::activate_document(WindowId id, std::size_t index) {
    auto& docs = hidden_.at(id);
    if (auto r = text_->focus(*docs[index]); !r.ok) {
        return r;
    }
    docs.push_back(std::exchange(texts_.at(id), docs[index]));
    docs.erase(docs.begin() + static_cast<std::ptrdiff_t>(index));
    return focus(id);
}

CommandResult Workspace::document(int delta, bool force) {
    auto t = current_text();
    if (!t) {
        return {false, "No text document"};
    }
    auto& docs = hidden_[focused_];
    if (docs.empty()) {
        if (delta) {
            return {false, "No other document"};
        }
        return t->command(force ? "enew!" : "enew");
    }
    auto before = current_visit();
    if (delta == 0) {
        if (auto r = text_->close(*t, force); !r.ok) {
            return r;
        }
        texts_[focused_] = docs.back();
        docs.pop_back();
        std::erase(back_, before);
        std::erase(forward_, before);
        return focus(focused_);
    }
    if (auto r = activate_document(focused_, delta > 0 ? 0 : docs.size() - 1); !r.ok) {
        return r;
    }
    if (delta < 0) {
        std::rotate(docs.begin(), docs.end() - 1, docs.end());
    }
    record_visit(before);
    return {};
}

Workspace::Visit Workspace::current_visit() const {
    auto id = work_window();
    const auto& p = pages_[page_];
    if (page_ && is_explorer(focused_)) {
        id = p.right.empty() ? 1 : 2;
    }
    Visit v{p.name, id, {}};
    if (auto t = text(id)) {
        v.path = t->state().path;
    } else if (auto it = assets_.find(p.name); it != assets_.end()) {
        v.path = it->second;
    }
    return v;
}

void Workspace::record_visit(const Visit& before) {
    if (!finder_mode_ || before == current_visit()) {
        return;
    }
    if (back_.empty() || back_.back() != before) {
        back_.push_back(before);
    }
    if (back_.size() > 100) {
        back_.erase(back_.begin());
    }
    forward_.clear();
}

CommandResult Workspace::travel(bool forward) {
    auto& from = forward ? forward_ : back_;
    auto& to = forward ? back_ : forward_;
    if (from.empty()) {
        return {false, "No navigation history"};
    }
    auto before = current_visit();
    auto target = from.back();
    auto result = target.path.empty() ? switch_page(target.page) : navigate(target.path);
    if (!result.ok) {
        return result;
    }
    if (tree_.contains(target.window)) {
        focus(target.window);
    }
    to.push_back(before);
    from.pop_back();
    return {};
}

CommandResult Workspace::open_resource(const fs::path& path) {
    if (!finder_mode_) {
        return open_text(path);
    }
    if (path.empty()) {
        return {false, "Open needs a path"};
    }
    const auto before = current_visit();
    auto result = navigate((root_ / path).lexically_normal());
    if (result.ok) {
        record_visit(before);
    }
    return result;
}

CommandResult Workspace::navigate(const fs::path& path) {
    const auto before = pages_[page_].name;
    const auto saved_focus = focused_;
    auto recent = recent_;
    CommandResult result;
    auto route = routes_.find(lower(path.extension().string()));
    if (route == routes_.end()) {
        if (!text_) {
            return {false, "No text backend"};
        }
        result = open_text(path);
    } else {
        auto target = route->second;
        if (auto r = switch_page(target.workspace); !r.ok) {
            return r;
        }
        result = target.open(path);
        if (result.ok) {
            assets_[target.workspace] = path;
            focus(pages_[page_].right.empty() ? 1 : 2);
        }
    }
    if (!result.ok) {
        switch_page(before);
        focus(saved_focus);
        recent_ = std::move(recent);
    }
    return result;
}

CommandResult Workspace::open_in_split(const fs::path& path, SplitAxis axis) {
    // Assets open in their workspace; only text splits.
    if (routes_.contains(lower(path.extension().string()))) {
        return open_resource(path);
    }
    if (!text_) {
        return {false, "No text backend"};
    }
    const auto before = current_visit();
    auto result = split(axis, (root_ / path).lexically_normal().string());
    if (result.ok) {
        record_visit(before);
    }
    return result;
}

FinderItem Workspace::file_item(const fs::path& path, int rank) const {
    const auto relative = path.lexically_relative(root_).generic_string();
    auto it = routes_.find(lower(path.extension().string()));
    const std::string dest = it == routes_.end() ? "Editor" : it->second.workspace;
    const bool dirty = catalog_.dirty && catalog_.dirty(path);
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
                    dirty                 ? "+"
                    : it == routes_.end() ? ""
                                          : dest,
                    preview,
                    true,
                    rank};
    if (rank == 0) {
        item.rank = static_cast<int>(std::count(relative.begin(), relative.end(), '/')) + 1;
    }
    return item;
}

std::vector<FinderItem> Workspace::file_items() const {
    std::vector<FinderItem> result;
    std::unordered_set<std::string> seen;
    // open documents first: unsaved ones on top
    auto add = [&](const fs::path& path, bool open, bool dirty) {
        if (path.empty()) {
            return;
        }
        auto full = (root_ / path).lexically_normal();
        if (!seen.insert(full.string()).second) {
            return;
        }
        auto item = file_item(full, dirty ? -2 : open ? -1 : 0);
        if (dirty) {
            item.detail = "+";
        } else if (open && item.detail.empty()) {
            item.detail = "open";
        }
        result.push_back(std::move(item));
    };
    for (const auto& [id, t] : page_ ? pages_.front().texts : texts_) {
        add(t->state().path, true, t->state().modified);
    }
    for (const auto& [id, docs] : hidden_) {
        for (const auto& t : docs) {
            add(t->state().path, true, t->state().modified);
        }
    }
    for (const auto& [page, path] : assets_) {
        add(path, true, false);
    }
    if (catalog_.paths) {
        for (const auto& path : catalog_.paths()) {
            add(path, false, false);
        }
    }
    return result;
}

bool Workspace::scanning() const {
    return dir_ != fs::directory_iterator{} || !dirs_.empty() || cache_at_ < file_cache_.size();
}

// Breadth first, 128 entries per call: the root's files arrive before deep ones and the
// tree is never walked on draw.
bool Workspace::scan_files() {
    std::vector<FinderItem> batch;
    std::error_code ec;
    // At most 2 ms or 512 entries per tick, so a large tree never costs a frame.
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(2);
    // first the last listing, in blocks: shown at once without a long first frame
    const bool from_cache = cache_at_ < file_cache_.size();
    for (int i = 0; i < 2048 && cache_at_ < file_cache_.size(); ++i, ++cache_at_) {
        if (listed_.insert(file_cache_[cache_at_].id).second) {
            batch.push_back(file_cache_[cache_at_]);
        }
    }
    for (int i = 0;
         !from_cache && i < 512 && scanning() && (i % 32 || std::chrono::steady_clock::now() < deadline);
         ++i) {
        if (dir_ == fs::directory_iterator{}) {
            dir_ = fs::directory_iterator(dirs_.front(), fs::directory_options::skip_permission_denied, ec);
            dirs_.pop_front();
            if (ec) {
                dir_ = {};
                ec.clear();
            }
            continue;
        }
        const auto entry = *dir_;
        const auto name = entry.path().filename().string();
        const bool skip = skipped(name) || entry.is_symlink(ec);
        if (!skip && entry.is_directory(ec)) {
            dirs_.push_back(entry.path());
        } else if (!skip && entry.is_regular_file(ec)) {
            auto item = file_item(entry.path());
            scanned_.push_back(item);
            if (listed_.insert(item.id).second) {
                batch.push_back(std::move(item));
            }
        }
        dir_.increment(ec);
        if (ec) {
            dir_ = {};
        }
    }
    finder_.busy = scanning();
    if (!scanning()) {
        file_cache_ = std::exchange(scanned_, {});
        cache_at_ = file_cache_.size();
    } // the next open shows it at once
    if (!batch.empty()) {
        show_result(finder_.append(std::move(batch)));
    }
    return true;
}
} // namespace kr::ui
