// Keymaps: per-mode tables from key sequences to actions, and the sequencer that
// matches typed keys against them (multi-key sequences, counts, timeout).
//
// The sequencer follows vim: a key that is a prefix of a longer mapping waits for
// the next key or for `timeoutlen`; a sequence that stops matching runs its longest
// mapped prefix and goes on with the rest; keys that match nothing come back as
// `unmapped`, for the mode's own handling. Time is passed in, so tests never sleep.
#pragma once

#include "vimkorin/command_registry.hpp"
#include "vimkorin/input.hpp"

#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <vector>

namespace vimkorin {

// The right-hand side of a mapping: keys fed back without remapping (vim's
// `noremap`, the only kind vim-korin has), or a callback that gets the count.
struct KeyAction {
    std::vector<KeyEvent> keys;
    std::function<CommandResult(int count)> fn;
    std::string desc;
    const void* owner = nullptr;  // who added it (e.g. a script runtime), for cleanup
};

struct KeyOrder {
    bool operator()(const KeyEvent& a, const KeyEvent& b) const {
        return a.key != b.key ? a.key < b.key : a.mods < b.mods;
    }
    bool operator()(const std::vector<KeyEvent>& a, const std::vector<KeyEvent>& b) const;
};

class Keymap {
public:
    void set(const std::vector<KeyEvent>& lhs, KeyAction action);
    bool del(const std::vector<KeyEvent>& lhs);
    const KeyAction* find(const std::vector<KeyEvent>& lhs) const;
    // True if some mapping is longer than `seq` and starts with it.
    bool has_longer(const std::vector<KeyEvent>& seq) const;
    bool empty() const { return maps_.empty(); }
    const std::map<std::vector<KeyEvent>, KeyAction, KeyOrder>& all() const { return maps_; }

private:
    std::map<std::vector<KeyEvent>, KeyAction, KeyOrder> maps_;
};

struct KeyFeed {
    enum class Kind : unsigned char { matched, unmapped, cancelled };
    Kind kind = Kind::unmapped;
    KeyAction action;            // matched: a copy, safe if the map changes
    int count = 0;               // matched: 0 if no count was typed
    std::vector<KeyEvent> keys;  // unmapped: handle these without mapping
};

class KeySequencer {
public:
    // Feeds one key. Returns what is now resolved, in order; empty while waiting.
    // `counts` enables leading-digit counts (Normal mode). <Esc> with something
    // pending cancels it.
    std::vector<KeyFeed> feed(const Keymap& map, const KeyEvent& ev, std::int64_t now_ms,
                              bool counts);
    // Resolves a pending sequence once `timeout_ms` has passed since the last key.
    std::vector<KeyFeed> timeout(const Keymap& map, std::int64_t now_ms, int timeout_ms);
    // When timeout() would resolve something; -1 if no keys are pending.
    std::int64_t deadline(int timeout_ms) const;
    // The count and keys typed so far, in vim notation ("3<C-w>").
    std::string pending() const;
    const std::vector<KeyEvent>& pending_sequence() const { return keys_; }
    int pending_count() const { return count_; }
    // When the last key came in (valid while keys are pending).
    std::int64_t last_key_ms() const { return last_ms_; }
    void reset();

private:
    std::vector<KeyFeed> resolve(const Keymap& map, bool final);

    std::vector<KeyEvent> keys_;
    int count_ = 0;
    std::int64_t last_ms_ = 0;
};

}  // namespace vimkorin
