#include "korin/core/build_config.h"
#include "korin/engine/version.h"

#include <cstdio>

// Built when the editor UI modules are off (editor/CMakeLists.txt): says what is missing.
int main() {
    std::printf("korin_editor %s (%s): built without the editor UI; enable KORIN_UI_VULKAN, "
                "KORIN_UI_SDL3 and KORIN_UI_APP (needs Vulkan, glslc and SDL3)\n",
                kr::engineVersionString(),
                kr::buildConfigName(kr::kBuildConfig));
    return 1;
}
