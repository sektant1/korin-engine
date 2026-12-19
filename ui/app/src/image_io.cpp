#include "korin/ui/app/image_io.h"

#define STB_IMAGE_WRITE_IMPLEMENTATION     // NOLINT(readability-identifier-naming): third-party switch
#define STBI_WRITE_NO_STDIO_FAILURE_REASON // NOLINT(readability-identifier-naming): third-party switch
#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wconversion"
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"
#endif
#include "stb_image_write.h"
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

namespace kr::ui::app {

bool writePng(const std::string& path, int width, int height, const std::vector<std::uint8_t>& rgba) {
    return stbi_write_png(path.c_str(), width, height, 4, rgba.data(), width * 4) != 0;
}

} // namespace kr::ui::app
