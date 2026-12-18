// Showcase: every frame_time UI component as vim-korin draws it, like Dear ImGui's
// ShowDemoWindow(). The live counterpart of docs/design-guide/editor-demo/Components.dc.html.
// Hosts draw it into any rect; the `showcase` app is a thin window around it.
//
//   # components                           frame_time UI · 5 of 17 implemented
//
//   ## Layout
//
//   TabStrip      not implemented
//                 A row of buffer tabs on bar; the active tab ...       <- summary, muted
//
//   StatusLine    NORMAL │ scripts/player.lua [+] │ lua │ 6:5 ...  <- the real widget
//                 ...
//   - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -   <- between groups
//   ## Navigation
//
// The page is laid out in whole grid rows on `editor` and scrolls by rows. A sample is
// drawn only while all of its rows are on screen. Keys: j/k a row, <C-d>/<C-u> half a
// page, gg/G top and bottom.
#pragma once

#include "vimkorin/buffer.hpp"
#include "vimkorin/canvas.hpp"
#include "vimkorin/command_line.hpp"
#include "vimkorin/geometry.hpp"
#include "vimkorin/input.hpp"

#include <span>
#include <string_view>
#include <vector>

namespace vimkorin {

// The design system's groups, in the order of the Components board.
enum class ShowcaseGroup : unsigned char { layout, navigation, controls, feedback, text };
std::string_view showcase_group_name(ShowcaseGroup g);  // "Layout", "Navigation", ...

struct ShowcaseEntry {
    std::string_view name;     // design system component name
    ShowcaseGroup group;
    std::string_view summary;  // the design system's one-line summary
    // Rows the sample takes, and how to draw it into a rect of that many rows. Both
    // null while the component has no widget: the page shows a placeholder.
    int (*sample_rows)(const Theme&, const CellMetrics&) = nullptr;
    void (*draw_sample)(Canvas&, Rect) = nullptr;

    bool implemented() const { return draw_sample != nullptr; }
};

// All 17 components, grouped and ordered as on the Components board.
std::span<const ShowcaseEntry> showcase_catalog();
int showcase_implemented_count();

inline constexpr int kShowcaseNameCols = 14;  // name column, in cells

struct ShowcaseState {
    int scroll_rows = 0;     // first page row on screen
    bool pending_g = false;  // first `g` of `gg`
};

struct ShowcaseRow {
    int y = 0;
    std::vector<TextRun> runs;
};

struct ShowcaseSample {
    const ShowcaseEntry* entry = nullptr;
    Rect rect;
};

struct ShowcaseLayout {
    Rect area;
    int text_h = 0;
    int scroll_rows = 0;   // the state's scroll, clamped to the content
    int page_rows = 0;     // rows that fit in the area
    int content_rows = 0;  // rows of the whole page
    std::vector<ShowcaseRow> rows;        // visible text rows
    std::vector<Rect> separators;         // dashed lines between groups (1 row tall, line at mid)
    std::vector<ShowcaseSample> samples;  // fully visible samples
};

ShowcaseLayout layout_showcase(const ShowcaseState& state, Rect area, const Theme& theme,
                               const CellMetrics& m);
void draw_showcase(Canvas& canvas, const ShowcaseLayout& layout);

// Scroll keys; uses the last layout for the page size and the end of the content.
// Returns true when the key was one of them.
bool showcase_key(ShowcaseState& state, const KeyEvent& ev, const ShowcaseLayout& layout);

// The page as a window's content: `ws.open(std::make_shared<ShowcaseBuffer>())`, the
// counterpart of ImGui::ShowDemoWindow(). Saved layouts restore it under type
// "showcase" once the host registers a factory for it.
class ShowcaseBuffer final : public Buffer {
public:
    std::string title() const override { return "showcase"; }
    std::string menu() const override { return "Showcase"; }
    std::string type() const override { return "showcase"; }
    std::vector<HelpKey> help() const override { return {{"j k", "scroll down / up"}}; }
    StatusLine status() const override;
    bool key(const KeyEvent& key) override { return showcase_key(state_, key, layout_); }
    void draw(Canvas& canvas, Rect px, bool focused) override;

private:
    ShowcaseState state_;
    ShowcaseLayout layout_;
};

}  // namespace vimkorin
