# Build configurations. GEA1 §2.2.4, docs/01-coding-rules.md "Build configurations".
#
# | Config   | Opt     | Debug info | NDEBUG | Use          |
# |----------|---------|------------|--------|--------------|
# | Debug    | -O0     | yes        | no     | stepping     |
# | Dev      | -O2     | yes        | no     | daily work   |
# | Profile  | -O2     | yes        | yes    | measuring    |
# | Shipping | -O3/LTO | no         | yes    | release      |
#
# Engine-side switches (KR_BUILD_*) come from korin_build_settings (KorinTargetOptions.cmake).

set(KORIN_CONFIGS Debug Dev Profile Shipping)

get_property(_korin_multi_config GLOBAL PROPERTY GENERATOR_IS_MULTI_CONFIG)
if(_korin_multi_config)
    set(CMAKE_CONFIGURATION_TYPES ${KORIN_CONFIGS} CACHE STRING "Korin build configs" FORCE)
else()
    if(NOT CMAKE_BUILD_TYPE)
        set(CMAKE_BUILD_TYPE Debug CACHE STRING "Korin build config" FORCE)
    endif()
    set_property(CACHE CMAKE_BUILD_TYPE PROPERTY STRINGS ${KORIN_CONFIGS})
    if(NOT CMAKE_BUILD_TYPE IN_LIST KORIN_CONFIGS)
        message(FATAL_ERROR "CMAKE_BUILD_TYPE='${CMAKE_BUILD_TYPE}' is not one of: ${KORIN_CONFIGS}")
    endif()
endif()

set(_korin_link_kinds EXE SHARED MODULE)

if(MSVC)
    # We own exception/RTTI flags (KorinTargetOptions.cmake); drop CMake's defaults to avoid D9025.
    string(REGEX REPLACE "/EH[a-z]*" "" CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS}")
    string(REGEX REPLACE "/GR" "" CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS}")

    set(CMAKE_CXX_FLAGS_DEBUG    "/Od /Ob0 /RTC1")
    set(CMAKE_CXX_FLAGS_DEV      "/O2 /Ob2")
    set(CMAKE_CXX_FLAGS_PROFILE  "/O2 /Ob2 /DNDEBUG")
    set(CMAKE_CXX_FLAGS_SHIPPING "/O2 /Ob2 /DNDEBUG")
    set(CMAKE_MSVC_DEBUG_INFORMATION_FORMAT "$<$<CONFIG:Debug,Dev,Profile>:ProgramDatabase>")

    foreach(_kind IN LISTS _korin_link_kinds)
        set(CMAKE_${_kind}_LINKER_FLAGS_DEBUG    "/DEBUG /INCREMENTAL")
        set(CMAKE_${_kind}_LINKER_FLAGS_DEV      "/DEBUG /INCREMENTAL:NO /OPT:REF /OPT:ICF")
        set(CMAKE_${_kind}_LINKER_FLAGS_PROFILE  "/DEBUG /INCREMENTAL:NO /OPT:REF /OPT:ICF")
        set(CMAKE_${_kind}_LINKER_FLAGS_SHIPPING "/INCREMENTAL:NO /OPT:REF /OPT:ICF")
    endforeach()
else()
    set(CMAKE_CXX_FLAGS_DEBUG    "-O0 -g")
    set(CMAKE_CXX_FLAGS_DEV      "-O2 -g")
    set(CMAKE_CXX_FLAGS_PROFILE  "-O2 -g -DNDEBUG")
    set(CMAKE_CXX_FLAGS_SHIPPING "-O3 -DNDEBUG")

    foreach(_kind IN LISTS _korin_link_kinds)
        foreach(_config IN ITEMS DEBUG DEV PROFILE SHIPPING)
            set(CMAKE_${_kind}_LINKER_FLAGS_${_config} "")
        endforeach()
    endforeach()
endif()

foreach(_config IN ITEMS DEBUG DEV PROFILE SHIPPING)
    set(CMAKE_STATIC_LINKER_FLAGS_${_config} "")
endforeach()

# Shipping gets link-time optimization when the toolchain supports it.
include(CheckIPOSupported)
check_ipo_supported(RESULT _korin_ipo_ok OUTPUT _korin_ipo_msg LANGUAGES CXX)
if(_korin_ipo_ok)
    set(CMAKE_INTERPROCEDURAL_OPTIMIZATION_SHIPPING ON)
else()
    message(STATUS "Korin: LTO not available for Shipping: ${_korin_ipo_msg}")
endif()
