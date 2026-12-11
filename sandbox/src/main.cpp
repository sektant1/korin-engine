#include "korin/core/build_config.h"
#include "korin/engine/version.h"

#include <cstdio>

int main() {
    std::printf(
        "hello from korin %s (%s)\n", kr::engineVersionString(), kr::buildConfigName(kr::kBuildConfig));
    return 0;
}
