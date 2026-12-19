#include "korin/ui/showcase.h"

#include "korin/ui/console.h"
#include "korin/ui/draw_list.h"
#include "korin/ui/finder.h"
#include "korin/ui/menu_bar.h"
#include "korin/ui/settings_view.h"
#include "korin/ui/status_line.h"
#include "korin/ui/tree_view.h"
#include "korin/ui/which_key.h"

#include <algorithm>
#include <array>
#include <deque>
#include <string>

namespace kr::ui {

namespace {

int rowsFor(int px, const CellMetrics& m) {
    const int h = std::max(1, m.cellH());
    return (px + h - 1) / h;
}

// --- MenuBar: the editor demo's bar, Scene current ----------------------------------

MenuBar menuSample() {
    MenuBar b;
    b.name = "engine";
    b.tagline = "sandbox · vulkan · debug";
    b.menu("Scene");
    b.menu("Assets");
    b.add("Build", {.label = "Build game", .command = "BuildGame", .keys = "<leader>b"});
    b.add("Build", {.label = "Clean build", .command = "BuildGame!", .keys = "<leader>B"});
    b.addSeparator("Build");
    b.add("Build", {.label = "Show grid", .command = "ToggleGrid", .checked = [] { return true; }});
    b.add("Build", {.label = "Start debugger", .command = "DebugStart", .keys = "<F5>", .enabled = false});
    b.menu("Run");
    b.menu("Help");
    b.current = 0;
    return b;
}

// The bar with its Build menu open, so the sample shows the dropdown too.
MenuBarState menuSampleState(const MenuBar& b) {
    MenuBarState st;
    menuBarOpen(b, st, 2);
    st.selected = 1;
    return st;
}

int menuRows(const Theme& th, const CellMetrics& m) {
    const MenuBar b = menuSample();
    const Rect big{0, 0, 1 << 16, 1 << 16};
    const auto l = layoutMenuBar(b, menuSampleState(b), {0, 0, big.w, menuBarHeight(th, m)}, big, th, m);
    return rowsFor(l.popup.bottom(), m);
}

void drawMenu(Canvas& c, Rect r) {
    const MenuBar b = menuSample();
    const Rect bar{r.x, r.y, r.w, menuBarHeight(c.theme(), c.metrics())};
    const auto l = layoutMenuBar(b, menuSampleState(b), bar, r, c.theme(), c.metrics());
    drawMenuBar(c, l);
    drawMenuPopup(c, l);
}

// --- StatusLine: the board's three rows, stacked -------------------------------------

std::array<StatusLine, 3> statusSamples() {
    StatusLine normal{Mode::Normal, "scripts/player.lua", true, {"lua", "6:5", "54%", "16.6 ms"}};
    StatusLine insert{Mode::Insert, "scripts/player.lua", true, {"[build failed]", "6:12"}};
    StatusLine visual{Mode::Visual, "scenes/level_01.scene", false, {"scene", "12:1"}};
    return {normal, insert, visual};
}

int statusRows(const Theme& th, const CellMetrics& m) {
    return rowsFor(3 * statusLineHeight(th, m), m);
}

void drawStatus(Canvas& c, Rect r) {
    const int h = statusLineHeight(c.theme(), c.metrics());
    int y = r.y;
    for (const auto& s : statusSamples()) {
        drawStatusLine(c, layoutStatusLine(s, {r.x, y, r.w, h}, c.theme(), c.metrics()));
        y += h;
    }
}

// --- CommandLine: a message with pending keys, then INSERT ---------------------------

int commandRows(const Theme&, const CellMetrics&) {
    return 2;
}

void drawCommand(Canvas& c, Rect r) {
    const int h = commandLineHeight(c.metrics());
    CommandLineView msg;
    msg.message = {true, "saved, built in 6 ms"};
    msg.pending = "<C-w>";
    CommandLineView ins;
    ins.mode = Mode::Insert;
    drawCommandLine(c, layoutCommandLine(msg, {r.x, r.y, r.w, h}, c.theme(), c.metrics()));
    drawCommandLine(c, layoutCommandLine(ins, {r.x, r.y + h, r.w, h}, c.theme(), c.metrics()));
}

// --- Console: a short log and the prompt ---------------------------------------------

constexpr int kConsoleRows = 6; // 5 log lines + the prompt

// The console sizes itself from the window it covers; the sample's theme asks for the
// whole rect, so it gets exactly kConsoleRows.
Theme consoleTheme(const Theme& th) {
    Theme t = th;
    t.console.heightRatio = 1.0f;
    return t;
}

int consolePx(const Theme& th, const CellMetrics& m) {
    return kConsoleRows * m.cellH() + 2 * m.px(th.spacing.s3) + m.px(th.lines.border);
}

int consoleRows(const Theme& th, const CellMetrics& m) {
    return rowsFor(consolePx(th, m), m);
}

void drawConsoleSample(Canvas& c, Rect r) {
    using K = ConsoleLine::Kind;
    const std::deque<ConsoleLine> log = {
        {K::Input, "map level_01"},
        {K::Output, "loaded 31 entities, 9 materials, 1 light"},
        {K::Input, "r_vsync 1"},
        {K::Output, "r_vsync is \"1\""},
        {K::Error, "couldn't load map: no such file"},
    };
    const LineEditor input;
    const Theme th = consoleTheme(c.theme());
    const Rect win{r.x, r.y, r.w, consolePx(c.theme(), c.metrics())};
    drawConsole(c, layoutConsole(log, input, win, th, c.metrics()));
}

// --- TreeView: the design system preview, focused, on a chrome side panel ------------

TreeView treeSample() {
    TreeView t;
    t.items = {
        {"scenes/", 0, true, true},
        {"level_01.scene", 1},
        {"menu.scene", 1},
        {"scripts/", 0, true, true},
        {"player.lua", 1, false, false, "", true},
        {"camera.lua", 1},
        {"shaders/", 0, true, false, "6"},
        {"grid_overlay.frag", 1},
        {"textures/", 0, true, false, "14"},
        {"props", 0, true, false, "24"},
        {"project.lua", 0},
    };
    t.active = 1;
    t.cursor = 5;
    t.focused = true;
    return t;
}

constexpr int kTreeSampleRows = 10; // visible items of treeSample()
constexpr int kTreeSampleCols = 36; // the preview's 360 px side panel

int treeRows(const Theme& th, const CellMetrics& m) {
    return kTreeSampleRows + rowsFor(2 * m.px(th.spacing.s3), m);
}

void drawTree(Canvas& c, Rect r) {
    const CellMetrics& m = c.metrics();
    const int pad = m.px(c.theme().spacing.s3);
    const Rect panel{r.x, r.y, std::min(r.w, kTreeSampleCols * m.cellW()), r.h};
    c.fill(panel, Token::Chrome);
    const Rect inner{
        panel.x + pad, panel.y + pad, std::max(0, panel.w - 2 * pad), kTreeSampleRows * m.cellH()};
    drawTreeView(c, layoutTreeView(treeSample(), inner, c.theme(), m));
}

// --- WhichKey: the keys after <leader>, at the bottom right of a panel ---------------

WhichKey whichKeySample() {
    WhichKey wk;
    wk.open = true;
    wk.title = "scene.lua";
    wk.prefixText = "Space";
    wk.items = {{"b", "build the game"},
                {"B", "clean build"},
                {"d", "start the debugger"},
                {"e", "toggle explorer"},
                {"f", "+find", true},
                {"w", "+windows", true},
                {"?", "which key"}};
    return wk;
}

constexpr int kWhichKeySampleCols = 60;

WhichKeyLayout whichKeySampleLayout(Rect r, const Theme& th, const CellMetrics& m) {
    const Rect panel{r.x, r.y, std::min(r.w, kWhichKeySampleCols * m.cellW()), r.h};
    return layoutWhichKey(whichKeySample(), panel, panel, th, m);
}

int whichKeyRows(const Theme& th, const CellMetrics& m) {
    const Rect big{0, 0, 200 * m.cellW(), 200 * m.cellH()};
    return rowsFor(whichKeySampleLayout(big, th, m).box.h, m);
}

void drawWhichKeySample(Canvas& c, Rect r) {
    const Rect big{r.x, r.y, r.w, 200 * c.metrics().cellH()};
    auto l = whichKeySampleLayout(big, c.theme(), c.metrics());
    // Laid out against a tall panel, then moved to the top left of the sample rect.
    const int dx = r.x - l.box.x, dy = r.y - l.box.y;
    for (Rect* b : {&l.box, &l.titleBar, &l.foot}) {
        b->x += dx, b->y += dy;
    }
    for (auto& t : l.title) {
        t.x += dx;
    }
    for (auto& t : l.footRuns) {
        t.x += dx;
    }
    for (auto& cell : l.cells) {
        cell.y += dy, cell.key.x += dx, cell.label.x += dx;
    }
    drawWhichKey(c, l);
}

// --- Catalog ---------------------------------------------------------------------------

using G = ShowcaseGroup;

constexpr ShowcaseEntry kCatalog[] = {
    {"MenuBar",
     G::Layout,
     "The top bar, drawn like a PopupMenu on its side: one row of items, key letters in accent, "
     "the current item on line.",
     menuRows,
     drawMenu},
    {"TabStrip",
     G::Layout,
     "A row of buffer tabs drawn like the MenuBar: number keys in accent, the active tab on line."},
    {"Panel",
     G::Layout,
     "A section of a side panel or a box inside content: a title bar on bar over a chrome body."},
    {"ContextPanel",
     G::Layout,
     "The right side panel: follows the selection, filters with /, links every group to its "
     "source and shows the console command for the field you edit."},
    {"StatusLine",
     G::Layout,
     "The line under the content: mode, file, type, position and other short facts in small "
     "muted on chrome.",
     statusRows,
     drawStatus},
    {"CommandLine",
     G::Layout,
     "The Quake-style prompt line under the status line, and the console log that grows from it.",
     commandRows,
     drawCommand},
    {"TreeView",
     G::Navigation,
     "A file or scene tree laid out in three columns: marker, name, meta.",
     treeRows,
     drawTree},
    {"PopupMenu",
     G::Navigation,
     "Completion lists, dropdowns and context menus: a chrome box with a stroke-1 line border "
     "and no shadow."},
    {"Finder",
     G::Navigation,
     "Search workspaces, files and actions.",
     [](const Theme&, const CellMetrics&) { return 7; },
     [](Canvas& c, Rect r) {
         Finder f;
         f.reset({{"scene", "Scene", "previous", "World / Player"},
                  {"editor", "Editor", "current", "player.cpp [+]"}});
         f.draw(c, r, {{"workspaces", "Workspaces"}, {"files", "Files"}, {"actions", "Actions"}}, 0);
     }},
    {"WhichKey",
     G::Navigation,
     "The keys you can press next, after a prefix such as the leader: keys in accent, groups "
     "in link with a +.",
     whichKeyRows,
     drawWhichKeySample},
    {"Button", G::Controls, "A square button on raised with a stroke-1 line border and a text label."},
    {"TextInput",
     G::Controls,
     "A one-line text field on code_bg with a stroke-1 line border and a bar cursor."},
    {"Toggle", G::Controls, "Checkboxes and radios drawn as text: [x] / [ ] and (*) / ( )."},
    {"Slider",
     G::Controls,
     "Value controls drawn as text: a bracket slider [======|-----] 0.55 and a stepper number "
     "field ◂ 60 ▸."},
    {"Settings",
     G::Controls,
     "The settings panel (:Settings): one row per setting under its section, values as "
     "toggles, steppers and text; * marks a changed setting.",
     [](const Theme&, const CellMetrics&) { return 6; },
     [](Canvas& c, Rect r) {
         Settings s;
         s.add({.path = "Shortcuts.leader",
                .label = "leader key",
                .help = "<leader> in mappings",
                .value = std::string("<Space>")});
         s.add({.path = "Game.fov", .label = "field of view", .value = 90, .range = std::pair{60, 120}});
         s.add({.path = "Game.vsync", .label = "vertical sync", .value = true, .restart = true});
         s.set("Game.fov", 100);
         SettingsBuffer panel(s);
         panel.draw(c, r, true);
     }},
    {"Progress",
     G::Feedback,
     "A row of segments with a 4 px gap: done ones filled muted, the current one accent, the "
     "rest hollow with a stroke-1 muted border."},
    {"Diagnostic",
     G::Feedback,
     "Compiler-style messages laid out in rows: kind, location and message, flag. Never color "
     "alone."},
    {"CodeBlock",
     G::Text,
     "Code on code_bg with a language tab, a relative-number gutter, syntax colors and the text "
     "cursor."},
    {"Table", G::Text, "A data table with a stroke-1 line border on every cell."},
};

// The console log sample, drawn under the CommandLine sample (same component).
constexpr ShowcaseEntry kConsoleSample = {"CommandLine", G::Layout, "", consoleRows, drawConsoleSample};

// --- Page model: what sits on which page row -------------------------------------------

struct PageText {
    int row;
    std::vector<TextRun> runs; // x relative to the area's left edge
};

struct PageSample {
    int row, rows;
    const ShowcaseEntry* entry;
    int x; // relative
};

struct Page {
    std::vector<PageText> texts;
    std::vector<int> separatorRows;
    std::vector<PageSample> samples;
    int rows = 0;
};

Page buildPage(int width, const Theme& th, const CellMetrics& m) {
    Page p;
    const int adv = std::max(1, m.cellW());
    const int pad = m.px(th.spacing.s5);
    const int cols = std::max(0, (width - 2 * pad) / adv);
    const int contentX = pad + kShowcaseNameCols * adv;
    const int contentCols = std::max(0, cols - kShowcaseNameCols);
    int row = 1; // a blank row above the title

    auto text = [&](int r, int x, std::string s, Token color, bool bold, int room) {
        s = ellipsize(s, room);
        if (s.empty()) {
            return;
        }
        auto it = std::find_if(p.texts.begin(), p.texts.end(), [&](const PageText& t) { return t.row == r; });
        if (it == p.texts.end()) {
            it = p.texts.insert(p.texts.end(), PageText{r, {}});
        }
        it->runs.push_back({x, std::move(s), color, bold});
    };
    auto heading = [&](const char* marker, std::string_view title) {
        const int mlen = codepointCount(marker);
        text(row, pad, marker, Token::Accent, true, cols);
        text(row, pad + (mlen + 1) * adv, std::string(title), Token::Text, true, cols - mlen - 1);
        return mlen + 1 + static_cast<int>(title.size());
    };

    // Header: title on the left, the implemented count on the right if it fits.
    const int titleCols = heading("#", "components");
    const std::string count = "frame_time UI · " + std::to_string(showcaseImplementedCount()) + " of " +
                              std::to_string(showcaseCatalog().size()) + " implemented";
    const int countCols = codepointCount(count);
    if (titleCols + 2 + countCols <= cols) {
        text(row, pad + (cols - countCols) * adv, count, Token::Muted, false, countCols);
    }
    row += 2;

    bool first = true;
    G group{};
    for (const auto& e : showcaseCatalog()) {
        if (first || e.group != group) {
            if (!first) {
                p.separatorRows.push_back(row++);
            }
            heading("##", showcaseGroupName(e.group));
            row += 2;
            group = e.group;
            first = false;
        }
        text(row, pad, std::string(e.name), Token::Text, false, std::min(kShowcaseNameCols - 1, cols));
        if (e.implemented()) {
            const int n = e.sampleRows(th, m);
            p.samples.push_back({row, n, &e, contentX});
            row += n;
            if (e.drawSample == drawCommand) { // the console is CommandLine's log
                const int k = kConsoleSample.sampleRows(th, m);
                p.samples.push_back({row, k, &kConsoleSample, contentX});
                row += k;
            }
        } else {
            text(row, contentX, "not implemented", Token::Muted, false, contentCols);
            ++row;
        }
        text(row, contentX, std::string(e.summary), Token::Muted, false, contentCols);
        row += 2;
    }
    p.rows = row;
    return p;
}

} // namespace

std::string_view showcaseGroupName(ShowcaseGroup g) {
    switch (g) {
    case G::Layout:
        return "Layout";
    case G::Navigation:
        return "Navigation";
    case G::Controls:
        return "Controls";
    case G::Feedback:
        return "Feedback";
    case G::Text:
        return "Text";
    }
    return {};
}

std::span<const ShowcaseEntry> showcaseCatalog() {
    return kCatalog;
}

int showcaseImplementedCount() {
    return static_cast<int>(std::count_if(
        std::begin(kCatalog), std::end(kCatalog), [](const ShowcaseEntry& e) { return e.implemented(); }));
}

ShowcaseLayout
layoutShowcase(const ShowcaseState& state, Rect area, const Theme& theme, const CellMetrics& m) {
    ShowcaseLayout l;
    l.area = area;
    l.textH = m.cellH();
    const int h = std::max(1, m.cellH());
    const Page page = buildPage(area.w, theme, m);
    l.pageRows = std::max(0, area.h / h);
    l.contentRows = page.rows;
    l.scrollRows = std::clamp(state.scrollRows, 0, std::max(0, page.rows - l.pageRows));

    const int first = l.scrollRows, last = l.scrollRows + l.pageRows; // [first, last)
    auto yOf = [&](int row) { return area.y + (row - first) * h; };

    for (const auto& t : page.texts) {
        if (t.row < first || t.row >= last) {
            continue;
        }
        ShowcaseRow r{yOf(t.row), t.runs};
        for (auto& run : r.runs) {
            run.x += area.x;
        }
        l.rows.push_back(std::move(r));
    }
    const int pad = m.px(theme.spacing.s5);
    for (int row : page.separatorRows) {
        if (row >= first && row < last) {
            l.separators.push_back({area.x + pad, yOf(row), std::max(0, area.w - 2 * pad), h});
        }
    }
    for (const auto& s : page.samples) {
        if (s.row < first || s.row + s.rows > last) {
            continue;
        }
        const int x = area.x + s.x;
        l.samples.push_back({s.entry, {x, yOf(s.row), std::max(0, area.right() - pad - x), s.rows * h}});
    }
    return l;
}

void drawShowcase(Canvas& c, const ShowcaseLayout& l) {
    c.fill(l.area, Token::Editor);
    for (const auto& sep : l.separators) {
        c.hline(sep.x, sep.y + sep.h / 2, sep.w, c.theme().lines.border, Token::Line, LineStyle::Dashed);
    }
    for (const auto& row : l.rows) {
        for (const auto& r : row.runs) {
            c.text(r.x, row.y, l.textH, FontRole::Grid, r.color, r.text, r.bold);
        }
    }
    for (const auto& s : l.samples) {
        if (s.rect.w > 0) {
            s.entry->drawSample(c, s.rect);
        }
    }
}

bool showcaseKey(ShowcaseState& st, const KeyEvent& ev, const ShowcaseLayout& l) {
    const int maxScroll = std::max(0, l.contentRows - l.pageRows);
    const int half = std::max(1, l.pageRows / 2);
    const bool g = st.pendingG;
    st.pendingG = false;
    int to = st.scrollRows;
    if (ev.mods == ModNone && (ev.key == U'j' || ev.key == key::kDown)) {
        to += 1;
    } else if (ev.mods == ModNone && (ev.key == U'k' || ev.key == key::kUp)) {
        to -= 1;
    } else if (ev.ctrlOnly() && ev.key == U'd') {
        to += half;
    } else if (ev.ctrlOnly() && ev.key == U'u') {
        to -= half;
    } else if (ev.mods == ModNone && ev.key == U'G') {
        to = maxScroll;
    } else if (ev.mods == ModNone && ev.key == U'g') {
        if (!g) {
            st.pendingG = true;
            return true;
        }
        to = 0;
    } else {
        return false;
    }
    st.scrollRows = std::clamp(to, 0, maxScroll);
    return true;
}

StatusLine ShowcaseBuffer::status() const {
    StatusLine s;
    s.name = "[showcase]";
    s.fields = {std::to_string(showcaseImplementedCount()) + " of " +
                std::to_string(showcaseCatalog().size()) + " components"};
    return s;
}

void ShowcaseBuffer::draw(Canvas& canvas, Rect px, bool) {
    m_layout = layoutShowcase(m_state, px, canvas.theme(), canvas.metrics());
    m_state.scrollRows = m_layout.scrollRows;
    drawShowcase(canvas, m_layout);
}

} // namespace kr::ui
