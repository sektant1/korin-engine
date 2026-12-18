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

int rows_for(int px, const CellMetrics& m) {
    const int h = std::max(1, m.cell_h());
    return (px + h - 1) / h;
}

// --- MenuBar: the editor demo's bar, Scene current ----------------------------------

MenuBar menu_sample() {
    MenuBar b;
    b.name = "engine";
    b.tagline = "sandbox · vulkan · debug";
    b.menu("Scene");
    b.menu("Assets");
    b.add("Build", {.label = "Build game", .command = "BuildGame", .keys = "<leader>b"});
    b.add("Build", {.label = "Clean build", .command = "BuildGame!", .keys = "<leader>B"});
    b.add_separator("Build");
    b.add("Build", {.label = "Show grid", .command = "ToggleGrid", .checked = [] { return true; }});
    b.add("Build", {.label = "Start debugger", .command = "DebugStart", .keys = "<F5>", .enabled = false});
    b.menu("Run");
    b.menu("Help");
    b.current = 0;
    return b;
}

// The bar with its Build menu open, so the sample shows the dropdown too.
MenuBarState menu_sample_state(const MenuBar& b) {
    MenuBarState st;
    menu_bar_open(b, st, 2);
    st.selected = 1;
    return st;
}

int menu_rows(const Theme& th, const CellMetrics& m) {
    const MenuBar b = menu_sample();
    const Rect big{0, 0, 1 << 16, 1 << 16};
    const auto L =
        layout_menu_bar(b, menu_sample_state(b), {0, 0, big.w, menu_bar_height(th, m)}, big, th, m);
    return rows_for(L.popup.bottom(), m);
}

void draw_menu(Canvas& c, Rect r) {
    const MenuBar b = menu_sample();
    const Rect bar{r.x, r.y, r.w, menu_bar_height(c.theme(), c.metrics())};
    const auto L = layout_menu_bar(b, menu_sample_state(b), bar, r, c.theme(), c.metrics());
    draw_menu_bar(c, L);
    draw_menu_popup(c, L);
}

// --- StatusLine: the board's three rows, stacked -------------------------------------

std::array<StatusLine, 3> status_samples() {
    StatusLine normal{Mode::normal, "scripts/player.lua", true, {"lua", "6:5", "54%", "16.6 ms"}};
    StatusLine insert{Mode::insert, "scripts/player.lua", true, {"[build failed]", "6:12"}};
    StatusLine visual{Mode::visual, "scenes/level_01.scene", false, {"scene", "12:1"}};
    return {normal, insert, visual};
}

int status_rows(const Theme& th, const CellMetrics& m) {
    return rows_for(3 * status_line_height(th, m), m);
}

void draw_status(Canvas& c, Rect r) {
    const int h = status_line_height(c.theme(), c.metrics());
    int y = r.y;
    for (const auto& s : status_samples()) {
        draw_status_line(c, layout_status_line(s, {r.x, y, r.w, h}, c.theme(), c.metrics()));
        y += h;
    }
}

// --- CommandLine: a message with pending keys, then INSERT ---------------------------

int command_rows(const Theme&, const CellMetrics&) {
    return 2;
}

void draw_command(Canvas& c, Rect r) {
    const int h = command_line_height(c.metrics());
    CommandLineView msg;
    msg.message = {true, "saved, built in 6 ms"};
    msg.pending = "<C-w>";
    CommandLineView ins;
    ins.mode = Mode::insert;
    draw_command_line(c, layout_command_line(msg, {r.x, r.y, r.w, h}, c.theme(), c.metrics()));
    draw_command_line(c, layout_command_line(ins, {r.x, r.y + h, r.w, h}, c.theme(), c.metrics()));
}

// --- Console: a short log and the prompt ---------------------------------------------

constexpr int kConsoleRows = 6; // 5 log lines + the prompt

// The console sizes itself from the window it covers; the sample's theme asks for the
// whole rect, so it gets exactly kConsoleRows.
Theme console_theme(const Theme& th) {
    Theme t = th;
    t.console.height_ratio = 1.0f;
    return t;
}

int console_px(const Theme& th, const CellMetrics& m) {
    return kConsoleRows * m.cell_h() + 2 * m.px(th.spacing.s3) + m.px(th.lines.border);
}

int console_rows(const Theme& th, const CellMetrics& m) {
    return rows_for(console_px(th, m), m);
}

