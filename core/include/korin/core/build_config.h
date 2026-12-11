#pragma once

#include <cstdint>

// Build configuration switches. CMake sets exactly one KR_BUILD_* to 1 (korin_build_settings).
// GEA1 §2.2.4, docs/01-coding-rules.md "Build configurations".
#ifndef KR_BUILD_DEBUG
#define KR_BUILD_DEBUG 0
#endif
#ifndef KR_BUILD_DEV
#define KR_BUILD_DEV 0
#endif
#ifndef KR_BUILD_PROFILE
#define KR_BUILD_PROFILE 0
#endif
#ifndef KR_BUILD_SHIPPING
#define KR_BUILD_SHIPPING 0
#endif

static_assert(KR_BUILD_DEBUG + KR_BUILD_DEV + KR_BUILD_PROFILE + KR_BUILD_SHIPPING == 1,
              "exactly one KR_BUILD_* must be 1; link korin_build_settings");

namespace kr {

enum class BuildConfig : std::uint8_t {
    Debug,
    Dev,
    Profile,
    Shipping,
};

/// Config this translation unit was compiled with.
inline constexpr BuildConfig kBuildConfig = KR_BUILD_DEBUG     ? BuildConfig::Debug
                                            : KR_BUILD_DEV     ? BuildConfig::Dev
                                            : KR_BUILD_PROFILE ? BuildConfig::Profile
                                                               : BuildConfig::Shipping;

/// Human-readable name ("Debug", "Dev", ...). Thread-safe.
[[nodiscard]] const char* buildConfigName(BuildConfig config);

} // namespace kr
