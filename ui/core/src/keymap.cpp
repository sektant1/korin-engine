#include "korin/ui/keymap.h"

#include "korin/ui/key_notation.h"

#include <algorithm>

namespace kr::ui {

bool KeyOrder::operator()(const std::vector<KeyEvent>& a, const std::vector<KeyEvent>& b) const {
    return std::lexicographical_compare(a.begin(), a.end(), b.begin(), b.end(), KeyOrder{});
}

void Keymap::set(const std::vector<KeyEvent>& lhs, KeyAction action) {
    if (!lhs.empty()) {
        m_maps.insert_or_assign(lhs, std::move(action));
    }
}

bool Keymap::del(const std::vector<KeyEvent>& lhs) {
    return m_maps.erase(lhs) > 0;
}

const KeyAction* Keymap::find(const std::vector<KeyEvent>& lhs) const {
    const auto it = m_maps.find(lhs);
    return it == m_maps.end() ? nullptr : &it->second;
}

bool Keymap::hasLonger(const std::vector<KeyEvent>& seq) const {
    // Sequences starting with `seq` sort right after it.
    for (auto it = m_maps.upper_bound(seq); it != m_maps.end(); ++it) {
        const auto& k = it->first;
        if (k.size() <= seq.size() || !std::equal(seq.begin(), seq.end(), k.begin())) {
            return false;
        }
        return true;
    }
    return false;
}

std::vector<KeyFeed>
KeySequencer::feed(const Keymap& map, const KeyEvent& ev, std::int64_t nowMs, bool counts) {
    m_lastMs = nowMs;
    const bool idle = m_keys.empty();
    if (ev == KeyEvent{key::kEscape} && (!idle || m_count > 0)) {
        reset();
        return {KeyFeed{KeyFeed::Kind::Cancelled, {}, 0, {}}};
    }
    if (counts && idle && ev.mods == ModNone && ev.key >= U'0' && ev.key <= U'9' &&
        (ev.key != U'0' || m_count > 0)) {
        m_count = std::min(m_count * 10 + static_cast<int>(ev.key - U'0'), 99999);
        return {};
    }
    m_keys.push_back(ev);
    return resolve(map, false);
}

std::vector<KeyFeed> KeySequencer::timeout(const Keymap& map, std::int64_t nowMs, int timeoutMs) {
    if (m_keys.empty() || nowMs - m_lastMs < timeoutMs) {
        return {};
    }
    return resolve(map, true);
}

std::vector<KeyFeed> KeySequencer::resolve(const Keymap& map, bool final) {
    std::vector<KeyFeed> out;
    while (!m_keys.empty()) {
        if (!final && map.hasLonger(m_keys)) {
            break; // wait for more keys
        }
        if (const KeyAction* a = map.find(m_keys)) {
            out.push_back({KeyFeed::Kind::Matched, *a, m_count, {}});
            m_count = 0;
            m_keys.clear();
            break;
        }
        // Longest mapped prefix, if any; otherwise the first key is unmapped.
        std::size_t n = m_keys.size() - 1;
        for (; n > 0; --n) {
            const std::vector<KeyEvent> prefix(m_keys.begin(), m_keys.begin() + n);
            if (const KeyAction* a = map.find(prefix)) {
                out.push_back({KeyFeed::Kind::Matched, *a, m_count, {}});
                break;
            }
        }
        if (n == 0) {
            n = 1;
            out.push_back({KeyFeed::Kind::Unmapped, {}, m_count, {m_keys.front()}});
        }
        m_count = 0;
        m_keys.erase(m_keys.begin(), m_keys.begin() + static_cast<std::ptrdiff_t>(n));
    }
    return out;
}

std::int64_t KeySequencer::deadline(int timeoutMs) const {
    return m_keys.empty() ? -1 : m_lastMs + timeoutMs;
}

std::string KeySequencer::pending() const {
    std::string s = m_count > 0 ? std::to_string(m_count) : std::string();
    return s + keysNotation(m_keys);
}

void KeySequencer::reset() {
    m_keys.clear();
    m_count = 0;
}

} // namespace kr::ui
