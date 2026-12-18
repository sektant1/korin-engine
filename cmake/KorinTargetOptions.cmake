# Per-target settings. Nothing here is global, so vendor/ code never inherits our warnings.

# --- korin_build_defines --------------------------------------------------------------------------
# Language level, KR_BUILD_* switch and compiler conformance flags, without the exception model.
# Only tool-side modules that wrap exception-throwing third-party code link this directly
# (ui/: Vulkan/SDL3 app helper, Lua + sol2, msgpack, Dear ImGui). Everything else uses
# korin_build_settings below.
add_library(korin_build_defines INTERFACE)
add_library(korin::build_defines ALIAS korin_build_defines)

target_compile_features(korin_build_defines INTERFACE cxx_std_20)

target_compile_definitions(korin_build_defines INTERFACE
    $<$<CONFIG:Debug>:KR_BUILD_DEBUG=1>
    $<$<CONFIG:Dev>:KR_BUILD_DEV=1>
    $<$<CONFIG:Profile>:KR_BUILD_PROFILE=1>
    $<$<CONFIG:Shipping>:KR_BUILD_SHIPPING=1>)

if(MSVC)
    target_compile_options(korin_build_defines INTERFACE
        /permissive- /Zc:__cplusplus /Zc:preprocessor /utf-8)
endif()

# --- korin_build_settings -------------------------------------------------------------------------
# Interface target carried PUBLIC by korin_core: everything that includes engine headers sees the
# same KR_BUILD_* switch and the same exception/RTTI model.
add_library(korin_build_settings INTERFACE)
add_library(korin::build_settings ALIAS korin_build_settings)

target_link_libraries(korin_build_settings INTERFACE korin_build_defines)

# No exceptions, no RTTI in runtime code. GEA1 §3.2.3.2, docs/01-coding-rules.md.
if(MSVC)
    target_compile_options(korin_build_settings INTERFACE /EHs-c- /GR-)
    target_compile_definitions(korin_build_settings INTERFACE _HAS_EXCEPTIONS=0)
else()
    target_compile_options(korin_build_settings INTERFACE -fno-exceptions -fno-rtti)
endif()

# --- korin_target_warnings(<target>) --------------------------------------------------------------
# Warnings as errors, applied PRIVATE to Korin's own targets only.
option(KORIN_WARNINGS_AS_ERRORS "Treat compiler warnings as errors" ON)

function(korin_target_warnings target)
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4 $<$<BOOL:${KORIN_WARNINGS_AS_ERRORS}>:/WX>)
    else()
        target_compile_options(${target} PRIVATE
            -Wall
            -Wextra
            -Wpedantic
            -Wshadow
            -Wnon-virtual-dtor
            -Woverloaded-virtual
            -Wimplicit-fallthrough
            $<$<BOOL:${KORIN_WARNINGS_AS_ERRORS}>:-Werror>)
    endif()
endfunction()

# --- korin_add_executable(<name> SOURCES ... LINKS ...) -------------------------------------------
function(korin_add_executable name)
    cmake_parse_arguments(PARSE_ARGV 1 arg "" "" "SOURCES;LINKS")
    add_executable(${name} ${arg_SOURCES})
    target_link_libraries(${name} PRIVATE korin_build_settings ${arg_LINKS})
    korin_target_warnings(${name})
endfunction()
