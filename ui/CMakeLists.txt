cmake_minimum_required(VERSION 3.25)
project(vim_ui LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(VIMUI_BUILD_ENGINE  "Build the engine library and sandbox (needs SDL3, Vulkan, FreeType)" ON)
option(VIMUI_BUILD_TESTS   "Build unit tests (no window or GPU needed)" ON)

# Warnings live on an interface target so third-party code is not affected.
add_library(vimui_warnings INTERFACE)
target_compile_options(vimui_warnings INTERFACE
    $<$<CXX_COMPILER_ID:GNU,Clang>:-Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wno-sign-conversion>)

set(VIMUI_ASSET_DIR "${CMAKE_CURRENT_SOURCE_DIR}/assets")

add_subdirectory(ui)
if(VIMUI_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