void draw_console_sample(Canvas& c, Rect r) {
    using K = ConsoleLine::Kind;
    const std::deque<ConsoleLine> log = {
        {K::input, "map level_01"},
        {K::output, "loaded 31 entities, 9 materials, 1 light"},
        {K::input, "r_vsync 1"},
        {K::output, "r_vsync is \"1\""},
        {K::error, "couldn't load map: no such file"},
    };
    const LineEditor input;
    const Theme th = console_theme(c.theme());
    const Rect win{r.x, r.y, r.w, console_px(c.theme(), c.metrics())};
    draw_console(c, layout_console(log, input, win, th, c.metrics()));
}

// --- TreeView: the design system preview, focused, on a chrome side panel ------------

TreeView tree_sample() {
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

constexpr int kTreeSampleRows = 10; // visible items of tree_sample()
constexpr int kTreeSampleCols = 36; // the preview's 360 px side panel

int tree_rows(const Theme& th, const CellMetrics& m) {
    return kTreeSampleRows + rows_for(2 * m.px(th.spacing.s3), m);
}

void draw_tree(Canvas& c, Rect r) {
    const CellMetrics& m = c.metrics();
    const int pad = m.px(c.theme().spacing.s3);
    const Rect panel{r.x, r.y, std::min(r.w, kTreeSampleCols * m.cell_w()), r.h};
    c.fill(panel, Token::chrome);
    const Rect inner{
        panel.x + pad, panel.y + pad, std::max(0, panel.w - 2 * pad), kTreeSampleRows * m.cell_h()};
    draw_tree_view(c, layout_tree_view(tree_sample(), inner, c.theme(), m));
}

// --- WhichKey: the keys after <leader>, at the bottom right of a panel ---------------

WhichKey which_key_sample() {
    WhichKey wk;
    wk.open = true;
    wk.title = "scene.lua";
    wk.prefix_text = "Space";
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

WhichKeyLayout which_key_sample_layout(Rect r, const Theme& th, const CellMetrics& m) {
    const Rect panel{r.x, r.y, std::min(r.w, kWhichKeySampleCols * m.cell_w()), r.h};
    return layout_which_key(which_key_sample(), panel, panel, th, m);
}

int which_key_rows(const Theme& th, const CellMetrics& m) {
    const Rect big{0, 0, 200 * m.cell_w(), 200 * m.cell_h()};
    return rows_for(which_key_sample_layout(big, th, m).box.h, m);
}

void draw_which_key_sample(Canvas& c, Rect r) {
    const Rect big{r.x, r.y, r.w, 200 * c.metrics().cell_h()};
    auto L = which_key_sample_layout(big, c.theme(), c.metrics());
    // Laid out against a tall panel, then moved to the top left of the sample rect.
    const int dx = r.x - L.box.x, dy = r.y - L.box.y;
    for (Rect* b : {&L.box, &L.title_bar, &L.foot}) {
        b->x += dx, b->y += dy;
    }
    for (auto& t : L.title) {
        t.x += dx;
    }
    for (auto& t : L.foot_runs) {
        t.x += dx;
    }
    for (auto& cell : L.cells) {
        cell.y += dy, cell.key.x += dx, cell.label.x += dx;
    }
    draw_which_key(c, L);
}

// --- Catalog ---------------------------------------------------------------------------

using G = ShowcaseGroup;

constexpr ShowcaseEntry kCatalog[] = {
    {"MenuBar",
     G::layout,
     "The top bar, drawn like a PopupMenu on its side: one row of items, key letters in accent, "
     "the current item on line.",
     menu_rows,
     draw_menu},
    {"TabStrip",
     G::layout,
     "A row of buffer tabs drawn like the MenuBar: number keys in accent, the active tab on line."},
    {"Panel",
     G::layout,
     "A section of a side panel or a box inside content: a title bar on bar over a chrome body."},
    {"ContextPanel",
     G::layout,
     "The right side panel: follows the selection, filters with /, links every group to its "
     "source and shows the console command for the field you edit."},
    {"StatusLine",
     G::layout,
     "The line under the content: mode, file, type, position and other short facts in small "
     "muted on chrome.",
     status_rows,
     draw_status},
    {"CommandLine",
     G::layout,
     "The Quake-style prompt line under the status line, and the console log that grows from it.",
     command_rows,
     draw_command},
    {"TreeView",
     G::navigation,
     "A file or scene tree laid out in three columns: marker, name, meta.",
     tree_rows,
     draw_tree},
    {"PopupMenu",
     G::navigation,
     "Completion lists, dropdowns and context menus: a chrome box with a stroke-1 line border "
     "and no shadow."},
    {"Finder",
     G::navigation,
     "Search workspaces, files and actions.",
     [](const Theme&, const CellMetrics&) { return 7; },
     [](Canvas& c, Rect r) {
         Finder f;
         f.reset({{"scene", "Scene", "previous", "World / Player"},
                  {"editor", "Editor", "current", "player.cpp [+]"}});
         f.draw(c, r, {{"workspaces", "Workspaces"}, {"files", "Files"}, {"actions", "Actions"}}, 0);
     }},
    {"WhichKey",
     G::navigation,
     "The keys you can press next, after a prefix such as the leader: keys in accent, groups "
     "in link with a +.",
     which_key_rows,
     draw_which_key_sample},
    {"Button", G::controls, "A square button on raised with a stroke-1 line border and a text label."},
    {"TextInput",
     G::controls,
     "A one-line text field on code_bg with a stroke-1 line border and a bar cursor."},
    {"Toggle", G::controls, "Checkboxes and radios drawn as text: [x] / [ ] and (*) / ( )."},
    {"Slider",
     G::controls,
     "Value controls drawn as text: a bracket slider [======|-----] 0.55 and a stepper number "
     "field ◂ 60 ▸."},
    {"Settings",
     G::controls,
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
     G::feedback,
     "A row of segments with a 4 px gap: done ones filled muted, the current one accent, the "
     "rest hollow with a stroke-1 muted border."},
    {"Diagnostic",
     G::feedback,
     "Compiler-style messages laid out in rows: kind, location and message, flag. Never color "
     "alone."},
    {"CodeBlock",
     G::text,
     "Code on code_bg with a language tab, a relative-number gutter, syntax colors and the text "
     "cursor."},
    {"Table", G::text, "A data table with a stroke-1 line border on every cell."},
};

// The console log sample, drawn under the CommandLine sample (same component).
constexpr ShowcaseEntry kConsoleSample = {"CommandLine", G::layout, "", console_rows, draw_console_sample};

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
    std::vector<int> separator_rows;
    std::vector<PageSample> samples;
    int rows = 0;
};

Page build_page(int width, const Theme& th, const CellMetrics& m) {
    Page p;
    const int adv = std::max(1, m.cell_w());
    const int pad = m.px(th.spacing.s5);
    const int cols = std::max(0, (width - 2 * pad) / adv);
    const int content_x = pad + kShowcaseNameCols * adv;
    const int content_cols = std::max(0, cols - kShowcaseNameCols);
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
        const int mlen = codepoint_count(marker);
        text(row, pad, marker, Token::accent, true, cols);
        text(row, pad + (mlen + 1) * adv, std::string(title), Token::text, true, cols - mlen - 1);
        return mlen + 1 + static_cast<int>(title.size());
    };

    // Header: title on the left, the implemented count on the right if it fits.
    const int title_cols = heading("#", "components");
    const std::string count = "frame_time UI · " + std::to_string(showcase_implemented_count()) + " of " +
                              std::to_string(showcase_catalog().size()) + " implemented";
    const int count_cols = codepoint_count(count);
    if (title_cols + 2 + count_cols <= cols) {
        text(row, pad + (cols - count_cols) * adv, count, Token::muted, false, count_cols);
    }
    row += 2;

    bool first = true;
    G group{};
    for (const auto& e : showcase_catalog()) {
        if (first || e.group != group) {
            if (!first) {
                p.separator_rows.push_back(row++);
            }
            heading("##", showcase_group_name(e.group));
            row += 2;
            group = e.group;
            first = false;
        }
        text(row, pad, std::string(e.name), Token::text, false, std::min(kShowcaseNameCols - 1, cols));
        if (e.implemented()) {
            const int n = e.sample_rows(th, m);
            p.samples.push_back({row, n, &e, content_x});
            row += n;
            if (e.draw_sample == draw_command) { // the console is CommandLine's log
                const int k = kConsoleSample.sample_rows(th, m);
                p.samples.push_back({row, k, &kConsoleSample, content_x});
                row += k;
            }
        } else {
            text(row, content_x, "not implemented", Token::muted, false, content_cols);
            ++row;
        }
        text(row, content_x, std::string(e.summary), Token::muted, false, content_cols);
        row += 2;
    }
    p.rows = row;
    return p;
}

} // namespace

