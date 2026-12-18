cmake_minimum_required(VERSION 3.25)

project(korin
    VERSION 0.1.0
    DESCRIPTION "Korin engine"
    LANGUAGES CXX)

if(NOT PROJECT_IS_TOP_LEVEL)
    message(FATAL_ERROR "Korin is built as the top-level project.")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")
include(KorinBuildConfigs)   # Debug / Dev / Profile / Shipping
include(KorinSanitizers)     # KORIN_SANITIZER=none|asan|tsan
include(KorinTargetOptions)  # korin_build_settings, korin_target_warnings()

enable_testing()

# Layers depend downward only (docs/00-overview.md).
add_subdirectory(core)
add_subdirectory(engine)
add_subdirectory(ui)         # editor UI library (tools side); runtime never links it
add_subdirectory(editor)
add_subdirectory(tools/cooker)
add_subdirectory(sandbox)
add_subdirectory(tests)
