#include "korin/ui/workspace.h"

#include "korin/ui/command_line.h"
#include "korin/ui/console.h"
#include "korin/ui/focus.h"
#include "korin/ui/key_notation.h"
#include "korin/ui/tree_view.h"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <set>
#include <sstream>

#include "exceptions.h"

namespace kr::ui {

namespace {

std::string_view trim(std::string_view s) {
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.front()))) {
        s.remove_prefix(1);
    }
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back()))) {
        s.remove_suffix(1);
    }
    return s;
}

bool sameCi(std::string_view a, std::string_view b) {
    return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(), [](char x, char y) {
               return std::tolower(static_cast<unsigned char>(x)) ==
                      std::tolower(static_cast<unsigned char>(y));
           });
}

std::vector<HelpKey> explorerHelp() {
    return {{"j k", "down / up"},
            {"gg G", "first / last item"},
            {"l h", "open / close the folder"},
            {"<CR>", "open the file or folder"},
            {"R", "reload from disk"},
            {"-", "parent folder"},
            {"za", "open / close the folder"},
            {"zM zR", "close / open every folder"},
            {"/", "search names"},
            {"n N", "next / previous match"}};
}

// Names for the key groups the which-key popup shows.
WhichKeyGroups whichKeyGroups(char32_t leader) {
    WhichKeyGroups g;
    g[{KeyEvent{U'w', ModCtrl}}] = "windows";
    g[{KeyEvent{leader}}] = "leader";
    g[{KeyEvent{U'g'}}] = "go";
    g[{KeyEvent{U'z'}}] = "folds";
    return g;
}

} // namespace

// The file explorer: the Workspace's FileTree in the window pinned at the left.
class Workspace::Explorer final : public Buffer {
  public:
    explicit Explorer(Workspace& ws) : m_ws(ws) {}

    std::string title() const override { return "explorer"; }

    std::string menu() const override { return "Files"; }

    std::vector<HelpKey> help() const override { return explorerHelp(); }

    StatusLine status() const override {
        StatusLine s;
        s.name = "[explorer] " + m_ws.m_files->root().filename().string() + "/";
        s.fields = {std::to_string(m_ws.m_files->view().items.size()) + " items"};
        return s;
    }

    bool key(const KeyEvent& key) override {
        FileTree& files = *m_ws.m_files;
        const TreeView& tree = files.view();
        if (key.mods == ModNone && key.key == U'R' && !tree.pendingZ && !tree.searching) {
            files.refresh();
            return true;
        }
        const bool wasSearching = tree.searching;
        const auto r = files.key(key);
        if (tree.searching) {
            m_ws.m_input.echo("/" + tree.search); // the pattern as it is typed
        } else if (r.notFound) {
            m_ws.m_input.echo("E486: Pattern not found: " + tree.search, false);
        } else if (wasSearching) {
            m_ws.m_input.echo("");
        }
        if (r.opened) {
            m_ws.showResult(m_ws.openResource(*r.opened));
        }
        return r.handled;
    }

    void draw(Canvas& canvas, Rect px, bool focused) override {
        m_ws.syncExplorer();
        canvas.fill(px, Token::Chrome); // a side panel
        FileTree& files = *m_ws.m_files;
        files.view().focused = focused;
        const auto l = layoutTreeView(files.view(), px, canvas.theme(), canvas.metrics());
        files.view().scroll = l.scroll;
        drawTreeView(canvas, l);
        if (files.view().items.empty()) { // say so instead of an empty panel
            const auto& m = canvas.metrics();
            const int x = px.x + m.cellW() * 2;
            canvas.text(x, px.y, m.cellH(), FontRole::Grid, Token::Muted, "(empty folder)");
            canvas.text(
                x, px.y + m.cellH(), m.cellH(), FontRole::Small, Token::Muted, "- parent · R refresh");
        }
    }

  private:
    Workspace& m_ws;
};

Workspace::Workspace(WorkspaceOptions options)
    : m_options(std::move(options)), m_input(m_registry, m_options.input) {
    m_layout = m_tree.layout(m_grid);
    m_pages.push_back(Page{"Editor"});
    addCommands();
    addMappings();
    initMenu();
    mapKeyHelp();
    addSettings();
}

Workspace::~Workspace() = default;

void Workspace::attachText(std::unique_ptr<TextBackend> backend) {
    discardHidden();
    for (auto& [id, view] : m_texts) {
        if (m_text) {
            m_text->close(*view, true);
        }
    }
    m_texts.clear();
    m_input.setTextBuffer(nullptr);
    m_text = std::move(backend);
    if (!m_text) {
        return;
    }
    if (m_tree.contains(m_focused) && !m_buffers.contains(m_focused)) {
        m_texts[m_focused] = m_text->createView();
        m_lastText = m_focused;
        m_input.setTextBuffer(currentText().get());
    }
    for (const auto* option : {"number", "relativenumber"}) { // settings made before the backend
        if (const auto* e = m_settings.find(std::string("Text.") + option); e && m_settings.changed(*e)) {
            setTextOption(option, std::get<bool>(m_settings.value(*e)));
        }
    }
}

void Workspace::setConfigLoader(std::function<CommandResult()> loader) {
    m_configLoader = std::move(loader);
}

CommandResult Workspace::reloadConfig() {
    CommandResult result;
    if (m_configLoader) {
        result = m_configLoader();
    }
    showResult(result);
    syncMenuBar(m_bar, m_registry);
    mapKeyHelp();
    if (m_finderMode) {
        mapFinder();
    }
    return result;
}

std::shared_ptr<TextBuffer> Workspace::currentText() const {
    return buffer(m_focused) ? nullptr : text(m_focused);
}

std::shared_ptr<TextBuffer> Workspace::text(WindowId id) const {
    const auto it = m_texts.find(id);
    return it == m_texts.end() ? nullptr : it->second;
}

Buffer* Workspace::buffer(WindowId id) const {
    if (isExplorer(id) && m_sidebarIndex) {
        return m_sidebar[m_sidebarIndex - 1].get();
    }
    const auto it = m_buffers.find(id);
    return it == m_buffers.end() ? nullptr : it->second.get();
}

void Workspace::showResult(const CommandResult& result) {
    if (!result.ok || !result.message.empty()) {
        m_input.echo(result.message, result.ok);
    }
}

// A key or command may have asked for a config reload: it runs once the key is done,
// never from inside the config's own callback.
void Workspace::afterInput() {
    if (!m_reloadPending) {
        return;
    }
    m_reloadPending = false;
    reloadConfig();
}

// <leader>? with the leader the config chose; mapped again after every config load.
void Workspace::mapKeyHelp() {
    if (!m_helpLhs.empty()) {
        m_input.unmap(Mode::Normal, m_helpLhs + "?");
        m_input.unmap(Mode::Normal, m_helpLhs + "e");
    }
    m_helpLhs = keyNotation({m_input.options().leader});
    m_input.map(
        Mode::Normal,
        m_helpLhs + "?",
        [this](int) {
            openWhichKey({KeyEvent{m_input.options().leader}});
            return CommandResult{};
        },
        "show the keys after the leader");
    m_input.map(
        Mode::Normal, m_helpLhs + "e", [this](int) { return toggleExplorer(); }, "toggle the file explorer");
}

void Workspace::openKeyHelp() {
    auto extra = modalInputBuiltinKeys();
    std::vector<std::pair<std::string, std::vector<HelpKey>>> groups{{"explorer", explorerHelp()}};
    for (const auto& tab : m_sidebar) {
        groups.emplace_back(tab->title(), tab->help());
    }
    for (const auto& [id, buffer] : m_buffers) {
        const auto title = buffer->title();
        if (std::none_of(groups.begin(), groups.end(), [&](const auto& g) { return g.first == title; })) {
            groups.emplace_back(title, buffer->help());
        }
    }
    for (const auto& [title, keys] : groups) {
        for (const auto& k : keys) {
            extra.push_back({"n", k.keys, title + ": " + k.desc});
        }
    }
    m_help.entries = keyHelpEntries(m_input, std::move(extra));
    // The catch-all <C-w> keys (unknown ones, <C-w><C-x> twins) have no description.
    std::erase_if(m_help.entries, [](const KeyHelpEntry& e) {
        return e.keys.starts_with("<C-w>") && e.desc == "<function>";
    });
    m_help.scroll = 0;
    m_help.pendingG = false;
    m_help.open = true;
}

void Workspace::openWhichKey(std::vector<KeyEvent> prefix, int count) {
    m_input.cancelPending();
    const auto* map = m_input.keymap(Mode::Normal);
    m_wk.items = map ? whichKeyItems(*map, prefix, whichKeyGroups(m_input.options().leader))
                     : std::vector<WhichKeyItem>{};
    // ? in the popup lists every keymap (:Keymaps), so it is not offered as a key.
    std::erase_if(m_wk.items, [](const WhichKeyItem& i) { return i.key == "?"; });
    if (m_wk.items.empty()) {
        m_wk.open = false;
        return;
    }
    m_wk.footExtra = "? all keymaps";
    m_wk.open = true;
    m_wkCount = count;
    m_wk.prefixText =
        (count > 0 ? std::to_string(count) : std::string()) +
        (prefix.size() == 1 && prefix[0].key == U' ' && prefix[0].mods == ModNone ? std::string("Space")
                                                                                  : keysNotation(prefix));
    if (const Buffer* b = buffer(m_focused)) {
        m_wk.title = b->title();
    } else if (const auto t = currentText(); t && !t->state().path.empty()) {
        m_wk.title = std::filesystem::path(t->state().path).filename().string();
    } else {
        m_wk.title = "[No Name]";
    }
    m_wk.prefix = std::move(prefix);
}