std::string_view showcase_group_name(ShowcaseGroup g) {
    switch (g) {
    case G::layout:
        return "Layout";
    case G::navigation:
        return "Navigation";
    case G::controls:
        return "Controls";
    case G::feedback:
        return "Feedback";
    case G::text:
        return "Text";
    }
    return {};
}

std::span<const ShowcaseEntry> showcase_catalog() {
    return kCatalog;
}

int showcase_implemented_count() {
    return static_cast<int>(std::count_if(
        std::begin(kCatalog), std::end(kCatalog), [](const ShowcaseEntry& e) { return e.implemented(); }));
}

ShowcaseLayout
layout_showcase(const ShowcaseState& state, Rect area, const Theme& theme, const CellMetrics& m) {
    ShowcaseLayout L;
    L.area = area;
    L.text_h = m.cell_h();
    const int h = std::max(1, m.cell_h());
    const Page page = build_page(area.w, theme, m);
    L.page_rows = std::max(0, area.h / h);
    L.content_rows = page.rows;
    L.scroll_rows = std::clamp(state.scroll_rows, 0, std::max(0, page.rows - L.page_rows));

    const int first = L.scroll_rows, last = L.scroll_rows + L.page_rows; // [first, last)
    auto y_of = [&](int row) { return area.y + (row - first) * h; };

    for (const auto& t : page.texts) {
        if (t.row < first || t.row >= last) {
            continue;
        }
        ShowcaseRow r{y_of(t.row), t.runs};
        for (auto& run : r.runs) {
            run.x += area.x;
        }
        L.rows.push_back(std::move(r));
    }
    const int pad = m.px(theme.spacing.s5);
    for (int row : page.separator_rows) {
        if (row >= first && row < last) {
            L.separators.push_back({area.x + pad, y_of(row), std::max(0, area.w - 2 * pad), h});
        }
    }
    for (const auto& s : page.samples) {
        if (s.row < first || s.row + s.rows > last) {
            continue;
        }
        const int x = area.x + s.x;
        L.samples.push_back({s.entry, {x, y_of(s.row), std::max(0, area.right() - pad - x), s.rows * h}});
    }
    return L;
}

