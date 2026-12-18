#pragma once
#include "korin/ui/canvas.h"
#include "korin/ui/command_registry.h"
#include "korin/ui/input.h"

#include <unordered_set>

namespace kr::ui {
struct FinderItem {
    std::string id{}, label{}, detail{}, preview{};
    // A file path: drawn as its name, then its folder muted; matches in the name rank
    // higher, and equal matches sort by path.
    bool path = false;
    int rank = 0; // ties sort by rank (lower first), then path, then insertion order
};

// Another way to confirm a result (open in a split...), on its own key; the footer
// lists it after Enter.
struct FinderAlternate {
    KeyEvent key{};
    std::string label{};
    std::function<CommandResult(std::string_view)> confirm{};
};

struct FinderScope {
    std::string id{}, label{};
    std::function<std::vector<FinderItem>()> snapshot{};
    std::function<CommandResult(std::string_view)> confirm{};
    std::vector<FinderAlternate> alternates{};
};

class Finder {
  public:
    CommandResult reset(std::vector<FinderItem> items);
    CommandResult append(std::vector<FinderItem> items);
    void type(char32_t);
    void erase();
    void move(int delta);
    std::string selected_id() const;
    const FinderItem* selected() const;

    std::size_t count() const { return matches_.size(); }

    void draw(Canvas&, Rect, const std::vector<FinderScope>&, std::size_t scope);
    bool select_at(int x, int y);
    // Selects visible row n (1-10, as numbered on screen; from the top before a draw).
    bool pick(int n);
    bool busy = false; // results still arriving: the counter shows a +
    Rect box;
    std::vector<std::pair<Rect, std::size_t>> tabs;

  private:
    struct Match {
        std::uint32_t index;
        int score;
    };

    // Per item, computed once: the label's codepoints folded to lowercase, and the column
    // where a path's file name starts.
    struct Key {
        std::u32string folded;
        int name = 0;
    };

    std::string query_;
    std::u32string folded_query_;
    std::unordered_set<std::string> ids_;
    std::vector<FinderItem> items_;
    std::vector<Key> keys_;
    std::vector<Match> matches_;
    std::size_t cursor_ = 0;
    bool moved_ = false; // the user moved the selection: keep it on arriving results
    // Score of the item against the query (-1: no match); fills `positions` when given.
    int score(std::size_t item, std::vector<int>* positions = nullptr) const;
    void filter(std::size_t start, bool narrow);
    std::vector<std::pair<Rect, std::size_t>> rows_;
};
} // namespace kr::ui
