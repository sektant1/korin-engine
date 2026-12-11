#include "korin/core/build_config.h"

#include <cstdio>

// Offline asset cooker arrives in Phase 7 (docs/building-path/phase-07-resources-asset-pipeline.md).
int main() {
    std::printf("cooker (%s): not implemented yet\n", kr::buildConfigName(kr::kBuildConfig));
    return 0;
}