// While open the popup is modal: <Esc> closes it, <BS> goes up a level, a group key
// goes down one and any other key runs its mapping (or closes the popup).
bool Workspace::whichKeyKey(const KeyEvent& key, std::int64_t now) {
    if (!m_wk.open) {
        return false;
    }
    if (key.mods == ModNone && key.key == key::kEscape) {
        m_wk.open = false;
        return true;
    }
    if (key.mods == ModNone && key.key == key::kBackspace) {
        auto up = m_wk.prefix;
        up.pop_back();
        if (up.empty()) {
            m_wk.open = false;
        } else {
            openWhichKey(std::move(up), m_wkCount);
        }
        return true;
    }
    if (key.mods == ModNone && key.key == U'?') {
        m_wk.open = false;
        openKeyHelp();
        return true;
    }
    auto seq = m_wk.prefix;
    seq.push_back(key);
    const auto* map = m_input.keymap(Mode::Normal);
    if (map && map->hasLonger(seq) && !map->find(seq)) {
        openWhichKey(std::move(seq), m_wkCount);
        return true;
    }
    m_wk.open = false;
    if (!map || (!map->find(seq) && !map->hasLonger(seq))) {
        return true; // nothing there
    }
    // Typed again, count first; a sequence that is also a prefix resolves at once.
    for (char c : m_wkCount > 0 ? std::to_string(m_wkCount) : std::string()) {
        m_input.handle(KeyEvent{static_cast<char32_t>(c)}, now);
    }
    for (const auto& k : seq) {
        m_input.handle(k, now);
    }
    if (!m_input.pendingSequence().empty()) {
        m_input.tick(m_input.nextDeadline());
    }
    afterInput();
    return true;
}

std::int64_t Workspace::whichKeyDeadline() const {
    if (m_wk.open || m_help.open || m_input.mode() != Mode::Normal || m_input.consoleOpen() ||
        m_input.pendingSequence().empty() || m_menuState.isOpen()) {
        return -1;
    }
    return m_input.pendingSince() + kWhichKeyDelayMs;
}

// Keys for the focused Buffer, in Normal mode with no host sequence pending; anything
// it doesn't take goes on to ModalInput (`:`, <C-w>, <leader>...).
bool Workspace::bufferKey(const KeyEvent& key) {
    Buffer* b = buffer(m_focused);
    if (!b || m_input.mode() != Mode::Normal || m_input.consoleOpen() || !m_input.pendingKeys().empty()) {
        return false;
    }
    return b->key(key);
}

// A key a passthrough buffer left alone that no mapping or built-in Normal key wants.
bool Workspace::acceptsUnmappedKeys() const {
    const Buffer* b = buffer(m_focused);
    return b && b->passthrough() && m_input.mode() == Mode::Normal && !m_input.consoleOpen() &&
           !m_input.hostCommandActive() && m_input.pendingKeys().empty() && !m_help.open && !m_wk.open &&
           !m_menuState.isOpen() && !finderOpen();
}

bool Workspace::passesThrough(const KeyEvent& key) const {
    if (!acceptsUnmappedKeys()) {
        return false;
    }
    if (key.mods == ModNone && (key.key == U':' || key.key == U'`' || key.key == U'~')) {
        return false;
    }
    const auto* map = m_input.keymap(Mode::Normal);
    const std::vector<KeyEvent> seq{key};
    return !map || (!map->find(seq) && !map->hasLonger(seq));
}

bool Workspace::key(const KeyEvent& key, std::int64_t now) {
    tick(now);
    if (clipboardKey(key)) {
        afterInput();
        return true;
    }
    if (finderOpen()) {
        finderKey(key);
        afterInput();
        return true;
    }
    const bool sidebarFocus = !m_finderMode && isExplorer(m_focused) && !m_sidebar.empty();
    const bool reverse = m_finderMode && key.mods == (ModCtrl | ModShift);
    if (key.key == key::kTab && (key.mods == ModCtrl || reverse) && (m_pages.size() > 1 || sidebarFocus) &&
        m_input.mode() == Mode::Normal && !m_input.consoleOpen() && !m_input.hostCommandActive() &&
        !m_menuState.isOpen() && !m_help.open && m_input.pendingKeys().empty()) {
        if (sidebarFocus) {
            showResult(selectSidebar(sidebarAt((sidebarSlot(m_sidebarIndex) + 1) % (m_sidebar.size() + 1))));
        } else {
            showResult(showWorkspaceTab(
                m_pages[(m_page + (reverse ? m_pages.size() - 1 : 1)) % m_pages.size()].name));
        }
        return true;
    }
    if (whichKeyKey(key, now)) {
        tick(now);
        return true;
    }
    const bool menuKeys = m_menuState.isOpen() || (m_input.mode() == Mode::Normal && !m_input.consoleOpen() &&
                                                   !m_input.hostCommandActive() && !m_help.open);
    if (menuKeys) {
        const auto action = menuBarKey(m_bar, m_menuState, key);
        if (action.consumed) {
            if (!action.command.empty()) {
                runCommand(action.command);
            }
            tick(now);
            return true;
        }
    }
    if (keyHelpKey(m_help, key, m_helpLayout)) {
        return true; // the popup is modal
    }
    if (bufferKey(key)) {
        tick(now);
        return true;
    }
    if (passesThrough(key)) {
        return false;
    }
    m_input.handle(key, now);
    afterInput();
    tick(now);
    return true;
}

bool Workspace::mouse(const MouseEvent& ev, std::int64_t now) {
    // Motion without a drag only changes the menu bar's hover: it neither polls the text
    // backend nor asks the host for a frame unless that changes.
    if (ev.kind == MouseEvent::Kind::Move && !m_drag) {
        const auto before = m_menuState;
        const bool took = mouseEvent(ev, now, false);
        m_mouseChanged = before.open != m_menuState.open || before.selected != m_menuState.selected ||
                         before.hover != m_menuState.hover;
        return took;
    }
    m_mouseChanged = true;
    return mouseEvent(ev, now, true);
}

bool Workspace::mouseEvent(const MouseEvent& ev, std::int64_t now, bool poll) {
    if (poll) {
        tick(now);
    }
    if (finderOpen()) {
        finderMouse(ev);
        afterInput();
        return true;
    }
    if (m_finderMode && ev.kind == MouseEvent::Kind::Down && ev.button == MouseButton::Left &&
        ev.x >= m_workspaceButton.x && ev.x < m_workspaceButton.right() && ev.y >= m_workspaceButton.y &&
        ev.y < m_workspaceButton.bottom()) {
        showResult(openFinder());
        return true;
    }
    if (!m_menuState.isOpen() && (m_input.mode() != Mode::Normal || m_input.consoleOpen() ||
                                  m_input.hostCommandActive() || m_help.open)) {
        return true;
    }
    if (!m_drag) {
        const auto action = menuBarMouse(m_bar, m_menuState, m_menuLayout, ev);
        if (action.consumed) {
            if (!action.command.empty()) {
                runCommand(action.command);
            }
            if (poll) {
                tick(now);
            }
            return true;
        }
    }
    // Windows: a press on a separator starts a drag that resizes, a press in a window
    // focuses it.
    const auto cellAt = [&](SplitAxis axis) {
        return axis == SplitAxis::Vertical ? m_grid.col + (ev.x - m_area.x) / std::max(1, m_cellW)
                                           : m_grid.row + (ev.y - m_area.y) / std::max(1, m_cellH);
    };
    const auto inCells = [&](CellRect r) {
        const int col = m_grid.col + (ev.x - m_area.x) / std::max(1, m_cellW);
        const int row = m_grid.row + (ev.y - m_area.y) / std::max(1, m_cellH);
        return ev.x >= m_area.x && ev.y >= m_area.y && col >= r.col && col < r.right() && row >= r.row &&
               row < r.bottom();
    };
    // The pointer over the focused passthrough buffer belongs to the host.
    const auto hostOwns = [&] {
        const Buffer* b = buffer(m_focused);
        const WindowRect* w = m_layout.find(m_focused);
        return !m_drag && b && b->passthrough() && w && inCells(w->rect);
    };
    switch (ev.kind) {
    case MouseEvent::Kind::Down:
        if (ev.button != MouseButton::Left) {
            return !hostOwns();
        }
        for (std::size_t i = 0; i < m_pageRects.size(); ++i) {
            const auto r = m_pageRects[i];
            if (ev.x >= r.x && ev.x < r.right() && ev.y >= r.y && ev.y < r.bottom()) {
                showResult(showWorkspaceTab(m_pages[i].name));
                return true;
            }
        }
        for (const auto& v : m_views) {
            if (!isExplorer(v.id) || m_sidebar.empty() || v.cells.rows < 2 || ev.x < v.px.x ||
                ev.x >= v.px.right() || ev.y < v.px.y || ev.y >= v.px.y + m_cellH) {
                continue;
            }
            const auto n = m_sidebar.size() + 1;
            const auto index = (static_cast<std::size_t>(ev.x - v.px.x + 1) * n - 1) / v.px.w;
            showResult(selectSidebar(sidebarAt(index)));
            return true;
        }
        for (std::size_t i = 0; i < m_layout.separators.size(); ++i) {
            const auto& sep = m_layout.separators[i];
            if (!inCells(sep.rect)) {
                continue;
            }
            m_drag = Drag{i, sep.axis, cellAt(sep.axis)};
            return true;
        }
        if (hostOwns()) {
            return false;
        }
        for (const auto& w : m_layout.windows) {
            if (inCells(w.rect) && w.id != m_focused) {
                showResult(focus(w.id));
                break;
            }
        }
        if (hostOwns()) {
            return false;
        }
        if (auto* b = buffer(m_focused)) {
            b->mouse(ev);
        }
        break;
    case MouseEvent::Kind::Move:
        if (m_drag) {
            const int at = cellAt(m_drag->axis);
            if (at != m_drag->last && m_tree.dragSeparator(m_drag->separator, at - m_drag->last, m_grid)) {
                relayout();
                // Clamped moves leave the separator short of the pointer: follow it.
                const auto& sep = m_layout.separators[m_drag->separator].rect;
                m_drag->last = m_drag->axis == SplitAxis::Vertical ? sep.col : sep.row;
            }
        } else if (hostOwns()) {
            return false;
        }
        break;
    case MouseEvent::Kind::Up:
        if (!m_drag && hostOwns()) {
            return false;
        }
        m_drag.reset();
        break;
    case MouseEvent::Kind::Wheel:
        if (hostOwns()) {
            return false;
        }
        if (auto* b = buffer(m_focused)) {
            b->mouse(ev);
        }
        break;
    }
    if (poll) {
        tick(now);
    }
    return true;
}

