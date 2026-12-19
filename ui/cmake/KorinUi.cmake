# Helpers for the ui/ modules. Every module is a static library:
#
#   core             -> korin_ui         (alias korin::ui)
#   <name>           -> korin_ui_<name>  (alias korin::ui_<name>)
#
# Public headers live in <module>/include/korin/ui/..., private code in <module>/src.
#
# Exception model: modules default to Korin's (no exceptions, no RTTI) through
# korin_build_settings. Modules marked EXCEPTIONS wrap third-party code that throws
# (Vulkan/SDL3 app helper, sol2, msgpack, Dear ImGui) and link korin_build_defines instead,
# with exceptions on. RTTI stays off everywhere in ui/: a class built without RTTI cannot be
# the base of one built with it (missing typeinfo at link time), and hosts subclass Buffer
# and TextBackend. The setting is PRIVATE: ui headers never depend on it.

# korin_ui_warnings(<target>): Korin's warnings plus the stricter conversion checks the
# library was written against. Vulkan's `Info{sType}` idiom trips
# -Wmissing-field-initializers, so that one stays off.
function(korin_ui_warnings target)
    korin_target_warnings(${target})
    if(NOT MSVC)
        target_compile_options(${target} PRIVATE
            -Wconversion -Wno-sign-conversion -Wno-missing-field-initializers)
    endif()
endfunction()

function(korin_ui_exception_model target exceptions)
    if(exceptions)
        target_link_libraries(${target} PRIVATE korin_build_defines)
        if(MSVC)
            target_compile_options(${target} PRIVATE /EHsc /GR-)
        else()
            target_compile_options(${target} PRIVATE -fexceptions -fno-rtti)
        endif()
    else()
        target_link_libraries(${target} PRIVATE korin_build_settings)
    endif()
endfunction()

# korin_ui_module(<name> [EXCEPTIONS] SOURCES ...)
function(korin_ui_module name)
    cmake_parse_arguments(PARSE_ARGV 1 arg "EXCEPTIONS" "" "SOURCES")
    if(name STREQUAL "core")
        set(target korin_ui)
        set(alias korin::ui)
    else()
        set(target korin_ui_${name})
        set(alias korin::ui_${name})
    endif()
    add_library(${target} STATIC ${arg_SOURCES})
    add_library(${alias} ALIAS ${target})
    target_compile_features(${target} PUBLIC cxx_std_20)
    target_include_directories(${target}
        PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include
        PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    korin_ui_exception_model(${target} ${arg_EXCEPTIONS})
    korin_ui_warnings(${target})
endfunction()

# korin_ui_executable(<name> [EXCEPTIONS] SOURCES ... LINKS ...): tools, apps and tests.
function(korin_ui_executable name)
    cmake_parse_arguments(PARSE_ARGV 1 arg "EXCEPTIONS" "" "SOURCES;LINKS")
    add_executable(${name} ${arg_SOURCES})
    target_link_libraries(${name} PRIVATE ${arg_LINKS})
    korin_ui_exception_model(${name} ${arg_EXCEPTIONS})
    korin_ui_warnings(${name})
endfunction()
