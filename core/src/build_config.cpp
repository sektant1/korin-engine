#include "korin/core/build_config.h"

namespace kr {

const char* buildConfigName(BuildConfig config) {
    switch (config) {
    case BuildConfig::Debug:
        return "Debug";
    case BuildConfig::Dev:
        return "Dev";
    case BuildConfig::Profile:
        return "Profile";
    case BuildConfig::Shipping:
        return "Shipping";
    }
    return "<unknown>";
}

} // namespace kr