void Workspace::runCommand(std::string_view line) {
    m_input.execute(line);
    afterInput();
}

void Workspace::updateCursor(std::int64_t now) {
    const auto text = currentText();
    if (!text) {
        return;
    }
    if (m_lastCursor != text->state().cursor || m_lastMode != m_input.mode() || m_lastFocus != m_focused) {
        m_blink.reset(now);
        m_lastCursor = text->state().cursor;
        m_lastMode = m_input.mode();
        m_lastFocus = m_focused;
    }
}

bool Workspace::tick(std::int64_t now) {
    m_now = now;
    // A sequence still waiting after kWhichKeyDelayMs opens the which-key popup, which
    // stops its timeout: quick typists never see it.
    const auto wkAt = whichKeyDeadline();
    if (wkAt >= 0 && now >= wkAt && wkAt < m_input.nextDeadline()) {
        openWhichKey(m_input.pendingSequence(), m_input.pendingCount());
        updateCursor(now);
        return true;
    }
    const auto deadline = m_input.nextDeadline();
    m_input.tick(now);
    bool changed = deadline >= 0 && deadline <= now;
    if (finderOpen() && scanning()) {
        changed |= scanFiles();
    }
    if (m_text && m_text->alive()) {
        detail::guarded(
            [&] {
                changed |= m_text->poll();
                if (auto text = currentText()) {
                    m_input.syncTextMode(text->state().mode);
                }
                const auto& message = m_text->message();
                if (!message.message.empty() && message.message != m_backendMessage) {
                    m_backendMessage = message.message;
                    showResult(message);
                }
            },
            [&](const char* what) {
                m_input.echo(what, false);
                m_input.setTextBuffer(nullptr);
                changed = true;
            });
    }
    updateCursor(now);
    return changed;
}

std::int64_t Workspace::nextDeadline(const Theme& theme, std::int64_t now) const {
    auto deadline = m_input.nextDeadline();
    auto include = [&](std::int64_t other) {
        if (other >= 0 && (deadline < 0 || other < deadline)) {
            deadline = other;
        }
    };
    include(m_blink.nextDeadline(theme, m_input.mode(), !m_input.consoleOpen(), now));
    include(whichKeyDeadline());
    if (finderOpen() && scanning()) {
        include(now + 1);
    }
    if (m_text && m_text->alive()) {
        include(now + 16);
    }
    return deadline;
}

bool Workspace::cursorVisible(const Theme& theme, std::int64_t now) const {
    return m_blink.visible(theme, m_input.mode(), !m_input.consoleOpen(), now);
}

CommandResult Workspace::focus(WindowId id) {
    if (id == kNoWindow) {
        return {};
    }
    if (auto view = text(id); view && m_text && !buffer(id)) {
        auto result = m_text->focus(*view);
        if (!result.ok) {
            return result;
        }
    }
    if (id != m_focused && m_tree.contains(m_focused)) {
        m_previous = m_focused;
    }
    m_focused = id;
    if (m_texts.contains(id)) {
        m_lastText = id;
    }
    m_input.setTextBuffer(currentText().get());
    updateCursor(m_now);
    return {};
}

WindowId Workspace::workWindow() const {
    if (!isExplorer(m_focused)) {
        return m_focused;
    }
    if (m_tree.contains(m_lastText)) {
        return m_lastText;
    }
    for (const WindowId id : m_tree.windows()) {
        if (!isExplorer(id)) {
            return id;
        }
    }
    return kNoWindow;
}

std::size_t Workspace::mainWindowCount() const {
    std::size_t n = 0;
    for (const WindowId id : m_tree.windows()) {
        n += isExplorer(id) ? 0 : 1;
    }
    return n;
}

WindowId Workspace::focusAfterClose(WindowId closing) const {
    if (m_previous != closing && m_tree.contains(m_previous) && !isExplorer(m_previous)) {
        return m_previous;
    }
    // The nearest window in tree order that isn't the explorer, else whatever is left.
    const auto order = m_tree.windows();
    const auto it = std::find(order.begin(), order.end(), closing);
    const auto at = static_cast<std::ptrdiff_t>(it - order.begin());
    for (std::ptrdiff_t d = 1; d < static_cast<std::ptrdiff_t>(order.size()); ++d) {
        for (const std::ptrdiff_t i : {at + d, at - d}) {
            if (i >= 0 && i < static_cast<std::ptrdiff_t>(order.size()) &&
                !isExplorer(order[static_cast<std::size_t>(i)])) {
                return order[static_cast<std::size_t>(i)];
            }
        }
    }
    for (const WindowId id : order) {
        if (id != closing) {
            return id;
        }
    }
    return kNoWindow;
}

// Drops what window `id` showed, after the tree closed it or before it does.
void Workspace::forget(WindowId id) {
    if (auto it = m_hidden.find(id); it != m_hidden.end()) {
        for (auto& t : it->second) {
            m_text->close(*t, true);
        }
        m_hidden.erase(it);
    }
    auto closed = [&](const Visit& v) { return v.page == "Editor" && v.window == id; };
    std::erase_if(m_back, closed);
    std::erase_if(m_forward, closed);
    m_texts.erase(id);
    m_buffers.erase(id);
    if (m_explorer == id) {
        m_explorer = kNoWindow;
    }
}

CommandResult Workspace::split(SplitAxis axis, std::string_view path) {
    if (m_page) {
        if (auto result = showWorkspaceTab("Editor"); !result.ok) {
            return result;
        }
    }
    const auto previous = m_focused;
    const WindowId from = workWindow();
    std::shared_ptr<TextBuffer> view;
    if (auto r = detail::guarded(
            [&] {
                if (m_text) {
                    const auto source = text(from);
                    view = source ? m_text->splitView(*source) : m_text->createView();
                }
                return CommandResult{};
            },
            [](const char* what) { return CommandResult{false, what}; });
        !r.ok) {
        return r;
    }
    // With no window but the explorer, the new one goes to its right.
    const auto id = from == kNoWindow ? m_tree.splitRoot(SplitAxis::Vertical) : m_tree.split(from, axis);
    if (id == kNoWindow) {
        if (view) {
            m_text->close(*view, true);
        }
        return {false, "E36: Not enough room"};
    }
    if (view) {
        m_texts[id] = view;
    }
    relayout();
    auto result = focus(id);
    if (result.ok && view && !path.empty()) {
        result = view->edit(path);
    }
    if (!result.ok) {
        if (view) {
            m_text->close(*view, true);
        }
        forget(id);
        m_tree.close(id);
        relayout();
        focus(previous);
    }
    return result;
}

CommandResult Workspace::open(std::shared_ptr<Buffer> buffer, SplitAxis axis) {
    if (!buffer) {
        return {false, "E499: No buffer"};
    }
    const WindowId from = workWindow();
    const WindowId id = from == kNoWindow ? m_tree.splitRoot(SplitAxis::Vertical) : m_tree.split(from, axis);
    if (id == kNoWindow) {
        return {false, "E36: Not enough room"};
    }
    m_buffers[id] = std::move(buffer);
    relayout();
    return focus(id);
}

CommandResult Workspace::close(bool force) {
    if (m_page && !isExplorer(m_focused)) {
        return showWorkspaceTab("Editor");
    }
    if (m_tree.windowCount() == 1 || (!isExplorer(m_focused) && mainWindowCount() == 1)) {
        return {false, "E444: Cannot close last window"};
    }
    if (auto view = currentText(); view && m_text) {
        if (!force && m_hidden.contains(m_focused)) {
            for (auto& t : m_hidden.at(m_focused)) {
                if (t->state().modified) {
                    return {false, "E37: Hidden document has unsaved changes"};
                }
            }
        }
        const auto result = m_text->close(*view, force);
        if (!result.ok) {
            return result;
        }
    }
    const WindowId closing = m_focused;
    const WindowId next = focusAfterClose(closing);
    m_input.setTextBuffer(nullptr);
    forget(closing);
    m_tree.close(closing);
    if (m_previous == closing) {
        m_previous = kNoWindow;
    }
    relayout();
    m_focused = kNoWindow; // `closing` is gone: don't remember it as the previous window
    return focus(next);
}

CommandResult Workspace::only(bool force) {
    if (m_page) {
        return showWorkspaceTab("Editor");
    }
    // The explorer stays: from it, :only keeps the last text window too.
    const WindowId keep = workWindow();
    const auto kept = [&](WindowId id) { return id == keep || isExplorer(id); };
    const auto keptText = text(keep);
    if (!force && hiddenDirty(keep)) {
        return {false, "E37: Hidden document has unsaved changes"};
    }
    if (!force) {
        for (const auto& [id, view] : m_texts) {
            if (!kept(id) && view->state().modified &&
                (!keptText || view->state().document != keptText->state().document)) {
                return {false, "E37: No write since last change"};
            }
        }
    }
    for (const auto id : m_tree.windows()) {
        if (kept(id)) {
            continue;
        }
        if (auto view = text(id); view && m_text) {
            auto result = m_text->close(*view, true);
            if (!result.ok) {
                return result;
            }
        }
        forget(id);
        m_tree.close(id);
    }
    if (!m_tree.contains(m_previous)) {
        m_previous = kNoWindow;
    }
    relayout();
    return focus(m_tree.contains(m_focused) ? m_focused : keep);
}

CommandResult Workspace::requestQuit(bool force) {
    if (!force && hiddenDirty()) {
        return {false, "E37: Hidden document has unsaved changes"};
    }
    if (!force) {
        for (const auto& [id, view] : m_page ? m_pages.front().texts : m_texts) {
            if (view->state().modified) {
                CommandResult result{false, "E37: No write since last change"};
                showResult(result);
                return result;
            }
        }
    }
    m_quit = true;
    return {};
}

CommandResult Workspace::resize(SplitAxis axis, std::string_view arg) {
    arg = trim(arg);
    const auto have = [&] {
        const WindowRect* w = m_layout.find(m_focused);
        return w ? (axis == SplitAxis::Vertical ? w->rect.cols : w->rect.rows) : 0;
    }();
    if (arg.empty()) { // :resize alone maximizes, as in Vim
        m_tree.setSize(m_focused, axis, 1 << 20, m_grid);
        relayout();
        return {};
    }
    const bool relative = arg.front() == '+' || arg.front() == '-';
    const auto parsed = detail::parseInt<int>(arg);
    if (!parsed) {
        return {false, "E475: Invalid argument: " + std::string(arg)};
    }
    const int n = *parsed;
    m_tree.resize(m_focused, axis, relative ? n : n - have, m_grid);
    relayout();
    return {};
}

