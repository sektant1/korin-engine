cmake_minimum_required(VERSION 3.25)
project(vimkorin VERSION 0.1.0 LANGUAGES CXX
        DESCRIPTION "vim-korin: a vim-modal, text-grid editor UI library for game engines")

# vim-korin is consumed like Dear ImGui: the host engine owns the window, the GPU
# device and the swapchain. The core produces draw data; optional backends render it
# (Vulkan) and translate platform input (SDL3); an optional app helper creates a
# window + swapchain for standalone tools.
#
#   add_subdirectory(vim-korin) / FetchContent -> link vimkorin::core (+ backends)
#   cmake --install, then find_package(vimkorin) -> same targets
#
# Tests, sandbox and tools are built only when this is the top-level project.

if(NOT DEFINED CMAKE_CXX_STANDARD)
    set(CMAKE_CXX_STANDARD 20)
    set(CMAKE_CXX_STANDARD_REQUIRED ON)
    set(CMAKE_CXX_EXTENSIONS OFF)
endif()
if(PROJECT_IS_TOP_LEVEL)
    set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
endif()

# As a subproject only the core and the two backends build by default: the modules
# that download dependencies (Lua + sol2, msgpack, Dear ImGui) or that only standalone
# tools need (the app helper) are opt-in. Top level, everything builds.
option(VIMKORIN_BACKEND_VULKAN "Build the Vulkan renderer backend (vimkorin::vulkan)" ON)
option(VIMKORIN_BACKEND_SDL3   "Build the SDL3 platform backend (vimkorin::sdl3)" ON)
# GLFW is optional: on by default only for this repo's own builds where it is installed.
set(vimkorin_glfw_default OFF)
if(PROJECT_IS_TOP_LEVEL)
    find_package(glfw3 3.3 CONFIG QUIET)
    set(vimkorin_glfw_default ${glfw3_FOUND})
endif()
option(VIMKORIN_BACKEND_GLFW   "Build the GLFW platform backend (vimkorin::glfw)" ${vimkorin_glfw_default})
option(VIMKORIN_BACKEND_OPENGL3 "Build the OpenGL 3.3 / GLES 3 renderer backend (vimkorin::opengl3)" ON)
option(VIMKORIN_APP            "Build the standalone app helper (vimkorin::app)" ${PROJECT_IS_TOP_LEVEL})
option(VIMKORIN_LUA            "Build Lua config and scripting (vimkorin::lua)" ${PROJECT_IS_TOP_LEVEL})
option(VIMKORIN_NEOVIM         "Build embedded Neovim text editing (Linux)" ${PROJECT_IS_TOP_LEVEL})
option(VIMKORIN_IMGUI          "Build the Dear ImGui inspector panels (vimkorin::imgui)" ${PROJECT_IS_TOP_LEVEL})
option(VIMKORIN_BUILD_TESTS    "Build unit tests (no window or GPU needed)" ${PROJECT_IS_TOP_LEVEL})
option(VIMKORIN_BUILD_SANDBOX  "Build the sandbox app and render_check tool" ${PROJECT_IS_TOP_LEVEL})
option(VIMKORIN_INSTALL        "Generate install rules and a vimkorin CMake package" ${PROJECT_IS_TOP_LEVEL})

include(GNUInstallDirs)
include(cmake/VimkorinModule.cmake)

# Build-only warnings; never exported to consumers. Vulkan's `Info{sType}` idiom
# trips -Wmissing-field-initializers, so that one is off.
add_library(vimkorin_warnings INTERFACE)
target_compile_options(vimkorin_warnings INTERFACE
    $<$<CXX_COMPILER_ID:GNU,Clang>:-Wall -Wextra -Wpedantic -Wshadow -Wconversion
        -Wno-sign-conversion -Wno-missing-field-initializers>)

set(VIMKORIN_ASSET_DIR "${CMAKE_CURRENT_SOURCE_DIR}/assets")
set(VIMKORIN_EXPORT_TARGETS "" CACHE INTERNAL "")
set(VIMKORIN_INCLUDE_DIRS   "" CACHE INTERNAL "")

add_subdirectory(core)
add_subdirectory(editor)
if(VIMKORIN_NEOVIM AND CMAKE_SYSTEM_NAME STREQUAL "Linux")
    add_subdirectory(neovim)
endif()
if(VIMKORIN_LUA)
    add_subdirectory(lua)
endif()
if(VIMKORIN_IMGUI)
    add_subdirectory(imgui)
endif()
if(VIMKORIN_BACKEND_VULKAN)
    add_subdirectory(backends/vulkan)
endif()
if(VIMKORIN_BACKEND_OPENGL3)
    add_subdirectory(backends/opengl3)
endif()
if(VIMKORIN_BACKEND_GLFW)
    add_subdirectory(backends/glfw)
endif()
if(VIMKORIN_BACKEND_SDL3)
    add_subdirectory(backends/sdl3)
endif()
if(VIMKORIN_APP)
    add_subdirectory(app)
endif()

if(VIMKORIN_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()

set(VIMKORIN_HAVE_ALL_MODULES OFF)
if(VIMKORIN_BACKEND_VULKAN AND VIMKORIN_BACKEND_SDL3 AND VIMKORIN_APP)
    set(VIMKORIN_HAVE_ALL_MODULES ON)
endif()
if(VIMKORIN_BUILD_SANDBOX AND VIMKORIN_HAVE_ALL_MODULES)
    add_subdirectory(sandbox)
    add_subdirectory(showcase)
    add_subdirectory(tools)
endif()

if(VIMKORIN_INSTALL)
    include(CMakePackageConfigHelpers)
    foreach(dir IN LISTS VIMKORIN_INCLUDE_DIRS)
        install(DIRECTORY "${dir}/" DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
    endforeach()
    install(TARGETS ${VIMKORIN_EXPORT_TARGETS} EXPORT vimkorinTargets
            ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
            LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR})
    install(EXPORT vimkorinTargets NAMESPACE vimkorin::
            DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/vimkorin)
    configure_package_config_file(cmake/vimkorinConfig.cmake.in
        "${CMAKE_CURRENT_BINARY_DIR}/vimkorinConfig.cmake"
        INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/vimkorin)
    write_basic_package_version_file("${CMAKE_CURRENT_BINARY_DIR}/vimkorinConfigVersion.cmake"
        COMPATIBILITY SameMinorVersion)
    install(FILES "${CMAKE_CURRENT_BINARY_DIR}/vimkorinConfig.cmake"
                  "${CMAKE_CURRENT_BINARY_DIR}/vimkorinConfigVersion.cmake"
            DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/vimkorin)
    install(FILES assets/fonts/OFL.txt DESTINATION ${CMAKE_INSTALL_DATADIR}/vimkorin/fonts)
endif()
