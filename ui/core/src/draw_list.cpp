#include "vimkorin/draw_list.hpp"

namespace vimkorin {

char32_t next_codepoint(const std::string& s, std::size_t& i) {
    const auto b0 = static_cast<unsigned char>(s[i++]);
    if (b0 < 0x80) return b0;
    int extra = 0;
    char32_t cp = 0;
    if ((b0 & 0xE0) == 0xC0) { extra = 1; cp = b0 & 0x1F; }
    else if ((b0 & 0xF0) == 0xE0) { extra = 2; cp = b0 & 0x0F; }
    else if ((b0 & 0xF8) == 0xF0) { extra = 3; cp = b0 & 0x07; }
    else return U'�';
    for (int k = 0; k < extra; ++k) {
        if (i >= s.size()) return U'�';
        const auto b = static_cast<unsigned char>(s[i]);
        if ((b & 0xC0) != 0x80) return U'�';
        cp = (cp << 6) | (b & 0x3F);
        ++i;
    }
    return cp;
}

int codepoint_count(const std::string& s) {
    int n = 0;
    for (std::size_t i = 0; i < s.size();) {
        next_codepoint(s, i);
        ++n;
    }
    return n;
}

}  // namespace vimkorin