CommandResult Workspace::wincmd(std::string_view arg, int count) {
    if (arg.empty()) {
        return {false, "E471: Argument required"};
    }
    const int n = std::max(1, count);
    auto go = [&](WindowId id) { return id == kNoWindow ? CommandResult{} : focus(id); };
    auto move = [&](Direction direction) {
        auto target = m_focused;
        for (int i = 0; i < n; ++i) {
            target = focusNeighbor(m_layout, target, direction);
        }
        return go(target);
    };
    auto sized = [&](SplitAxis axis, int delta) {
        m_tree.resize(m_focused, axis, delta, m_grid);
        relayout();
        return CommandResult{};
    };
    auto toEdge = [&](SplitAxis axis, bool first) -> CommandResult {
        if (isExplorer(m_focused)) {
            return {false, "E443: The explorer stays at the left"};
        }
        m_tree.moveToEdge(m_focused, axis, first);
        relayout();
        return {};
    };
    const auto order = m_tree.windows();
    const auto at = std::find(order.begin(), order.end(), m_focused) - order.begin();
    const auto size = static_cast<std::ptrdiff_t>(order.size());
    switch (arg[0]) {
    case 'h':
        return move(Direction::Left);
    case 'j':
        return move(Direction::Down);
    case 'k':
        return move(Direction::Up);
    case 'l':
        return move(Direction::Right);
    case 'w': // next window, or window N
        if (count > 0) {
            return go(order[static_cast<std::size_t>(std::min<std::ptrdiff_t>(count, size) - 1)]);
        }
        return go(order[static_cast<std::size_t>((at + 1) % size)]);
    case 'W':
        if (count > 0) {
            return go(order[static_cast<std::size_t>(std::min<std::ptrdiff_t>(count, size) - 1)]);
        }
        return go(order[static_cast<std::size_t>((at - 1 + size) % size)]);
    case 't':
        return go(order.front());
    case 'b':
        return go(order.back());
    case 'p':
        if (!m_tree.contains(m_previous)) {
            return {false, "E441: There is no previous window"};
        }
        return go(m_previous);
    case 's':
        return split(SplitAxis::Horizontal);
    case 'v':
        return split(SplitAxis::Vertical);
    case 'n': {
        auto r = split(SplitAxis::Horizontal);
        if (r.ok && currentText()) {
            r = currentText()->command("enew");
        }
        return r;
    }
    case 'c':
        return close();
    case 'q': // like :quit: the last window quits the editor
        return !m_page && !isExplorer(m_focused) && mainWindowCount() == 1 ? requestQuit() : close();
    case 'o':
        return only();
    case 'x': {
        if (isExplorer(m_focused)) {
            return {false, "E443: The explorer stays at the left"};
        }
        if (m_tree.exchange(m_focused) == kNoWindow) {
            return {false, "E443: No window to exchange with"};
        }
        relayout();
        return {};
    }
    case 'H':
        return toEdge(SplitAxis::Vertical, true);
    case 'L':
        return toEdge(SplitAxis::Vertical, false);
    case 'K':
        return toEdge(SplitAxis::Horizontal, true);
    case 'J':
        return toEdge(SplitAxis::Horizontal, false);
    case '=':
        m_tree.equalize();
        relayout();
        return {};
    case '>':
        return sized(SplitAxis::Vertical, n);
    case '<':
        return sized(SplitAxis::Vertical, -n);
    case '+':
        return sized(SplitAxis::Horizontal, n);
    case '-':
        return sized(SplitAxis::Horizontal, -n);
    case '|':
        m_tree.setSize(m_focused, SplitAxis::Vertical, count > 0 ? count : 1 << 20, m_grid);
        relayout();
        return {};
    case '_':
        m_tree.setSize(m_focused, SplitAxis::Horizontal, count > 0 ? count : 1 << 20, m_grid);
        relayout();
        return {};
    default:
        return {false, "E474: Invalid argument: <C-w>" + std::string(arg)};
    }
}

void Workspace::addCommands() {
    auto withText = [this](auto fn) -> CommandResult {
        auto text = currentText();
        return text ? fn(*text) : CommandResult{false, "No text backend"};
    };
    m_registry.setFallback([withText](std::string_view line) {
        return withText([&](TextBuffer& text) { return text.command(line); });
    });
    m_registry.add("edit",
                   [withText](const CommandArgs& a) {
                       return withText([&](TextBuffer& text) { return text.edit(a.args, a.bang); });
                   },
                   {.minAbbrev = 1, .help = "open a file; ! discards unsaved changes"});
    m_registry.add("enew",
                   [withText](const CommandArgs& a) {
                       return withText(
                           [&](TextBuffer& text) { return text.command(a.bang ? "enew!" : "enew"); });
                   },
                   {.minAbbrev = 3, .help = "new scratch document"});
    auto write = [this, withText](const CommandArgs& a) {
        if (auto* b = buffer(m_focused); b && a.args.empty()) {
            return b->write();
        }
        return withText([&](TextBuffer& text) { return text.write(a.args, a.bang); });
    };
    m_registry.add("write", write, {.minAbbrev = 1, .help = "save file, or save as a new path"});
    m_registry.add("saveas", write, {.minAbbrev = 3, .help = "save under a new name"});
    m_registry.add("wq",
                   [this, write](const CommandArgs& a) {
                       auto result = write(a);
                       if (!result.ok) {
                           return result;
                       }
                       return m_tree.windowCount() == 1 ? requestQuit() : close();
                   },
                   {.help = "write and close"});
    m_registry.add("split",
                   [this](const CommandArgs& a) { return split(SplitAxis::Horizontal, a.args); },
                   {.minAbbrev = 2, .help = "split window"});
    m_registry.add("vsplit",
                   [this](const CommandArgs& a) { return split(SplitAxis::Vertical, a.args); },
                   {.minAbbrev = 2, .help = "vertical split"});
    m_registry.add("close",
                   [this](const CommandArgs& a) { return close(a.bang); },
                   {.minAbbrev = 3, .help = "close window"});
    m_registry.add("only",
                   [this](const CommandArgs& a) { return only(a.bang); },
                   {.minAbbrev = 2, .help = "close other windows"});
    m_registry.add("quit",
                   [this](const CommandArgs& a) {
                       // The last window that isn't the explorer quits, like Vim's last window.
                       const bool last =
                           m_tree.windowCount() == 1 || (!isExplorer(m_focused) && mainWindowCount() == 1);
                       if (m_page) {
                           return close(a.bang);
                       }
                       return last ? requestQuit(a.bang) : close(a.bang);
                   },
                   {.minAbbrev = 1, .help = "close window or quit"});
    m_registry.add("resize",
                   [this](const CommandArgs& a) { return resize(SplitAxis::Horizontal, a.args); },
                   {.minAbbrev = 3, .help = "window height: N, +N, -N; empty maximizes"});
    m_registry.add("vertical",
                   [this](const CommandArgs& a) -> CommandResult {
                       const std::string_view rest = trim(a.args);
                       const auto space = rest.find(' ');
                       const std::string_view cmd = rest.substr(0, space);
                       const std::string_view args =
                           space == std::string_view::npos ? "" : rest.substr(space + 1);
                       if (!cmd.empty() && std::string_view("resize").starts_with(cmd) && cmd.size() >= 3) {
                           return resize(SplitAxis::Vertical, args);
                       }
                       if (!cmd.empty() && std::string_view("split").starts_with(cmd) && cmd.size() >= 2) {
                           return split(SplitAxis::Vertical, trim(args));
                       }
                       if (!cmd.empty() && std::string_view("new").starts_with(cmd) && cmd.size() >= 3) {
                           return wincmd("v", 0).ok
                                      ? currentText() ? currentText()->command("enew") : CommandResult{}
                                      : CommandResult{false, "E36: Not enough room"};
                       }
                       return {false, "E492: Not an editor command: vertical " + std::string(rest)};
                   },
                   {.minAbbrev = 4, .help = "vertical resize N, vertical split, vertical new"});
    m_registry.add("qall",
                   [this](const CommandArgs& a) { return requestQuit(a.bang); },
                   {.minAbbrev = 2, .help = "quit all windows"});
    m_registry.add("wincmd",
                   [this](const CommandArgs& a) { return wincmd(a.args, 1); },
                   {.minAbbrev = 4, .help = "window command h j k l s v c o"});
    m_registry.add("echo",
                   [](const CommandArgs& a) { return CommandResult{true, std::string(a.args)}; },
                   {.minAbbrev = 2, .help = "show text"});
    m_registry.add("help",
                   [this](const CommandArgs&) {
                       m_input.setConsoleOpen(true);
                       const auto commands = m_registry.list();
                       std::size_t width = 0;
                       for (const auto* c : commands) {
                           width = std::max(width, c->name.size());
                       }
                       for (const auto* c : commands) { // :name  help, the help in one column
                           m_input.print(":" + c->name + std::string(width - c->name.size() + 2, ' ') +
                                         c->help);
                       }
                       m_input.print(std::to_string(commands.size()) + " commands · <Space>? keymaps · "
                                                                       "<Space><Space> find");
                       return CommandResult{};
                   },
                   {.minAbbrev = 1, .help = "list commands"});
    m_registry.add("clear",
                   [this](const CommandArgs&) {
                       m_input.clearConsole();
                       return CommandResult{};
                   },
                   {.help = "clear console"});
    m_registry.add(
        "map",
        [this](const CommandArgs&) {
            m_input.setConsoleOpen(true);
            struct Line {
                std::string mode, lhs, rhs;
            };
            std::vector<Line> lines;
            std::size_t lhsW = 0;
            for (auto mode : {Mode::Normal, Mode::Insert, Mode::Command}) {
                const char* m = mode == Mode::Normal ? "n" : mode == Mode::Insert ? "i" : "c";
                for (const auto& [lhs, action] : m_input.keymap(mode)->all()) {
                    auto rhs = action.desc.empty()
                                   ? (action.fn ? std::string("<callback>") : keysNotation(action.keys))
                                   : action.desc;
                    lines.push_back({m, keysNotation(lhs), std::move(rhs)});
                    lhsW = std::max(lhsW, lines.back().lhs.size());
                }
            }
            for (const auto& l : lines) { // n  <leader>e   toggle explorer
                m_input.print(l.mode + "  " + l.lhs + std::string(lhsW - l.lhs.size() + 2, ' ') + l.rhs);
            }
            return CommandResult{};
        },
        {.minAbbrev = 3, .help = "list host mappings"});
    m_registry.add("set",
                   [this, withText](const CommandArgs& a) -> CommandResult {
                       const std::string arg(a.args);
                       if (arg.empty() || arg == "timeoutlen?" || arg == "timeoutlen") {
                           return {true, "timeoutlen=" + std::to_string(m_input.options().timeoutMs)};
                       }
                       if (arg.starts_with("timeoutlen=")) {
                           const auto ms = detail::parseInt<int>(std::string_view(arg).substr(11));
                           if (!ms) {
                               return {false, "E521: Number required"};
                           }
                           m_input.options().timeoutMs = std::max(0, *ms);
                           return {};
                       }
                       return withText([&](TextBuffer& text) { return text.command("set " + arg); });
                   },
                   {.minAbbrev = 2, .help = "set host timeout or editor options"});
    m_registry.add("Explore",
                   [this](const CommandArgs& a) { return explore(std::string(a.args)); },
                   {.minAbbrev = 2, .help = "file explorer at the left; optional folder"});
    m_registry.add("Keymaps",
                   [this](const CommandArgs&) {
                       openKeyHelp();
                       return CommandResult{};
                   },
                   {.help = "show all keymaps in a popup"});
    m_registry.add("WhichKey",
                   [this](const CommandArgs& a) {
                       const auto keys = trim(a.args).empty()
                                             ? std::vector<KeyEvent>{KeyEvent{m_input.options().leader}}
                                             : parseKeys(trim(a.args));
                       openWhichKey(keys);
                       return m_wk.open ? CommandResult{}
                                        : CommandResult{false, "no mappings after " + keysNotation(keys)};
                   },
                   {.help = "the keys after a prefix (default: the leader)"});
    m_registry.add("ReloadConfig",
                   [this](const CommandArgs&) {
                       if (!m_configLoader) {
                           return CommandResult{false, "E484: No config to reload"};
                       }
                       m_reloadPending = true;
                       return CommandResult{};
                   },
                   {.help = "reload host Lua config"});
    m_registry.add("SaveLayout",
                   [this](const CommandArgs& a) -> CommandResult {
                       const std::string file =
                           trim(a.args).empty() ? m_options.layoutFile : std::string(trim(a.args));
                       const std::string text = saveLayout();
                       if (text.empty()) {
                           return {false, "E9010: A path holds a line break; layout not saved"};
                       }
                       std::ofstream out(file, std::ios::binary | std::ios::trunc);
                       if (!(out << text)) {
                           return {false, "E212: Can't open file for writing: " + file};
                       }
                       return {true, "layout saved: " + file};
                   },
                   {.help = "save windows and what they show (default: options.layout_file)"});
    m_registry.add("LoadLayout",
                   [this](const CommandArgs& a) -> CommandResult {
                       const std::string file =
                           trim(a.args).empty() ? m_options.layoutFile : std::string(trim(a.args));
                       std::ifstream in(file, std::ios::binary);
                       if (!in) {
                           return {false, "E484: Can't open file " + file};
                       }
                       std::ostringstream text;
                       text << in.rdbuf();
                       return loadLayout(text.str(), a.bang);
                   },
                   {.help = "load a saved layout; ! drops unsaved changes"});
    m_registry.add("Menu",
                   [this](const CommandArgs& a) -> CommandResult {
                       const std::string_view arg = trim(a.args);
                       if (arg.empty()) {
                           if (m_bar.menus.empty()) {
                               return {false, "E154: No menus"};
                           }
                           if (m_menuState.isOpen()) {
                               menuBarClose(m_menuState);
                           } else {
                               menuBarOpen(m_bar, m_menuState, 0);
                           }
                           return {};
                       }
                       const auto sep = arg.find_first_of(">/");
                       if (sep != std::string_view::npos) {
                           const auto menuName = trim(arg.substr(0, sep));
                           const auto entryName = trim(arg.substr(sep + 1));
                           const int mi = menuBarFind(m_bar, menuName);
                           if (mi < 0) {
                               return {false, "E154: Menu not found: " + std::string(menuName)};
                           }
                           for (const auto& e : m_bar.menus[static_cast<std::size_t>(mi)].entries) {
                               if (e.separator || !sameCi(e.label, entryName)) {
                                   continue;
                               }
                               if (!e.enabled) {
                                   return {false, "E154: Menu entry disabled: " + std::string(entryName)};
                               }
                               return m_registry.run(e.command);
                           }
                           return {false, "E154: Menu entry not found: " + std::string(entryName)};
                       }
                       const int mi = menuBarFind(m_bar, arg);
                       if (mi < 0) {
                           return {false, "E154: Menu not found: " + std::string(arg)};
                       }
                       menuBarOpen(m_bar, m_menuState, mi);
                       return {};
                   },
                   {.help = "open a menu, or run an entry: :Menu Build>Build game"});
}

