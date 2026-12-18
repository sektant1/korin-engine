#include "korin/ui/key_notation.h"
#include "korin/ui/workspace.h"

#include <algorithm>

namespace kr::ui {
namespace {
bool contains(Rect r, MouseEvent e) {
    return e.x >= r.x && e.x < r.right() && e.y >= r.y && e.y < r.bottom();
}
} // namespace

CommandResult Workspace::show_view(std::string_view type) {
    if (auto r = focus_buffer(type); r.ok) {
        return r;
    }
    for (const auto& p : pages_) {
        if (p.center != type && p.right != type) {
            continue;
        }
        if (auto r = show_workspace_tab(p.name); !r.ok) {
            return r;
        }
        return focus_buffer(type);
    }
    return {false, "Unavailable view: " + std::string(type)};
}

CommandResult Workspace::register_finder(FinderScope scope) {
    if (scope.id.empty() || scope.label.empty() || !scope.snapshot || !scope.confirm ||
        std::any_of(scopes_.begin(), scopes_.end(), [&](auto& s) { return s.id == scope.id; })) {
        return {false, "Invalid or duplicate finder scope: " + scope.id};
    }
    scopes_.push_back(std::move(scope));
    return {};
}

void Workspace::enable_finder() {
    if (finder_mode_) {
        return;
    }
    finder_mode_ = true;
    page_rects_.clear();
    auto custom = std::exchange(scopes_, {});
    register_finder(
        {"workspaces",
         "Workspaces",
         [this] {
             std::vector<FinderItem> items;
             auto add = [&](const Page& p) {
                 const auto detail = p.name == workspace_tab()                       ? "current"
                                     : !recent_.empty() && p.name == recent_.front() ? "previous"
                                                                                     : "";
                 items.push_back(
                     {p.name, p.name, detail, p.center.empty() ? "Text editor" : p.center + "\n" + p.right});
             };
             for (const auto& name : recent_) {
                 for (const auto& p : pages_) {
                     if (p.name == name && name != workspace_tab()) {
                         add(p);
                     }
                 }
             }
             for (const auto& p : pages_) {
                 if (p.name != workspace_tab() &&
                     std::find(recent_.begin(), recent_.end(), p.name) == recent_.end()) {
                     add(p);
                 }
             }
             add(pages_[page_]);
             return items;
         },
         [this](auto id) { return show_workspace_tab(id); }});
    register_finder(
        {"files",
         "Files",
         [this] { return file_items(); },
         [this](auto id) { return open_file(std::string(id)); },
         {{{U'v', mod_ctrl},
           "vsplit",
           [this](std::string_view id) { return open_in_split(std::string(id), SplitAxis::vertical); }},
          {{U'x', mod_ctrl}, "split", [this](std::string_view id) {
               return open_in_split(std::string(id), SplitAxis::horizontal);
           }}}});
    register_finder({"actions",
                     "Actions",
                     [this] { return action_items(); },
                     [this](auto id) { return registry_.run(id); }});
    for (auto& s : custom) {
        register_finder(std::move(s));
    }
    registry_.add(
        "Find",
        [this](const CommandArgs& a) { return open_finder(a.args.empty() ? "workspaces" : a.args); },
        {.help = "find workspaces, files or actions"});
    map_finder();
}

std::vector<FinderItem> Workspace::action_items() const {
    std::vector<FinderItem> result;
    for (const auto& a : effective_actions(actions_, action_settings_)) {
        result.push_back({a.name,
                          a.label,
                          a.keys.empty() ? "action" : a.keys,
                          ":" + a.name + (a.help.empty() ? "" : "\n" + a.help)});
    }
    for (auto info : registry_.list()) {
        if (!info->name.empty() && info->name.front() >= 'A' && info->name.front() <= 'Z' &&
            info->name != "Find" && info->owner != &actions_) {
            result.push_back({info->name, info->name, "command", info->help});
        }
    }
    return result;
}

void Workspace::map_finder() {
    input_.unmap_owned_by(&finder_);
    const std::string keys[] = {"<leader><leader>", "<leader>f", "<leader>a"};
    for (std::size_t i = 0; i < 3; ++i) {
        if (input_.keymap(Mode::normal)->find(parse_keys(keys[i], input_.options().leader))) {
            continue;
        }
        input_.map(Mode::normal,
                   keys[i],
                   KeyAction{{},
                             [this, i](int) { return open_finder(scopes_[i].id); },
                             "find " + scopes_[i].id,
                             &finder_});
    }
}

CommandResult Workspace::open_finder(std::string_view scope) {
    if (input_.mode() != Mode::normal || input_.console_open() || help_.open || wk_.open ||
        menu_state_.is_open()) {
        return {false, "Finder needs Normal mode"};
    }
    for (std::size_t i = 0; i < scopes_.size(); ++i) {
        if (scopes_[i].id != scope) {
            continue;
        }
        Finder next;
        auto snapshot = scopes_[i].snapshot();
        dirs_.clear();
        dir_ = {};
        listed_.clear();
        scanned_.clear();
        if (scope == "files" && !catalog_.paths) {
            for (const auto& item : snapshot) {
                listed_.insert(item.id);
            }
            cache_at_ = 0; // the cached listing streams in over the next ticks, then a rescan
            dirs_.push_back(root_);
        }
        if (auto r = next.reset(std::move(snapshot)); !r.ok) {
            return r;
        }
        next.busy = scanning();
        input_.cancel_pending();
        drag_.reset();
        finder_scope_ = i;
        finder_ = std::move(next);
        return {};
    }
    return {false, "Unknown finder: " + std::string(scope)};
}

void Workspace::confirm_finder(int alternate) {
    if (!finder_.selected()) {
        return;
    }
    const auto id = finder_.selected_id();
    const auto scope = scopes_[*finder_scope_];
    finder_scope_.reset();
    dirs_.clear();
    cache_at_ = file_cache_.size();
    dir_ = {};
    auto items = scope.snapshot();
    std::error_code ec;
    const bool disk = scope.id == "files" && !catalog_.paths && std::filesystem::is_regular_file(id, ec);
    if (!disk &&
        std::count_if(items.begin(), items.end(), [&](const auto& item) { return item.id == id; }) != 1) {
        show_result({false, "Unavailable result: " + id});
        return;
    }
    show_result(alternate < 0 ? scope.confirm(id)
                              : scope.alternates[static_cast<std::size_t>(alternate)].confirm(id));
}

void Workspace::finder_key(KeyEvent e) {
    const auto& alternates = scopes_[*finder_scope_].alternates;
    for (std::size_t i = 0; i < alternates.size(); ++i) {
        if (alternates[i].key.key == e.key && alternates[i].key.mods == e.mods) {
            confirm_finder(static_cast<int>(i));
            return;
        }
    }
    if (e.key == key::escape) {
        finder_scope_.reset();
    } else if (e.key == key::enter) {
        confirm_finder();
    } else if (e.key == key::tab) {
        const auto n = scopes_.size();
        show_result(open_finder(scopes_[(*finder_scope_ + (e.mods & mod_shift ? n - 1 : 1)) % n].id));
    } else if (e.key == key::down || (e.ctrl_only() && (e.key == U'j' || e.key == U'n')) ||
               (e.mods == mod_none && e.key == U'J') || (e.mods == mod_shift && e.key == U'j')) {
        finder_.move(1);
    } else if (e.key == key::up || (e.ctrl_only() && (e.key == U'k' || e.key == U'p')) ||
               (e.mods == mod_none && e.key == U'K') || (e.mods == mod_shift && e.key == U'k')) {
        finder_.move(-1);
    } else if (e.key == key::backspace) {
        finder_.erase();
    } else if (e.mods == mod_alt && e.key >= U'0' && e.key <= U'9') {
        if (finder_.pick(e.key == U'0' ? 10 : static_cast<int>(e.key - U'0'))) {
            confirm_finder();
        }
    } else if (e.mods == mod_none && e.key >= 32 && e.key < key::named) {
        finder_.type(e.key);
    }
}

void Workspace::finder_mouse(MouseEvent e) {
    if (e.kind == MouseEvent::Kind::wheel) {
        finder_.move(-e.wheel);
    }
    if (e.kind != MouseEvent::Kind::down || e.button != MouseButton::left) {
        return;
    }
    if (!contains(finder_.box, e)) {
        finder_scope_.reset();
        return;
    }
    for (auto [r, i] : finder_.tabs) {
        if (contains(r, e)) {
            show_result(open_finder(scopes_[i].id));
            return;
        }
    }
    if (finder_.select_at(e.x, e.y)) {
        confirm_finder();
    }
}
} // namespace kr::ui
