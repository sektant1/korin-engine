#include "korin/core/build_config.h"
#include "korin/engine/version.h"

#include <cstdio>

// Editor shell arrives in Phase 9 (docs/building-path/phase-09-editor-shell.md).
int main() {
    std::printf("korin_editor %s (%s): not implemented yet\n",
                kr::engineVersionString(),
                kr::buildConfigName(kr::kBuildConfig));
    return 0;
}