void Workspace::addMappings() {
    for (char c : std::string("hjkl")) {
        auto fn = [this, c](int count) { return wincmd(std::string(1, c), count); };
        m_input.map(Mode::Normal,
                    std::string("<C-") + c + ">",
                    fn,
                    std::string(c == 'h'   ? "focus the window to the left"
                                : c == 'j' ? "focus the window below"
                                : c == 'k' ? "focus the window above"
                                           : "focus the window to the right"));
    }
    // Every <C-w> key is ours, known or not, so none falls through to Neovim and moves
    // its hidden windows. <C-w><C-x> does what <C-w>x does, as in Vim.
    const std::string known = "hjklwWtbpsvncqoxHJKL=<>+-_|";
    auto describe = [](char c) -> const char* {
        switch (c) {
        case 'h':
            return "focus the window to the left";
        case 'j':
            return "focus the window below";
        case 'k':
            return "focus the window above";
        case 'l':
            return "focus the window to the right";
        case 'w':
            return "next window (N: window N)";
        case 'W':
            return "previous window (N: window N)";
        case 't':
            return "top-left window";
        case 'b':
            return "bottom-right window";
        case 'p':
            return "last used window";
        case 's':
            return "split: new window below";
        case 'v':
            return "split: new window to the right";
        case 'n':
            return "new empty window";
        case 'c':
            return "close the window";
        case 'q':
            return "quit the window";
        case 'o':
            return "only this window (and the explorer)";
        case 'x':
            return "swap with the next window";
        case 'H':
            return "move the window to the far left";
        case 'J':
            return "move the window to the bottom";
        case 'K':
            return "move the window to the top";
        case 'L':
            return "move the window to the far right";
        case '=':
            return "make all windows the same size";
        case '<':
            return "narrower by N columns";
        case '>':
            return "wider by N columns";
        case '+':
            return "taller by N rows";
        case '-':
            return "shorter by N rows";
        case '_':
            return "maximize the height (N: set it)";
        case '|':
            return "maximize the width (N: set it)";
        default:
            return "";
        }
    };
    for (char32_t c = 0x21; c < 0x7F; ++c) {
        const char ch = static_cast<char>(c);
        const std::string lhs = "<C-w>" + keyNotation({c});
        auto fn = [this, ch](int count) { return wincmd(std::string(1, ch), count); };
        if (known.find(ch) != std::string::npos) {
            m_input.map(Mode::Normal, lhs, fn, describe(ch));
        } else {
            m_input.map(Mode::Normal, lhs, fn, "");
        }
        if (ch >= 'a' && ch <= 'z') {
            m_input.map(Mode::Normal, "<C-w>" + keyNotation({c, ModCtrl}), fn, "");
        }
    }
    auto nothing = [](int) { return CommandResult{}; };
    m_input.map(Mode::Normal, "<C-w>", nothing, ""); // timed out: nothing
    m_input.map(Mode::Normal, "<C-w><Esc>", nothing, "");
    m_input.map(Mode::Normal, "<C-w><Space>", nothing, "");
    for (const char* k : {"<C-w><Left>", "<C-w><Down>", "<C-w><Up>", "<C-w><Right>"}) {
        const char c = std::string_view(k) == "<C-w><Left>"   ? 'h'
                       : std::string_view(k) == "<C-w><Down>" ? 'j'
                       : std::string_view(k) == "<C-w><Up>"   ? 'k'
                                                              : 'l';
        m_input.map(Mode::Normal, k, [this, c](int count) { return wincmd(std::string(1, c), count); }, "");
    }
}

bool Workspace::isExplorer(WindowId id) const {
    return id != kNoWindow && id == m_explorer;
}

CommandResult Workspace::configureLayout(const WorkspaceLayout& spec) {
    if (m_declaration == spec) {
        return {};
    }
    if (m_page || m_explorer != kNoWindow || !m_sidebar.empty() ||
        std::any_of(m_pages.begin(), m_pages.end(), [](const Page& p) { return !p.buffers.empty(); })) {
        return {false, "Layout already in use"};
    }
    auto valid = [](const std::string& s) {
        return !trim(s).empty() && s.find_first_of("\r\n") == std::string::npos;
    };
    auto width = [](int n) { return n > 0 && n <= 65535; };
    if (!width(spec.width)) {
        return {false, "Invalid sidebar width"};
    }
    std::set<std::string> names;
    std::vector<std::string> types;
    std::size_t explorerSlot = 0;
    for (const auto& type : spec.tabs) {
        if (!valid(type) || !names.insert(type).second) {
            return {false, "Invalid sidebar tab: " + type};
        }
        if (type == "explorer") {
            explorerSlot = types.size();
        } else {
            types.push_back(type);
        }
    }
    if (!names.contains("explorer") || !names.contains(spec.initial)) {
        return {false, "Missing explorer or initial tab"};
    }
    names = {"Editor"};
    std::vector<Page> next;
    next.push_back(Page{"Editor"});
    for (const auto& p : spec.pages) {
        if (!valid(p.name) || !names.insert(p.name).second || !valid(p.center) ||
            (!p.right.empty() && !valid(p.right)) || !width(p.rightWidth)) {
            return {false, "Invalid workspace page: " + p.name};
        }
        next.push_back(Page{p.name, p.center, p.right, p.rightWidth});
    }
    m_settings.setDefault("Editor.sidebar_width", spec.width);
    auto previous = std::exchange(m_declaration, spec);
    m_pages.swap(next);
    m_sidebarTypes.swap(types);
    std::swap(m_explorerSlot, explorerSlot);
    if (spec.openSidebar) {
        auto result = explore({}, false);
        if (!result.ok) {
            m_declaration = std::move(previous);
            m_pages.swap(next);
            m_sidebarTypes.swap(types);
            m_explorerSlot = explorerSlot;
            m_sidebar.clear();
            return result;
        }
    }
    m_pageRects.clear();
    return {};
}

