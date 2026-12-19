#include "grid.h"

#include "korin/ui/draw_list.h"

#include <algorithm>
#include <limits>

namespace kr::ui::neovim {
namespace {
std::string chunks(const msgpack::object& content) {
    std::string text;
    if (content.type == msgpack::type::ARRAY) {
        for (unsigned i = 0; i < content.via.array.size; ++i) {
            text += string(at(at(content, i), 1));
        }
    }
    return text;
}
} // namespace

Token Redraw::token(int rgb, Token fallback) const {
    if (rgb < 0) {
        return fallback;
    }
    int distance = std::numeric_limits<int>::max();
    Token best = fallback;
    for (int i = 0; i < kTokenCount; ++i) {
        auto t = static_cast<Token>(i);
        const auto c = color(m_palette, t);
        const int r = ((rgb >> 16) & 255) - c.r, g = ((rgb >> 8) & 255) - c.g, b = (rgb & 255) - c.b;
        const int d = r * r + g * g + b * b;
        if (d < distance) {
            distance = d;
            best = t;
        }
    }
    return best;
}

void Redraw::batch(const msgpack::object& events) {
    if (events.type != msgpack::type::ARRAY) {
        throw std::runtime_error("invalid redraw batch");
    }
    for (unsigned i = 0; i < events.via.array.size; ++i) {
        const auto& event = at(events, i);
        const auto name = string(at(event, 0));
        for (unsigned j = 1; j < event.via.array.size; ++j) {
            apply(name, at(event, j));
        }
    }
}

void Redraw::apply(std::string_view name, const msgpack::object& args) {
    auto num = [&](std::size_t i) { return integer(at(args, i)); };
    if (name == "flush") {
        ++revision;
        for (auto& [id, state] : m_pending) {
            state.mode = m_mode;
            state.revision = revision;
            const int index = state.cursor.row * state.grid.cols + state.cursor.col;
            if (index >= 0 && index < static_cast<int>(state.grid.cells.size())) {
                state.cursor.width = std::max(1, state.grid.cells[static_cast<std::size_t>(index)].width);
            }
        }
        states = m_pending;
        prompt = m_promptPending;
        popup = m_popupPending;
    } else if (name == "grid_resize") {
        const int cols = num(1), rows = num(2);
        if (cols < 0 || rows < 0 || cols > 16384 || rows > 16384 ||
            static_cast<std::int64_t>(cols) * rows > 4000000) {
            throw std::runtime_error("invalid Neovim grid dimensions");
        }
        // Neovim only resends lines that change, so the overlapping part must survive.
        auto& grid = m_pending[num(0)].grid;
        std::vector<TextCell> cells(static_cast<std::size_t>(cols) * rows);
        for (int r = 0; r < std::min(rows, grid.rows); ++r) {
            for (int c = 0; c < std::min(cols, grid.cols); ++c) {
                cells[static_cast<std::size_t>(r * cols + c)] =
                    grid.cells[static_cast<std::size_t>(r * grid.cols + c)];
            }
        }
        grid = {cols, rows, std::move(cells)};
    } else if (name == "grid_destroy") {
        const int id = num(0);
        m_pending.erase(id);
        std::erase_if(windows, [id](const auto& pair) { return pair.second == id; });
    } else if (name == "grid_clear") {
        auto& cells = m_pending[num(0)].grid.cells;
        std::fill(cells.begin(), cells.end(), TextCell{});
    } else if (name == "win_external_pos") {
        windows[num(1)] = num(0);
    } else if (name == "grid_cursor_goto") {
        m_pending[num(0)].cursor = {num(1), num(2), 1};
    } else if (name == "win_viewport") {
        auto& state = m_pending[num(0)];
        state.line = num(4) + 1;
        state.column = num(5) + 1;
    } else if (name == "hl_attr_define") {
        TextCell style;
        const auto& attrs = at(args, 1);
        if (auto v = field(attrs, "foreground")) {
            style.foreground = token(integer(*v), Token::CodeText);
        }
        if (auto v = field(attrs, "background")) {
            style.background = token(integer(*v), Token::CodeBg);
        }
        if (auto v = field(attrs, "bold")) {
            style.bold = v->as<bool>();
        }
        if (auto v = field(attrs, "reverse"); v && v->as<bool>()) {
            std::swap(style.foreground, style.background);
        }
        m_highlights[num(0)] = style;
    } else if (name == "grid_line") {
        auto& grid = m_pending[num(0)].grid;
        const int row = num(1);
        int col = num(2), hl = 0;
        const auto& cells = at(args, 3);
        if (row < 0 || row >= grid.rows || cells.type != msgpack::type::ARRAY) {
            return;
        }
        for (unsigned i = 0; i < cells.via.array.size; ++i) {
            const auto& item = at(cells, i);
            if (item.via.array.size > 1) {
                hl = integer(at(item, 1));
            }
            int repeat = item.via.array.size > 2 ? integer(at(item, 2)) : 1;
            auto cell = m_highlights[hl];
            cell.text = string(at(item, 0));
            cell.width = cell.text.empty() ? 0 : 1;
            for (int n = 0; n < repeat && col < grid.cols; ++n, ++col) {
                if (col < 0) {
                    continue;
                }
                const auto index = static_cast<std::size_t>(row * grid.cols + col);
                grid.cells[index] = cell;
                if (cell.width == 0 && col > 0) {
                    grid.cells[index - 1].width = 2;
                }
            }
        }
    } else if (name == "grid_scroll") {
        auto& grid = m_pending[num(0)].grid;
        auto old = grid.cells;
        const int top = std::clamp(num(1), 0, grid.rows), bottom = std::clamp(num(2), top, grid.rows);
        const int left = std::clamp(num(3), 0, grid.cols), right = std::clamp(num(4), left, grid.cols);
        const int dy = num(5), dx = num(6);
        for (int row = top; row < bottom; ++row) {
            for (int col = left; col < right; ++col) {
                if (row + dy >= top && row + dy < bottom && col + dx >= left && col + dx < right) {
                    grid.cells[static_cast<std::size_t>(row * grid.cols + col)] =
                        old[static_cast<std::size_t>((row + dy) * grid.cols + col + dx)];
                }
            }
        }
    } else if (name == "mode_change") {
        auto mode = string(at(args, 0));
        m_mode = mode.starts_with("insert") || mode.starts_with("replace")  ? Mode::Insert
                 : mode.starts_with("visual") || mode.starts_with("select") ? Mode::Visual
                 : mode.starts_with("cmdline")                              ? Mode::Command
                                                                            : Mode::Normal;
    } else if (name == "cmdline_show") {
        m_promptPending = {true, string(at(args, 2)), chunks(at(args, 0)), num(1)};
    } else if (name == "cmdline_pos") {
        m_promptPending.cursor = num(0);
    } else if (name == "cmdline_hide") {
        m_promptPending = {};
    } else if (name == "popupmenu_show") {
        m_popupPending = {true, {}, num(1), num(2), num(3)};
        const auto& items = at(args, 0);
        for (unsigned i = 0; i < items.via.array.size; ++i) {
            m_popupPending.entries.push_back(string(at(at(items, i), 0)));
        }
    } else if (name == "popupmenu_select") {
        m_popupPending.selected = num(0);
    } else if (name == "popupmenu_hide") {
        m_popupPending = {};
    } else if (name == "msg_show") {
        const auto kind = string(at(args, 0));
        message = {kind != "emsg" && kind != "echoerr" && kind != "lua_error", chunks(at(args, 1))};
    }
}

} // namespace kr::ui::neovim
