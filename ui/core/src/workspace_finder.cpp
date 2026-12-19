#include "korin/ui/key_notation.h"
#include "korin/ui/workspace.h"

#include <algorithm>

namespace kr::ui {
namespace {
bool contains(Rect r, MouseEvent e) {
    return e.x >= r.x && e.x < r.right() && e.y >= r.y && e.y < r.bottom();
}
} // namespace

CommandResult Workspace::showView(std::string_view type) {
    if (auto r = focusBuffer(type); r.ok) {
        return r;
    }
    for (const auto& p : m_pages) {
        if (p.center != type && p.right != type) {
            continue;
        }
        if (auto r = showWorkspaceTab(p.name); !r.ok) {
            return r;
        }
        return focusBuffer(type);
    }
    return {false, "Unavailable view: " + std::string(type)};
}

CommandResult Workspace::registerFinder(FinderScope scope) {
    if (scope.id.empty() || scope.label.empty() || !scope.snapshot || !scope.confirm ||
        std::any_of(m_scopes.begin(), m_scopes.end(), [&](auto& s) { return s.id == scope.id; })) {
        return {false, "Invalid or duplicate finder scope: " + scope.id};
    }
    m_scopes.push_back(std::move(scope));
    return {};
}

void Workspace::enableFinder() {
    if (m_finderMode) {
        return;
    }
    m_finderMode = true;
    m_pageRects.clear();
    auto custom = std::exchange(m_scopes, {});
    registerFinder(
        {"workspaces",
         "Workspaces",
         [this] {
             std::vector<FinderItem> items;
             auto add = [&](const Page& p) {
                 const auto detail = p.name == workspaceTab()                          ? "current"
                                     : !m_recent.empty() && p.name == m_recent.front() ? "previous"
                                                                                       : "";
                 items.push_back(
                     {p.name, p.name, detail, p.center.empty() ? "Text editor" : p.center + "\n" + p.right});
             };
             for (const auto& name : m_recent) {
                 for (const auto& p : m_pages) {
                     if (p.name == name && name != workspaceTab()) {
                         add(p);
                     }
                 }
             }
             for (const auto& p : m_pages) {
                 if (p.name != workspaceTab() &&
                     std::find(m_recent.begin(), m_recent.end(), p.name) == m_recent.end()) {
                     add(p);
                 }
             }
             add(m_pages[m_page]);
             return items;
         },
         [this](auto id) { return showWorkspaceTab(id); }});
    registerFinder(
        {"files",
         "Files",
         [this] { return fileItems(); },
         [this](auto id) { return openFile(std::string(id)); },
         {{{U'v', ModCtrl},
           "vsplit",
           [this](std::string_view id) { return openInSplit(std::string(id), SplitAxis::Vertical); }},
          {{U'x', ModCtrl}, "split", [this](std::string_view id) {
               return openInSplit(std::string(id), SplitAxis::Horizontal);
           }}}});
    registerFinder({"actions",
                    "Actions",
                    [this] { return actionItems(); },
                    [this](auto id) { return m_registry.run(id); }});
    for (auto& s : custom) {
        registerFinder(std::move(s));
    }
    m_registry.add(
        "Find",
        [this](const CommandArgs& a) { return openFinder(a.args.empty() ? "workspaces" : a.args); },
        {.help = "find workspaces, files or actions"});
    mapFinder();
}

std::vector<FinderItem> Workspace::actionItems() const {
    std::vector<FinderItem> result;
    for (const auto& a : effectiveActions(m_actions, m_actionSettings)) {
        result.push_back({a.name,
                          a.label,
                          a.keys.empty() ? "action" : a.keys,
                          ":" + a.name + (a.help.empty() ? "" : "\n" + a.help)});
    }
    for (auto info : m_registry.list()) {
        if (!info->name.empty() && info->name.front() >= 'A' && info->name.front() <= 'Z' &&
            info->name != "Find" && info->owner != &m_actions) {
            result.push_back({info->name, info->name, "command", info->help});
        }
    }
    return result;
}

void Workspace::mapFinder() {
    m_input.unmapOwnedBy(&m_finder);
    const std::string keys[] = {"<leader><leader>", "<leader>f", "<leader>a"};
    for (std::size_t i = 0; i < 3; ++i) {
        if (m_input.keymap(Mode::Normal)->find(parseKeys(keys[i], m_input.options().leader))) {
            continue;
        }
        m_input.map(Mode::Normal,
                    keys[i],
                    KeyAction{{},
                              [this, i](int) { return openFinder(m_scopes[i].id); },
                              "find " + m_scopes[i].id,
                              &m_finder});
    }
}

CommandResult Workspace::openFinder(std::string_view scope) {
    if (m_input.mode() != Mode::Normal || m_input.consoleOpen() || m_help.open || m_wk.open ||
        m_menuState.isOpen()) {
        return {false, "Finder needs Normal mode"};
    }
    for (std::size_t i = 0; i < m_scopes.size(); ++i) {
        if (m_scopes[i].id != scope) {
            continue;
        }
        Finder next;
        auto snapshot = m_scopes[i].snapshot();
        m_dirs.clear();
        m_dir = {};
        m_listed.clear();
        m_scanned.clear();
        if (scope == "files" && !m_catalog.paths) {
            for (const auto& item : snapshot) {
                m_listed.insert(item.id);
            }
            m_cacheAt = 0; // the cached listing streams in over the next ticks, then a rescan
            m_dirs.push_back(m_root);
        }
        if (auto r = next.reset(std::move(snapshot)); !r.ok) {
            return r;
        }
        next.busy = scanning();
        m_input.cancelPending();
        m_drag.reset();
        m_finderScope = i;
        m_finder = std::move(next);
        return {};
    }
    return {false, "Unknown finder: " + std::string(scope)};
}

void Workspace::confirmFinder(int alternate) {
    if (!m_finder.selected()) {
        return;
    }
    const auto id = m_finder.selectedId();
    const auto scope = m_scopes[*m_finderScope];
    m_finderScope.reset();
    m_dirs.clear();
    m_cacheAt = m_fileCache.size();
    m_dir = {};
    auto items = scope.snapshot();
    std::error_code ec;
    const bool disk = scope.id == "files" && !m_catalog.paths && std::filesystem::is_regular_file(id, ec);
    if (!disk &&
        std::count_if(items.begin(), items.end(), [&](const auto& item) { return item.id == id; }) != 1) {
        showResult({false, "Unavailable result: " + id});
        return;
    }
    showResult(alternate < 0 ? scope.confirm(id)
                             : scope.alternates[static_cast<std::size_t>(alternate)].confirm(id));
}

void Workspace::finderKey(KeyEvent e) {
    const auto& alternates = m_scopes[*m_finderScope].alternates;
    for (std::size_t i = 0; i < alternates.size(); ++i) {
        if (alternates[i].key.key == e.key && alternates[i].key.mods == e.mods) {
            confirmFinder(static_cast<int>(i));
            return;
        }
    }
    if (e.key == key::kEscape) {
        m_finderScope.reset();
    } else if (e.key == key::kEnter) {
        confirmFinder();
    } else if (e.key == key::kTab) {
        const auto n = m_scopes.size();
        showResult(openFinder(m_scopes[(*m_finderScope + (e.mods & ModShift ? n - 1 : 1)) % n].id));
    } else if (e.key == key::kDown || (e.ctrlOnly() && (e.key == U'j' || e.key == U'n')) ||
               (e.mods == ModNone && e.key == U'J') || (e.mods == ModShift && e.key == U'j')) {
        m_finder.move(1);
    } else if (e.key == key::kUp || (e.ctrlOnly() && (e.key == U'k' || e.key == U'p')) ||
               (e.mods == ModNone && e.key == U'K') || (e.mods == ModShift && e.key == U'k')) {
        m_finder.move(-1);
    } else if (e.key == key::kBackspace) {
        m_finder.erase();
    } else if (e.mods == ModAlt && e.key >= U'0' && e.key <= U'9') {
        if (m_finder.pick(e.key == U'0' ? 10 : static_cast<int>(e.key - U'0'))) {
            confirmFinder();
        }
    } else if (e.mods == ModNone && e.key >= 32 && e.key < key::kNamed) {
        m_finder.type(e.key);
    }
}

void Workspace::finderMouse(MouseEvent e) {
    if (e.kind == MouseEvent::Kind::Wheel) {
        m_finder.move(-e.wheel);
    }
    if (e.kind != MouseEvent::Kind::Down || e.button != MouseButton::Left) {
        return;
    }
    if (!contains(m_finder.box, e)) {
        m_finderScope.reset();
        return;
    }
    for (auto [r, i] : m_finder.tabs) {
        if (contains(r, e)) {
            showResult(openFinder(m_scopes[i].id));
            return;
        }
    }
    if (m_finder.selectAt(e.x, e.y)) {
        confirmFinder();
    }
}
} // namespace kr::ui