std::size_t Workspace::sidebarSlot(std::size_t index) const {
    if (!index) {
        return std::min(m_explorerSlot, m_sidebar.size());
    }
    return index <= m_explorerSlot ? index - 1 : index;
}

std::size_t Workspace::sidebarAt(std::size_t slot) const {
    if (slot == sidebarSlot(0)) {
        return 0;
    }
    return slot < m_explorerSlot ? slot + 1 : slot;
}

void Workspace::registerSidebarTab(std::string type, BufferFactory factory) {
    registerBuffer(type, std::move(factory));
    if (m_declaration &&
        std::find(m_sidebarTypes.begin(), m_sidebarTypes.end(), type) == m_sidebarTypes.end()) {
        return;
    }
    if (std::find(m_sidebarTypes.begin(), m_sidebarTypes.end(), type) == m_sidebarTypes.end()) {
        m_sidebarTypes.push_back(type);
    }
    if (m_explorer != kNoWindow) {
        setupSidebar();
    }
}

void Workspace::setupSidebar() {
    for (const auto& type : m_sidebarTypes) {
        if (std::any_of(
                m_sidebar.begin(), m_sidebar.end(), [&](const auto& b) { return b->type() == type; })) {
            continue;
        }
        if (auto& make = m_factories[type]; make) {
            if (auto tab = make({}); tab && tab->type() == type) {
                m_sidebar.push_back(std::move(tab));
            }
        }
    }
}

CommandResult Workspace::selectSidebar(std::size_t index) {
    m_sidebarIndex = index;
    return focus(m_explorer);
}

CommandResult Workspace::showSidebarTab(std::string_view type) {
    if (m_explorer == kNoWindow) {
        if (auto r = explore({}, false); !r.ok) {
            return r;
        }
    }
    if (type == "explorer") {
        return selectSidebar(0);
    }
    for (std::size_t i = 0; i < m_sidebar.size(); ++i) {
        if (m_sidebar[i]->type() == type) {
            return selectSidebar(i + 1);
        }
    }
    return {false, "Unknown sidebar tab"};
}

CommandResult Workspace::focusBuffer(std::string_view type) {
    for (const auto& [id, b] : m_buffers) {
        if (b->type() == type) {
            return focus(id);
        }
    }
    return {false, "Buffer not open: " + std::string(type)};
}

void Workspace::registerWorkspaceTab(std::string name, std::string center, std::string right) {
    if (name.empty() || name.find('\n') != std::string::npos || center.empty()) {
        return;
    }
    for (const auto& p : m_pages) {
        if (p.name == name) {
            return;
        }
    }
    m_pages.push_back(Page{std::move(name), std::move(center), std::move(right)});
}

void Workspace::swapPage(Page& p) {
    std::swap(m_tree, p.tree);
    std::swap(m_focused, p.focus);
    std::swap(m_previous, p.previous);
    std::swap(m_explorer, p.explorer);
    std::swap(m_lastText, p.lastText);
    m_buffers.swap(p.buffers);
    m_texts.swap(p.texts);
}

CommandResult Workspace::showWorkspaceTab(std::string_view name) {
    auto before = currentVisit();
    auto result = switchPage(name);
    if (result.ok) {
        recordVisit(before);
    }
    return result;
}

CommandResult Workspace::switchPage(std::string_view name) {
    auto it = std::find_if(m_pages.begin(), m_pages.end(), [&](const Page& p) { return p.name == name; });
    if (it == m_pages.end()) {
        return {false, "Unknown workspace: " + std::string(name)};
    }
    const auto next = static_cast<std::size_t>(it - m_pages.begin());
    if (next == m_page) {
        return {};
    }
    const bool create = next && it->buffers.empty();
    if (create) {
        auto make = [&](const std::string& type) -> std::shared_ptr<Buffer> {
            const auto f = m_factories.find(type);
            return f != m_factories.end() && f->second ? f->second({}) : nullptr;
        };
        auto center = make(it->center);
        if (!center) {
            return {false, "Unavailable buffer: " + it->center};
        }
        auto right = it->right.empty() ? nullptr : make(it->right);
        if (!right && !it->right.empty() && m_declaration) {
            return {false, "Unavailable buffer: " + it->right};
        }
        if (right) {
            it->buffers[1] = std::move(right);
            it->focus = it->tree.vsplit(1);
            it->sizePending = true;
        }
        it->buffers[it->focus] = std::move(center);
    }
    m_input.setTextBuffer(nullptr);
    m_drag.reset();
    m_views.clear();
    const auto previousPage = m_page;
    swapPage(m_pages[m_page]);
    m_page = next;
    swapPage(*it);
    if (m_page && m_explorer == kNoWindow) {
        if (auto r = explore({}, false); !r.ok) {
            swapPage(*it);
            m_page = previousPage;
            swapPage(m_pages[m_page]);
            relayout();
            focus(m_focused);
            return r;
        }
    }
    relayout();
    auto result =
        focus(!m_page && isExplorer(m_focused) && m_texts.contains(m_lastText) ? m_lastText : m_focused);
    if (result.ok && m_finderMode) {
        const auto& old = m_pages[previousPage].name;
        std::erase(m_recent, old);
        m_recent.insert(m_recent.begin(), old);
    }
    return result;
}

void Workspace::drawWorkspaceTabs(Canvas& canvas) {
    m_pageRects.clear();
    if (m_pages.size() == 1) {
        return;
    }
    const int h = canvas.metrics().cellH(), w = canvas.metrics().cellW();
    int x = m_area.right(), end = m_area.x;
    for (auto& view : m_views) {
        if (isExplorer(view.id) || view.cells.row != m_grid.row || view.cells.rows < 2) {
            continue;
        }
        if (m_page && view.id == 1 && buffer(view.id) && buffer(view.id)->type() == m_pages[m_page].right) {
            continue;
        }
        x = std::min(x, view.px.x);
        end = std::max(end, view.px.right());
        view.px.y += h;
        view.px.h -= h;
        ++view.cells.row;
        --view.cells.rows;
    }
    if (x >= end) {
        return;
    }
    const int width = end - x, top = m_area.y;
    canvas.fill({x, top, width, h}, Token::Bar);
    for (std::size_t i = 0; i < m_pages.size(); ++i) {
        const int cols =
            std::min(codepointCount(m_pages[i].name) + 5, width / w / static_cast<int>(m_pages.size()));
        Rect r{x, top, cols * w, h};
        m_pageRects.push_back(r);
        const bool active = i == m_page;
        if (active) {
            canvas.fill(r, Token::Raised);
        }
        const bool compact = cols < codepointCount(m_pages[i].name) + 3;
        const std::string prefix = compact ? (active ? ">" : "") : (active ? " > " : "   ");
        canvas.text(x,
                    top,
                    h,
                    FontRole::Grid,
                    active ? Token::Text : Token::Muted,
                    ellipsize(prefix + m_pages[i].name, cols),
                    active);
        x += r.w;
    }
}

void Workspace::drawTabs(Canvas& canvas, WindowView& view) const {
    const int count = static_cast<int>(m_sidebar.size()) + 1;
    for (int i = 0; i < count; ++i) {
        const int x = view.px.w * i / count;
        const Rect r{view.px.x + x, view.px.y, view.px.w * (i + 1) / count - x, m_cellH};
        const auto index = sidebarAt(static_cast<std::size_t>(i));
        const bool active = index == m_sidebarIndex;
        const auto title = index ? m_sidebar[index - 1]->title() : "explorer";
        canvas.fill(r, active ? Token::Raised : Token::Bar);
        canvas.text(r.x,
                    r.y,
                    r.h,
                    FontRole::Grid,
                    active ? Token::Text : Token::Muted,
                    ellipsize((active ? " > " : "   ") + title, r.w / m_cellW),
                    active);
    }
    view.px.y += m_cellH;
    view.px.h -= m_cellH;
    ++view.cells.row;
    --view.cells.rows;
}

CommandResult Workspace::explore(std::string dir, bool takeFocus) {
    namespace fs = std::filesystem;
    const bool first = m_sidebar.empty();
    if (m_explorer == kNoWindow) {
        setupSidebar();
        if (m_declaration && m_sidebar.size() != m_sidebarTypes.size()) {
            if (first) {
                m_sidebar.clear();
            }
            return {false, "Unavailable sidebar buffer"};
        }
    }
    if (!dir.empty() || !m_files) {
        std::error_code ec;
        fs::path root =
            dir.empty() ? (m_root.empty() ? fs::current_path(ec) : m_root) : fs::absolute(dir, ec);
        if (ec || !fs::is_directory(root, ec)) {
            return {false, "E344: Can't find directory \"" + dir + "\""};
        }
        m_files = std::make_unique<FileTree>(root.lexically_normal());
    }
    if (m_explorer != kNoWindow) {
        return takeFocus ? selectSidebar(0) : CommandResult{};
    }
    if (m_declaration && first) {
        for (std::size_t i = 0; i < m_sidebar.size(); ++i) {
            if (m_sidebar[i]->type() == m_declaration->initial) {
                m_sidebarIndex = i + 1;
            }
        }
    }
    m_explorer = m_tree.pinLeft(m_sidebarWidth.value_or(m_declaration ? m_declaration->width : 30));
    m_buffers[m_explorer] = std::make_shared<Explorer>(*this);
    relayout();
    return takeFocus ? selectSidebar(0) : CommandResult{};
}

