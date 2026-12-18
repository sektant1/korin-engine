#include "vimkorin/keymap.hpp"

#include "vimkorin/key_notation.hpp"

#include <algorithm>

namespace vimkorin {

bool KeyOrder::operator()(const std::vector<KeyEvent>& a,
                          const std::vector<KeyEvent>& b) const {
    return std::lexicographical_compare(a.begin(), a.end(), b.begin(), b.end(), KeyOrder{});
}

void Keymap::set(const std::vector<KeyEvent>& lhs, KeyAction action) {
    if (!lhs.empty()) maps_.insert_or_assign(lhs, std::move(action));
}

bool Keymap::del(const std::vector<KeyEvent>& lhs) { return maps_.erase(lhs) > 0; }

const KeyAction* Keymap::find(const std::vector<KeyEvent>& lhs) const {
    const auto it = maps_.find(lhs);
    return it == maps_.end() ? nullptr : &it->second;
}

bool Keymap::has_longer(const std::vector<KeyEvent>& seq) const {
    // Sequences starting with `seq` sort right after it.
    for (auto it = maps_.upper_bound(seq); it != maps_.end(); ++it) {
        const auto& k = it->first;
        if (k.size() <= seq.size() || !std::equal(seq.begin(), seq.end(), k.begin()))
            return false;
        return true;
    }
    return false;
}

std::vector<KeyFeed> KeySequencer::feed(const Keymap& map, const KeyEvent& ev,
                                        std::int64_t now_ms, bool counts) {
    last_ms_ = now_ms;
    const bool idle = keys_.empty();
    if (ev == KeyEvent{key::escape} && (!idle || count_ > 0)) {
        reset();
        return {KeyFeed{KeyFeed::Kind::cancelled, {}, 0, {}}};
    }
    if (counts && idle && ev.mods == mod_none && ev.key >= U'0' && ev.key <= U'9' &&
        (ev.key != U'0' || count_ > 0)) {
        count_ = std::min(count_ * 10 + static_cast<int>(ev.key - U'0'), 99999);
        return {};
    }
    keys_.push_back(ev);
    return resolve(map, false);
}

std::vector<KeyFeed> KeySequencer::timeout(const Keymap& map, std::int64_t now_ms,
                                           int timeout_ms) {
    if (keys_.empty() || now_ms - last_ms_ < timeout_ms) return {};
    return resolve(map, true);
}

std::vector<KeyFeed> KeySequencer::resolve(const Keymap& map, bool final) {
    std::vector<KeyFeed> out;
    while (!keys_.empty()) {
        if (!final && map.has_longer(keys_)) break;  // wait for more keys
        if (const KeyAction* a = map.find(keys_)) {
            out.push_back({KeyFeed::Kind::matched, *a, count_, {}});
            count_ = 0;
            keys_.clear();
            break;
        }
        // Longest mapped prefix, if any; otherwise the first key is unmapped.
        std::size_t n = keys_.size() - 1;
        for (; n > 0; --n) {
            const std::vector<KeyEvent> prefix(keys_.begin(), keys_.begin() + n);
            if (const KeyAction* a = map.find(prefix)) {
                out.push_back({KeyFeed::Kind::matched, *a, count_, {}});
                break;
            }
        }
        if (n == 0) {
            n = 1;
            out.push_back({KeyFeed::Kind::unmapped, {}, count_, {keys_.front()}});
        }
        count_ = 0;
        keys_.erase(keys_.begin(), keys_.begin() + static_cast<std::ptrdiff_t>(n));
    }
    return out;
}

std::int64_t KeySequencer::deadline(int timeout_ms) const {
    return keys_.empty() ? -1 : last_ms_ + timeout_ms;
}

std::string KeySequencer::pending() const {
    std::string s = count_ > 0 ? std::to_string(count_) : std::string();
    return s + keys_notation(keys_);
}

void KeySequencer::reset() {
    keys_.clear();
    count_ = 0;
}

}  // namespace vimkorin
