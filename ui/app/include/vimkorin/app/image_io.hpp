#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace vimkorin::app {

// Writes 8-bit RGBA pixels as PNG. Returns false on failure.
bool write_png(const std::string& path, int width, int height,
               const std::vector<std::uint8_t>& rgba);

}  // namespace vimkorin::app