CommandResult Workspace::toggleExplorer() {
    if (isExplorer(m_focused) && buffer(m_focused) == m_buffers.at(m_explorer).get()) {
        return close();
    }
    return explore();
}

CommandResult Workspace::openFile(const std::filesystem::path& path) {
    if (m_finderMode) {
        return openResource(path);
    }
    return openText(path);
}

CommandResult Workspace::openText(const std::filesystem::path& path) {
    if (m_page) {
        if (auto r = switchPage("Editor"); !r.ok) {
            return r;
        }
    }
    WindowId target = m_texts.contains(m_lastText) ? m_lastText
                      : m_texts.empty()            ? kNoWindow
                                                   : m_texts.begin()->first;
    if (m_finderMode) {
        auto same = [&](const auto& t) {
            return !t->state().path.empty() && (m_root / t->state().path).lexically_normal() == path;
        };
        if (target && same(m_texts.at(target))) {
            return focus(target);
        }
        for (const auto& [id, t] : m_texts) {
            if (same(t)) {
                return focus(id);
            }
        }
        for (auto& [id, docs] : m_hidden) {
            for (std::size_t i = 0; i < docs.size(); ++i) {
                if (same(docs[i])) {
                    return activateDocument(id, i);
                }
            }
        }
        if (target && (!m_texts.at(target)->state().path.empty() || m_texts.at(target)->state().modified)) {
            std::shared_ptr<TextBuffer> next;
            if (auto r = detail::guarded(
                    [&] {
                        next = m_text->createView();
                        return CommandResult{};
                    },
                    [](const char* what) { return CommandResult{false, what}; });
                !r.ok) {
                return r;
            }
            if (auto r = next->edit(path.string()); !r.ok) {
                m_text->close(*next, true);
                focus(target);
                return r;
            }
            auto& docs = m_hidden[target];
            docs.push_back(next);
            return activateDocument(target, docs.size() - 1);
        }
    }
    if (target == kNoWindow) {
        // No text window: a new one opens right of the explorer.
        if (!m_text) {
            return {false, "No text backend"};
        }
        std::shared_ptr<TextBuffer> view;
        if (auto r = detail::guarded(
                [&] {
                    view = m_text->createView();
                    return CommandResult{};
                },
                [](const char* what) { return CommandResult{false, what}; });
            !r.ok) {
            return r;
        }
        target = m_tree.splitRoot(SplitAxis::Vertical);
        m_texts[target] = view;
        relayout();
    }
    if (auto r = focus(target); !r.ok) {
        return r;
    }
    return currentText()->edit(path.string());
}

// The explorer marks the file of the last text window active and unsaved files [+].
void Workspace::syncExplorer() {
    if (!m_files) {
        return;
    }
    for (auto& item : m_files->view().items) {
        item.dirty = false;
    }
    for (const auto& [id, docs] : m_hidden) {
        for (const auto& t : docs) {
            if (t->state().modified && !t->state().path.empty()) {
                m_files->setDirty(std::filesystem::path(t->state().path).lexically_normal(), true);
            }
        }
    }
    const auto& texts = m_page ? m_pages.front().texts : m_texts;
    for (const auto& [id, view] : texts) {
        if (view->state().modified && !view->state().path.empty()) {
            m_files->setDirty(std::filesystem::path(view->state().path).lexically_normal(), true);
        }
    }
    if (auto it = texts.find(m_page ? m_pages.front().lastText : m_lastText);
        it != texts.end() && !it->second->state().path.empty()) {
        m_files->view().active =
            m_files->find(std::filesystem::path(it->second->state().path).lexically_normal());
    }
}

void Workspace::initMenu() {
    m_bar = MenuBar{};
    m_bar.name = m_options.name;
    m_bar.tagline = m_options.tagline;
    m_bar.add("Edit", {.label = "Split window", .command = "split", .keys = "<C-w>s"});
    m_bar.add("Edit", {.label = "Split vertically", .command = "vsplit", .keys = "<C-w>v"});
    m_bar.addSeparator("Edit");
    m_bar.add("Edit", {.label = "Close window", .command = "close", .keys = "<C-w>c"});
    m_bar.add("Edit", {.label = "Only this window", .command = "only", .keys = "<C-w>o"});
    m_bar.addSeparator("Edit");
    m_bar.add("Edit", {.label = "Quit", .command = "qall", .keys = ":qa"});
    m_bar.add("Files", {.label = "Explorer", .command = "Explore", .keys = "<leader>e"});
    m_bar.add("Files", {.label = "Settings", .command = "Settings"});
    m_bar.add("Files", {.label = "Reload config", .command = "ReloadConfig"});
    m_bar.add("Help", {.label = "Which key", .command = "WhichKey", .keys = "<leader>?"});
    m_bar.add("Help", {.label = "Keymaps", .command = "Keymaps"});
    m_bar.add("Help", {.label = "Command list", .command = "help", .keys = ":help"});
    syncMenuBar(m_bar, m_registry);
}

void Workspace::updateMenu() {
    m_bar.current = menuBarFind(m_bar, "Edit");
    if (m_help.open) {
        m_bar.current = menuBarFind(m_bar, "Help");
    } else if (const Buffer* b = buffer(m_focused); b && !b->menu().empty()) {
        m_bar.current = menuBarFind(m_bar, b->menu());
    }
    if (m_menuState.open >= static_cast<int>(m_bar.menus.size())) {
        menuBarClose(m_menuState);
    }
    syncMenuBar(m_bar, m_registry);
}

// The text backend's completion popup under the cursor row of the focused window.
void Workspace::drawTextPopup(Canvas& canvas, const CellMetrics& m) const {
    if (!m_text || !currentText() || !m_text->popup().visible || m_input.consoleOpen()) {
        return;
    }
    const auto& popup = m_text->popup();
    const auto it =
        std::find_if(m_views.begin(), m_views.end(), [&](const WindowView& v) { return v.id == m_focused; });
    if (it == m_views.end()) {
        return;
    }
    const int rows = std::min(static_cast<int>(popup.entries.size()), it->cells.rows);
    const int first = std::max(0, popup.selected - rows + 1);
    const int y0 = it->px.y + std::clamp(popup.row + 1, 0, std::max(0, it->cells.rows - rows)) * m.cellH();
    for (int row = 0; row < rows; ++row) {
        const int index = first + row;
        if (index >= static_cast<int>(popup.entries.size())) {
            break;
        }
        const Rect rect{it->px.x, y0 + row * m.cellH(), it->px.w, m.cellH()};
        canvas.fill(rect, index == popup.selected ? Token::Line : Token::Chrome);
        canvas.text(rect.x,
                    rect.y,
                    rect.h,
                    FontRole::Grid,
                    Token::Text,
                    ellipsize((index == popup.selected ? "> " : "  ") +
                                  popup.entries[static_cast<std::size_t>(index)],
                              it->cells.cols));
    }
}

void Workspace::frame(Canvas& canvas, Canvas& over, int width, int height) {
    const auto& theme = canvas.theme();
    const auto& m = canvas.metrics();
    updateMenu();
    const int cmdH = commandLineHeight(m), statusH = statusLineHeight(theme, m);
    const int menuH = std::min(height, menuBarHeight(theme, m));
    m_menuLayout = layoutMenuBar(m_bar, m_menuState, {0, 0, width, menuH}, {0, 0, width, height}, theme, m);
    drawMenuBar(canvas, m_menuLayout);
    const Rect area{0, menuH, width, std::max(0, height - menuH - statusH - cmdH)};
    m_area = area;
    m_cellW = m.cellW();
    m_cellH = m.cellH();
    m_grid = gridFor(area, m);
    auto& page = m_pages[m_page];
    if (page.sizePending && m_grid.cols > 0) {
        const auto before = m_tree.layout(m_grid);
        if (const auto* right = before.find(1);
            right && (m_declaration || right->rect.cols > page.rightWidth)) {
            const auto* center = before.find(m_focused);
            const auto maximum = center && center->id != 1 && !isExplorer(center->id)
                                     ? std::max(right->rect.cols, right->rect.cols + center->rect.cols - 18)
                                     : right->rect.cols;
            m_tree.setSize(1, SplitAxis::Vertical, std::min(page.rightWidth, maximum), m_grid);
        }
        page.sizePending = false;
    }
    m_layout = m_tree.layout(m_grid);
    m_views = drawSplitView(canvas, m_layout, m_grid, area);
    if (!m_finderMode) {
        drawWorkspaceTabs(canvas);
    }
    const bool overlay = m_input.consoleOpen() || m_input.hostCommandActive() || m_help.open || finderOpen();
    for (auto view : m_views) {
        if (isExplorer(view.id) && !m_sidebar.empty() && view.cells.rows >= 2) {
            drawTabs(canvas, view);
        }
        const bool focused = view.id == m_focused && !overlay;
        if (const auto t = text(view.id); t && !buffer(view.id)) {
            if (m_text && m_text->alive()) {
                showResult(t->resize(view.cells.cols, view.cells.rows));
            }
            drawTextView(
                canvas, t->state(), view.px, focused, m_blink.visible(theme, m_input.mode(), focused, m_now));
        } else if (Buffer* b = buffer(view.id)) {
            b->draw(canvas, view.px, focused);
        }
    }
    if (!m_input.consoleOpen()) {
        drawFocusOutline(canvas, m_views, m_focused);
    }

    StatusLine status;
    if (const Buffer* b = buffer(m_focused)) {
        status = b->status();
    } else {
        const auto t = currentText();
        status.name = t && !t->state().path.empty()
                          ? std::filesystem::path(t->state().path).filename().string()
                          : "[No Name]";
        status.dirty = t && t->state().modified;
        if (t) {
            status.fields = {std::to_string(t->state().line) + ":" + std::to_string(t->state().column)};
        }
    }
    status.mode = m_input.mode();
    const Rect statusRect{0, area.bottom(), width, statusH};
    if (m_finderMode) {
        status.fields.insert(status.fields.begin(), "[" + m_pages[m_page].name + "]");
        if (auto it = m_assets.find(m_pages[m_page].name); it != m_assets.end()) {
            status.name = it->second.lexically_relative(m_root).string();
            status.dirty = m_catalog.dirty && m_catalog.dirty(it->second);
        }
    }
    const auto statusLayout = layoutStatusLine(status, statusRect, theme, m);
    m_workspaceButton = m_finderMode && statusLayout.cells.size() > 2 ? statusLayout.cells[2].rect : Rect{};
    drawStatusLine(canvas, statusLayout);

    auto command = commandLineView(m_input);
    if (m_text && m_text->prompt().visible && !m_input.hostCommandActive() && !m_input.consoleOpen()) {
        const auto& prompt = m_text->prompt();
        command.mode = Mode::Command;
        command.text = prompt.prefix + prompt.text;
        command.cursor =
            codepointCount(prompt.prefix + prompt.text.substr(0, static_cast<std::size_t>(prompt.cursor)));
    }
    const Rect commandRect{0, statusRect.bottom(), width, cmdH};
    drawCommandLine(canvas, layoutCommandLine(command, commandRect, theme, m));
    drawTextPopup(over, m);
    if (m_input.consoleOpen()) {
        drawConsole(
            over,
            layoutConsole(m_input.consoleLog(), m_input.consoleInput(), {0, 0, width, height}, theme, m));
    }
    if (m_help.open) {
        m_helpLayout = layoutKeyHelp(m_help, {0, 0, width, height}, theme, m);
        m_help.scroll = m_helpLayout.scroll;
        drawKeyHelp(over, m_helpLayout);
    }
    if (m_wk.open) {
        Rect anchor{0, menuH, width, area.h};
        for (const auto& v : m_views) {
            if (v.id == m_focused) {
                anchor = v.px;
            }
        }
        m_wkLayout = layoutWhichKey(m_wk, anchor, {0, 0, width, height}, theme, m);
        drawWhichKey(over, m_wkLayout);
    } else {
        m_wkLayout = {};
    }
    drawMenuPopup(over, m_menuLayout);
    if (finderOpen()) {
        m_finder.draw(over, area, m_scopes, *m_finderScope);
    }
}

