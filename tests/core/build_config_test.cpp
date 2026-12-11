#include "korin/core/build_config.h"

#include <cstring>

#include "test.h"

// Runtime code must build with exceptions and RTTI off (docs/01-coding-rules.md).
#if defined(__cpp_exceptions) || defined(__cpp_rtti) || defined(_CPPUNWIND) || defined(_CPPRTTI)
#error "exceptions/RTTI are enabled; korin_build_settings must disable them"
#endif

KR_TEST(buildConfigExactlyOneSwitchIsSet) {
    KR_CHECK_EQ(KR_BUILD_DEBUG + KR_BUILD_DEV + KR_BUILD_PROFILE + KR_BUILD_SHIPPING, 1);
}

KR_TEST(buildConfigMatchesSwitch) {
#if KR_BUILD_DEBUG
    constexpr kr::BuildConfig kExpected = kr::BuildConfig::Debug;
#elif KR_BUILD_DEV
    constexpr kr::BuildConfig kExpected = kr::BuildConfig::Dev;
#elif KR_BUILD_PROFILE
    constexpr kr::BuildConfig kExpected = kr::BuildConfig::Profile;
#else
    constexpr kr::BuildConfig kExpected = kr::BuildConfig::Shipping;
#endif
    KR_CHECK_EQ(kr::kBuildConfig, kExpected);
}

KR_TEST(buildConfigNames) {
    KR_CHECK(std::strcmp(kr::buildConfigName(kr::BuildConfig::Debug), "Debug") == 0);
    KR_CHECK(std::strcmp(kr::buildConfigName(kr::BuildConfig::Dev), "Dev") == 0);
    KR_CHECK(std::strcmp(kr::buildConfigName(kr::BuildConfig::Profile), "Profile") == 0);
    KR_CHECK(std::strcmp(kr::buildConfigName(kr::BuildConfig::Shipping), "Shipping") == 0);
}
