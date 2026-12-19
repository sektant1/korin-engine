// Showcase: every frame_time UI component as Korin UI draws it, like Dear ImGui's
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

#include "korin/ui/buffer.h"
#include "korin/ui/canvas.h"
#include "korin/ui/command_line.h"
#include "korin/ui/geometry.h"
#include "korin/ui/input.h"

#include <span>
#include <string_view>
#include <vector>

namespace kr::ui {

// The design system's groups, in the order of the Components board.
enum class ShowcaseGroup : unsigned char { Layout, Navigation, Controls, Feedback, Text };
std::string_view showcaseGroupName(ShowcaseGroup g); // "Layout", "Navigation", ...

struct ShowcaseEntry {
    std::string_view name; // design system component name
    ShowcaseGroup group;
    std::string_view summary; // the design system's one-line summary
    // Rows the sample takes, and how to draw it into a rect of that many rows. Both
    // null while the component has no widget: the page shows a placeholder.
    int (*sampleRows)(const Theme&, const CellMetrics&) = nullptr;
    void (*drawSample)(Canvas&, Rect) = nullptr;

    bool implemented() const { return drawSample != nullptr; }
};

// All 17 components, grouped and ordered as on the Components board.
std::span<const ShowcaseEntry> showcaseCatalog();
int showcaseImplementedCount();

inline constexpr int kShowcaseNameCols = 14; // name column, in cells

struct ShowcaseState {
    int scrollRows = 0;    // first page row on screen
    bool pendingG = false; // first `g` of `gg`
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
    int textH = 0;
    int scrollRows = 0;                  // the state's scroll, clamped to the content
    int pageRows = 0;                    // rows that fit in the area
    int contentRows = 0;                 // rows of the whole page
    std::vector<ShowcaseRow> rows;       // visible text rows
    std::vector<Rect> separators;        // dashed lines between groups (1 row tall, line at mid)
    std::vector<ShowcaseSample> samples; // fully visible samples
};

ShowcaseLayout
layoutShowcase(const ShowcaseState& state, Rect area, const Theme& theme, const CellMetrics& m);
void drawShowcase(Canvas& canvas, const ShowcaseLayout& layout);

// Scroll keys; uses the last layout for the page size and the end of the content.
// Returns true when the key was one of them.
bool showcaseKey(ShowcaseState& state, const KeyEvent& ev, const ShowcaseLayout& layout);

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

    bool key(const KeyEvent& key) override { return showcaseKey(m_state, key, m_layout); }

    void draw(Canvas& canvas, Rect px, bool focused) override;

  private:
    ShowcaseState m_state;
    ShowcaseLayout m_layout;
};

} // namespace kr::ui
