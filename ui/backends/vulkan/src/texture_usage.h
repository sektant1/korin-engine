#pragma once

#include "korin/ui/draw_list.h"

#include <algorithm>
#include <functional>
#include <map>
#include <vector>

namespace kr::ui::vulkan {

class TextureUsage {
  public:
    explicit TextureUsage(std::size_t slots) : m_slots(slots) {}

    void track(TextureId id, std::function<void()> release) {
        m_records.emplace(id, Record{std::vector<bool>(m_slots), std::move(release)});
    }

    bool managed(TextureId id) const { return m_records.contains(id); }

    bool use(TextureId id, std::size_t slot) {
        auto it = m_records.find(id);
        if (it == m_records.end()) {
            return true;
        }
        if (it->second.retired || slot >= m_slots) {
            return false;
        }
        it->second.slots[slot] = true;
        return true;
    }

    void retire(TextureId id) {
        auto it = m_records.find(id);
        if (it == m_records.end()) {
            return;
        }
        it->second.retired = true;
        collect();
    }

    void complete(std::size_t slot) {
        if (slot >= m_slots) {
            return;
        }
        for (auto& [id, record] : m_records) {
            record.slots[slot] = false;
        }
        collect();
    }

    void drain() {
        while (!m_records.empty()) {
            m_records.extract(m_records.begin()).mapped().release();
        }
    }

  private:
    struct Record {
        std::vector<bool> slots;
        std::function<void()> release;
        bool retired = false;
    };

    std::size_t m_slots;
    std::map<TextureId, Record> m_records;

    void collect() {
        for (;;) {
            auto it = std::find_if(m_records.begin(), m_records.end(), [](const auto& pair) {
                const auto& r = pair.second;
                return r.retired && std::find(r.slots.begin(), r.slots.end(), true) == r.slots.end();
            });
            if (it == m_records.end()) {
                return;
            }
            m_records.extract(it).mapped().release();
        }
    }
};

} // namespace kr::ui::vulkan