void Workspace::registerBuffer(std::string type, BufferFactory factory) {
    m_factories[std::move(type)] = std::move(factory);
}

void Workspace::replacePanels(std::string_view type, const BufferFactory& factory) {
    auto replace = [&](auto& buffers) {
        for (auto& [id, panel] : buffers) {
            if (panel && panel->type() == type) {
                panel = factory({});
            }
        }
    };
    replace(m_buffers);
    for (auto& page : m_pages) {
        replace(page.buffers);
    }
}

std::string Workspace::saveLayout() const {
    const auto& editor = m_pages.front();
    const auto& tree = m_page ? editor.tree : m_tree;
    const auto& texts = m_page ? editor.texts : m_texts;
    const auto& buffers = m_page ? editor.buffers : m_buffers;
    const auto focusId = m_page ? editor.focus : m_focused;
    const auto side = m_page ? editor.explorer : m_explorer;
    std::ostringstream out;
    out << "korin-ui-layout 1\n";
    if (m_page) {
        out << "page 1 " << workspaceTab() << '\n';
    }
    if (tree.contains(focusId)) {
        out << "focus " << focusId << '\n';
    }
    for (const WindowId id : tree.windows()) {
        std::string line;
        if (texts.contains(id)) {
            line = "text " + std::to_string(id) + " " + texts.at(id)->state().path;
        } else if (id == side && m_files) {
            line = "explorer " + std::to_string(id) + " " + m_files->root().string();
        } else if (const Buffer* b = buffers.contains(id) ? buffers.at(id).get() : nullptr;
                   b && !b->type().empty()) {
            line = "buffer " + std::to_string(id) + " " + b->type();
            if (const auto state = b->save(); !state.empty()) {
                line += " " + state;
            }
        } else {
            line = "empty " + std::to_string(id);
        }
        if (line.find('\n') != std::string::npos) {
            return {}; // would break the file
        }
        out << line << '\n';
        if (id == side && m_sidebarIndex) {
            out << "active " << id << " " << m_sidebar[m_sidebarIndex - 1]->type() << '\n';
        }
    }
    out << "tree\n" << tree.serialize();
    return out.str();
}

CommandResult Workspace::loadLayout(std::string_view text, bool force) {
    constexpr std::string_view kBad = "E9011: Not a korin layout";

    struct Entry {
        std::string kind, rest; // rest: path, folder, or "type state"
    };

    std::map<WindowId, Entry> entries;
    std::string page = "Editor";
    std::map<WindowId, std::string> active;
    WindowId wantFocus = kNoWindow;
    std::istringstream in{std::string(text)};
    std::string line;
    if (!std::getline(in, line) || trim(line) != "korin-ui-layout 1") {
        return {false, std::string(kBad)};
    }
    bool treeFound = false;
    while (std::getline(in, line)) {
        if (trim(line) == "tree") {
            treeFound = true;
            break;
        }
        const auto sp = line.find(' ');
        const std::string kind = line.substr(0, sp);
        std::string rest = sp == std::string::npos ? "" : line.substr(sp + 1);
        const auto sp2 = rest.find(' ');
        const auto parsedId = detail::parseInt<long long>(std::string_view(rest).substr(0, sp2));
        if (!parsedId) {
            return {false, std::string(kBad)};
        }
        const long long id = *parsedId;
        if (id <= 0 || id > 0xFFFFFFFFll) {
            return {false, std::string(kBad)};
        }
        const std::string tail = sp2 == std::string::npos ? "" : rest.substr(sp2 + 1);
        if (kind == "focus") {
            wantFocus = static_cast<WindowId>(id);
        } else if (kind == "page") {
            page = tail;
        } else if (kind == "active") {
            active[static_cast<WindowId>(id)] = tail;
        } else if (kind == "text" || kind == "explorer" || kind == "buffer" || kind == "empty") {
            entries[static_cast<WindowId>(id)] = {kind, tail};
        } else {
            return {false, std::string(kBad)};
        }
    }
    if (!treeFound) {
        return {false, std::string(kBad)};
    }
    std::ostringstream treeText;
    treeText << in.rdbuf();
    auto tree = LayoutTree::parse(treeText.str());
    if (!tree) {
        return {false, std::string(kBad) + ": bad window tree"};
    }
    if (!force && hiddenDirty()) {
        return {false, "E37: Hidden document has unsaved changes"};
    }

    if (!force) {
        for (const auto& [id, view] : m_page ? m_pages.front().texts : m_texts) {
            if (view->state().modified) {
                return {false, "E37: No write since last change (add ! to override)"};
            }
        }
    }

    if (auto result = showWorkspaceTab("Editor"); !result.ok) {
        return result;
    }
    for (std::size_t i = 1; i < m_pages.size(); ++i) {
        auto& p = m_pages[i];
        p = Page{p.name, p.center, p.right, p.rightWidth};
    }
    // Everything shown now goes; the file's windows replace it.
    discardHidden();
    m_input.setTextBuffer(nullptr);
    for (const auto& [id, view] : m_texts) {
        if (m_text) {
            m_text->close(*view, true);
        }
    }
    m_texts.clear();
    m_buffers.clear();
    m_sidebarIndex = 0;
    m_explorer = m_previous = m_lastText = kNoWindow;
    m_help.open = m_wk.open = false;
    m_tree = std::move(*tree);
    relayout();

    std::vector<std::string> problems;
    const auto newText = [&](WindowId id, const std::string& path) {
        if (!m_text) {
            return;
        }
        detail::guarded(
            [&] {
                auto view = m_text->createView();
                m_texts[id] = view;
                if (m_lastText == kNoWindow) {
                    m_lastText = id;
                }
                if (!path.empty()) {
                    if (auto r = view->edit(path); !r.ok) {
                        problems.push_back(r.message);
                    }
                }
            },
            [&](const char* what) { problems.push_back(what); });
    };
    for (const WindowId id : m_tree.windows()) {
        const auto it = entries.find(id);
        const Entry e = it == entries.end() ? Entry{"empty", ""} : it->second;
        if (e.kind == "text") {
            newText(id, e.rest);
        } else if (e.kind == "explorer" && m_explorer == kNoWindow) {
            namespace fs = std::filesystem;
            std::error_code ec;
            const fs::path root = fs::is_directory(e.rest, ec) ? fs::path(e.rest) : fs::current_path(ec);
            m_files = std::make_unique<FileTree>(root.lexically_normal());
            m_explorer = id;
            m_buffers[id] = std::make_shared<Explorer>(*this);
            setupSidebar();
        } else if (e.kind == "buffer") {
            const auto sp = e.rest.find(' ');
            const std::string type = e.rest.substr(0, sp);
            const std::string state = sp == std::string::npos ? "" : e.rest.substr(sp + 1);
            std::shared_ptr<Buffer> b;
            if (const auto f = m_factories.find(type); f != m_factories.end() && f->second) {
                b = f->second(state);
            }
            if (b) {
                m_buffers[id] = std::move(b);
            } else {
                problems.push_back("no buffer type \"" + type + "\"");
                newText(id, {});
            }
        } else {
            newText(id, {});
        }
        if (isExplorer(id) && active.contains(id)) {
            for (std::size_t i = 0; i < m_sidebar.size(); ++i) {
                if (m_sidebar[i]->type() == active.at(id)) {
                    m_sidebarIndex = i + 1;
                }
            }
        }
    }
    m_focused = kNoWindow;
    const WindowId first = m_tree.windows().front();
    WindowId target = m_tree.contains(wantFocus) ? wantFocus : first;
    focus(target);
    if (auto result = showWorkspaceTab(page); !result.ok) {
        problems.push_back(result.message);
    }
    m_back.clear();
    m_forward.clear();
    m_assets.clear();
    m_recent.clear();
    if (!problems.empty()) {
        std::string msg = "layout loaded with problems: " + problems.front();
        if (problems.size() > 1) {
            msg += " (+" + std::to_string(problems.size() - 1) + " more)";
        }
        return {false, msg};
    }
    return {true, "layout loaded: " + std::to_string(m_tree.windowCount()) + " windows"};
}

} // namespace kr::ui
