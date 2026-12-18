#include "korin/ui/finder.h"

#include "korin/ui/key_notation.h"

#include <algorithm>
#include <optional>
#include <sstream>

namespace kr::ui {
namespace {
char32_t fold(char32_t c) {
    return c >= U'A' && c <= U'Z' ? c + 32 : c;
}

// Codepoint column where a path's file name starts (after the last '/'), else 0.
int name_column(const std::string& label) {
    const auto slash = label.rfind('/');
    return slash == std::string::npos ? 0 : codepoint_count(label.substr(0, slash + 1));
}

// Keeps the last `n` codepoints of `s`, with a leading ellipsis when cut.
std::string tail(const std::string& s, int n, int& skipped) {
    skipped = std::max(0, codepoint_count(s) - n);
    if (n <= 0) {
        return {};
    }
    if (!skipped) {
        return s;
    }
    std::size_t p = 0;
    for (int i = 0; i <= skipped; ++i) {
        next_codepoint(s, p);
    }
    ++skipped;
    return "…" + s.substr(p);
}
} // namespace

CommandResult Finder::reset(std::vector<FinderItem> items) {
    *this = {};
    return append(std::move(items));
}

CommandResult Finder::append(std::vector<FinderItem> items) {
    std::unordered_set<std::string> batch;
    for (const auto& item : items) {
        if (item.id.empty() || ids_.contains(item.id) || !batch.insert(item.id).second) {
            return {false, "Invalid or duplicate finder ID: " + item.id};
        }
    }
    const auto start = items_.size();
    ids_.merge(batch);
    for (auto& item : items) {
        Key key;
        for (std::size_t p = 0; p < item.label.size();) {
            key.folded += fold(next_codepoint(item.label, p));
        }
        if (item.path) {
            if (const auto slash = key.folded.rfind(U'/'); slash != std::u32string::npos) {
                key.name = static_cast<int>(slash + 1);
            }
        }
        keys_.push_back(std::move(key));
        items_.push_back(std::move(item));
    }
    filter(start, false);
    return {};
}

// Subsequence match: gaps cost their length, a match that is neither contiguous nor at
// a word start costs 5 more. A path matches in its file name first; a match that needs
// its folders costs 100 more.
int Finder::score(std::size_t item, std::vector<int>* positions) const {
    const auto& key = keys_[item];
    const auto& q = folded_query_;
    auto run = [&](int from) {
        if (positions) {
            positions->clear();
        }
        int total = 0, last = from - 1;
        std::size_t k = 0;
        bool boundary = true;
        for (int col = from; col < static_cast<int>(key.folded.size()) && k < q.size(); ++col) {
            const char32_t c = key.folded[static_cast<std::size_t>(col)];
            if (c == q[k]) {
                total += col - last - 1 + (col == last + 1 || boundary ? 0 : 5);
                if (positions) {
                    positions->push_back(col);
                }
                last = col;
                ++k;
            }
            boundary = c == '/' || c == '_' || c == ' ' || c == '-' || c == '.';
        }
        return k == q.size() ? total : -1;
    };
    if (key.name) {
        if (const int s = run(key.name); s >= 0) {
            return s;
        }
    }
    const int s = run(0);
    return s >= 0 && key.name && !q.empty() ? s + 100 : s;
}

// `narrow`: the query only grew, so only the current matches can still match.
void Finder::filter(std::size_t start, bool narrow) {
    const auto previous = start && selected() ? matches_[cursor_].index : items_.size();
    std::vector<Match> fresh;
    if (narrow) {
        for (const auto& m : matches_) {
            if (const int s = score(m.index); s >= 0) {
                fresh.push_back({m.index, s});
            }
        }
        matches_.clear();
        start = 0;
    } else {
        if (!start) {
            matches_.clear();
        }
        for (auto i = start; i < items_.size(); ++i) {
            if (const int s = score(i); s >= 0) {
                fresh.push_back({static_cast<std::uint32_t>(i), s});
            }
        }
    }
    auto less = [this](const Match& a, const Match& b) {
        if (a.score != b.score) {
            return a.score < b.score;
        }
        const auto& x = items_[a.index];
        const auto& y = items_[b.index];
        if (x.rank != y.rank) {
            return x.rank < y.rank;
        }
        return x.path && y.path && x.label < y.label;
    };
    std::stable_sort(fresh.begin(), fresh.end(), less);
    const auto sorted = matches_.size();
    matches_.insert(matches_.end(), fresh.begin(), fresh.end());
    std::inplace_merge(
        matches_.begin(), matches_.begin() + static_cast<std::ptrdiff_t>(sorted), matches_.end(), less);
    // Arriving results keep a selection the user chose; otherwise the best match is on top.
    cursor_ = 0;
    if (moved_) {
        for (std::size_t i = 0; i < matches_.size(); ++i) {
            if (matches_[i].index == previous) {
                cursor_ = i;
            }
        }
    }
}

void Finder::type(char32_t c) {
    append_utf8(query_, c);
    folded_query_ += fold(c);
    moved_ = false;
    filter(0, true);
}

void Finder::erase() {
    if (query_.empty()) {
        return;
    }
    auto p = query_.size() - 1;
    while (p && (query_[p] & 0xc0) == 0x80) {
        --p;
    }
    query_.resize(p);
    folded_query_.pop_back();
    moved_ = false;
    filter(0, false);
}

void Finder::move(int delta) {
    const auto n = static_cast<int>(matches_.size());
    if (n) {
        cursor_ = static_cast<std::size_t>((static_cast<int>(cursor_) + delta % n + n) % n);
    }
    moved_ = true;
}

const FinderItem* Finder::selected() const {
    return matches_.empty() ? nullptr : &items_[matches_[cursor_].index];
}

std::string Finder::selected_id() const {
    return selected() ? selected()->id : "";
}

bool Finder::select_at(int x, int y) {
    for (auto [r, index] : rows_) {
        if (index < count() && x >= r.x && x < r.right() && y >= r.y && y < r.bottom()) {
            cursor_ = index;
            moved_ = true;
            return true;
        }
    }
    return false;
}

bool Finder::pick(int n) {
    if (n < 1 || n > 10) {
        return false;
    }
    const auto row = static_cast<std::size_t>(n - 1);
    const auto index = rows_.empty() ? row : row < rows_.size() ? rows_[row].second : count();
    if (index >= count()) {
        return false;
    }
    cursor_ = index;
    moved_ = true;
    return true;
}

// The current row and scope are told apart by the `line` background alone, without a
// `>` marker (user decision 2026-12-18; an exception to the guide's marker rule).
void Finder::draw(Canvas& c, Rect area, const std::vector<FinderScope>& scopes, std::size_t scope) {
    const int w = c.metrics().cell_w(), h = c.metrics().cell_h();
    const int cols = std::min(92, area.w / w), rows = std::min(13, area.h / h);
    tabs.clear();
    rows_.clear();
    box = {};
    if (cols < 6 || rows < 4 || scope >= scopes.size()) {
        return;
    }
    box = {area.x + (area.w - cols * w) / 2, area.y + (area.h - rows * h) / 2, cols * w, rows * h};
    const int list = cols >= 64 ? cols * 3 / 5 : cols;
    auto rect = [&](int x, int y, int n) { return Rect{box.x + x * w, box.y + y * h, n * w, h}; };
    auto text = [&](int x, int y, int n, Token token, const std::string& s, bool bold = false) {
        if (n > 0) {
            c.text(box.x + x * w, box.y + y * h, h, FontRole::grid, token, ellipsize(s, n), bold);
        }
    };
    c.fill(box, Token::chrome);
    int x = 0, required = 0;
    for (std::size_t i = 0; i <= scope; ++i) {
        required += codepoint_count(scopes[i].label) + 2;
    }
    for (std::size_t i = required > cols ? scope : 0; i < scopes.size() && x + 2 < cols; ++i) {
        const int n = std::min(cols - x, codepoint_count(scopes[i].label) + 2);
        tabs.emplace_back(rect(x, 0, n), i);
        if (scope == i) {
            c.fill(tabs.back().first, Token::line);
        }
        text(x + 1, 0, n - 1, scope == i ? Token::text : Token::muted, scopes[i].label, scope == i);
        x += n;
    }
    c.fill(rect(0, 1, cols), Token::editor);
    text(1, 1, 1, Token::accent, "λ");
    const auto counter =
        std::to_string(count() ? cursor_ + 1 : 0) + "/" + std::to_string(count()) + (busy ? "+" : "");
    const int end = cols >= 18 ? cols - codepoint_count(counter) - 1 : cols;
    if (end < cols) {
        text(end, 1, cols - end, Token::muted, counter);
    }
    std::size_t p = 0;
    for (int skip = codepoint_count(query_) - (end - 5); skip > 0; --skip) {
        next_codepoint(query_, p);
    }
    text(3, 1, end - 3, Token::text, query_.substr(p) + "_");
    const int visible = rows - 3;
    const int first = std::max(0, static_cast<int>(cursor_) - visible + 1);
    if (!count()) {
        text(1, 2, list - 2, Token::muted, busy ? "Searching" : "No matches");
    }
    for (int row = 0; row < visible && first + row < static_cast<int>(count()); ++row) {
        const auto index = static_cast<std::size_t>(first + row);
        const auto& item = items_[matches_[index].index];
        std::vector<int> hits;
        score(matches_[index].index, &hits);
        const int y = row + 2;
        rows_.emplace_back(rect(0, y, list), index);
        if (cursor_ == index) {
            c.fill(rows_.back().first, Token::line);
        }
        text(1, y, 1, Token::accent, std::to_string((row + 1) % 10)); // Alt+number picks it
        const auto detail = item.detail.empty() ? "" : "[" + item.detail + "]";
        const int meta = std::min(list / 3, codepoint_count(detail));
        text(list - meta - 1, y, meta, Token::muted, detail);
        const int room = list - meta - 4; // label columns: 3 .. list-meta-2
        // Draws `s` (label columns from `from`) at cell `at`, matched characters in accent.
        auto runs = [&](int at, const std::string& s, int from, Token token) {
            int column = 0;
            for (std::size_t q = 0; q < s.size(); ++column) {
                const auto start = q;
                next_codepoint(s, q);
                const bool hit = from >= 0 && std::binary_search(hits.begin(), hits.end(), from + column);
                text(at + column, y, 1, hit ? Token::accent : token, s.substr(start, q - start));
            }
        };
        const int name = item.path ? name_column(item.label) : 0;
        if (!name) {
            runs(3, ellipsize(item.label, room), 0, Token::text);
            continue;
        }
        // name first, then its folder, muted and cut from the left
        const auto file = item.label.substr(item.label.rfind('/') + 1);
        const auto shown = ellipsize(file, room);
        runs(3, shown, name, Token::text);
        const int left = room - codepoint_count(shown) - 2;
        if (left < 4) {
            continue;
        }
        int skipped = 0;
        const auto folder = tail(item.label.substr(0, item.label.rfind('/')), left, skipped);
        runs(3 + codepoint_count(shown) + 2, folder, skipped ? -1 : 0, Token::muted);
    }
    if (list < cols && selected()) {
        c.fill({box.x + list * w, box.y + 2 * h, (cols - list) * w, visible * h}, Token::editor);
        const auto& s = *selected();
        text(list + 1,
             2,
             cols - list - 2,
             Token::text,
             s.path ? s.label.substr(s.label.rfind('/') + 1) : s.label,
             true);
        std::istringstream lines(s.preview);
        std::string line;
        for (int y = 4; y < rows - 1 && std::getline(lines, line); ++y) {
            text(list + 1, y, cols - list - 2, Token::muted, line);
        }
    }
    c.fill(rect(0, rows - 1, cols), Token::bar);
    std::string hints = "Enter open";
    for (const auto& a : scopes[scope].alternates) {
        hints += "  " + key_notation(a.key) + " " + a.label;
    }
    text(1, rows - 1, cols - 2, Token::text, hints + "  Alt+1-0 pick  Esc cancel  Tab scope  J/K move");
    c.outline(box, c.theme().lines.border, Token::line);
}
} // namespace kr::ui