void draw_showcase(Canvas& c, const ShowcaseLayout& L) {
    c.fill(L.area, Token::editor);
    for (const auto& sep : L.separators) {
        c.hline(sep.x, sep.y + sep.h / 2, sep.w, c.theme().lines.border, Token::line, LineStyle::dashed);
    }
    for (const auto& row : L.rows) {
        for (const auto& r : row.runs) {
            c.text(r.x, row.y, L.text_h, FontRole::grid, r.color, r.text, r.bold);
        }
    }
    for (const auto& s : L.samples) {
        if (s.rect.w > 0) {
            s.entry->draw_sample(c, s.rect);
        }
    }
}

bool showcase_key(ShowcaseState& st, const KeyEvent& ev, const ShowcaseLayout& L) {
    const int max_scroll = std::max(0, L.content_rows - L.page_rows);
    const int half = std::max(1, L.page_rows / 2);
    const bool g = st.pending_g;
    st.pending_g = false;
    int to = st.scroll_rows;
    if (ev.mods == mod_none && (ev.key == U'j' || ev.key == key::down)) {
        to += 1;
    } else if (ev.mods == mod_none && (ev.key == U'k' || ev.key == key::up)) {
        to -= 1;
    } else if (ev.ctrl_only() && ev.key == U'd') {
        to += half;
    } else if (ev.ctrl_only() && ev.key == U'u') {
        to -= half;
    } else if (ev.mods == mod_none && ev.key == U'G') {
        to = max_scroll;
    } else if (ev.mods == mod_none && ev.key == U'g') {
        if (!g) {
            st.pending_g = true;
            return true;
        }
        to = 0;
    } else {
        return false;
    }
    st.scroll_rows = std::clamp(to, 0, max_scroll);
    return true;
}

StatusLine ShowcaseBuffer::status() const {
    StatusLine s;
    s.name = "[showcase]";
    s.fields = {std::to_string(showcase_implemented_count()) + " of " +
                std::to_string(showcase_catalog().size()) + " components"};
    return s;
}

void ShowcaseBuffer::draw(Canvas& canvas, Rect px, bool) {
    layout_ = layout_showcase(state_, px, canvas.theme(), canvas.metrics());
    state_.scroll_rows = layout_.scroll_rows;
    draw_showcase(canvas, layout_);
}

} // namespace kr::ui
