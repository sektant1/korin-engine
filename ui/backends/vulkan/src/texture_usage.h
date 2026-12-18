#pragma once

#include "korin/ui/draw_list.h"

#include <algorithm>
#include <functional>
#include <map>
#include <vector>

namespace kr::ui::vulkan {

class TextureUsage {
  public:
    explicit TextureUsage(std::size_t slots) : slots_(slots) {}

    void track(TextureId id, std::function<void()> release) {
        records_.emplace(id, Record{std::vector<bool>(slots_), std::move(release)});
    }

    bool managed(TextureId id) const { return records_.contains(id); }

    bool use(TextureId id, std::size_t slot) {
        auto it = records_.find(id);
        if (it == records_.end()) {
            return true;
        }
        if (it->second.retired || slot >= slots_) {
            return false;
        }
        it->second.slots[slot] = true;
        return true;
    }

    void retire(TextureId id) {
        auto it = records_.find(id);
        if (it == records_.end()) {
            return;
        }
        it->second.retired = true;
        collect();
    }

    void complete(std::size_t slot) {
        if (slot >= slots_) {
            return;
        }
        for (auto& [id, record] : records_) {
            record.slots[slot] = false;
        }
        collect();
    }

    void drain() {
        while (!records_.empty()) {
            records_.extract(records_.begin()).mapped().release();
        }
    }

  private:
    struct Record {
        std::vector<bool> slots;
        std::function<void()> release;
        bool retired = false;
    };

    std::size_t slots_;
    std::map<TextureId, Record> records_;

    void collect() {
        for (;;) {
            auto it = std::find_if(records_.begin(), records_.end(), [](const auto& pair) {
                const auto& r = pair.second;
                return r.retired && std::find(r.slots.begin(), r.slots.end(), true) == r.slots.end();
            });
            if (it == records_.end()) {
                return;
            }
            records_.extract(it).mapped().release();
        }
    }
};

} // namespace kr::ui::vulkan
