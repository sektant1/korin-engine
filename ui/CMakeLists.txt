# Korin UI (ui/): the vim-modal, text-grid editor UI. Layer 9 (tools), docs/00-overview.md.
# Look and feel: the frame_time design guide, ui/docs/design-guide/design-guide.md.
#
# Consumed like Dear ImGui: the host owns the window, the GPU device and the swapchain.
# korin::ui (core) owns layout, input state and widgets and produces backend-neutral draw
# data. Backends render it (korin::ui_vulkan, korin::ui_opengl3) and translate platform input
# (korin::ui_sdl3, korin::ui_glfw). Runtime targets (korin_engine, sandbox) never link ui/.
#
# Every module but the core is optional. Modules whose dependency is missing switch off
# with a status message instead of failing the configure.

option(KORIN_UI "Build the editor UI library (ui/)" ON)
if(NOT KORIN_UI)
    return()
endif()

find_package(Freetype QUIET)
if(NOT Freetype_FOUND)
    message(STATUS "Korin UI: disabled (FreeType not found)")
    return()
endif()

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")
include(KorinUi)

# --- optional modules: default ON when their dependency is installed -----------------------------
find_package(Vulkan QUIET COMPONENTS glslc)
find_package(SDL3 CONFIG QUIET)
find_package(glfw3 3.3 CONFIG QUIET)

set(_ui_vulkan_default OFF)
if(Vulkan_FOUND AND TARGET Vulkan::glslc)
    set(_ui_vulkan_default ON)
endif()
set(_ui_app_default OFF)
if(_ui_vulkan_default AND SDL3_FOUND)
    set(_ui_app_default ON)
endif()
set(_ui_posix_default OFF)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    set(_ui_posix_default ON)
endif()

option(KORIN_UI_VULKAN   "Vulkan renderer backend (korin::ui_vulkan)" ${_ui_vulkan_default})
option(KORIN_UI_OPENGL3  "OpenGL 3.3 / GLES 3 renderer backend (korin::ui_opengl3)" ON)
option(KORIN_UI_SDL3     "SDL3 platform backend (korin::ui_sdl3)" ${SDL3_FOUND})
option(KORIN_UI_GLFW     "GLFW platform backend (korin::ui_glfw)" ${glfw3_FOUND})
option(KORIN_UI_APP      "SDL3 window + Vulkan swapchain helper (korin::ui_app)" ${_ui_app_default})
option(KORIN_UI_LUA      "Lua 5.4 config and scripting (korin::ui_lua; downloads Lua + sol2)"
       ${_ui_posix_default})
option(KORIN_UI_NEOVIM   "Embedded Neovim text panels (korin::ui_neovim; Linux; downloads msgpack)"
       ${_ui_posix_default})
option(KORIN_UI_IMGUI    "Dear ImGui inspector panels (korin::ui_imgui; downloads Dear ImGui)" ON)
option(KORIN_UI_TESTS    "UI unit tests (doctest; no window or GPU)" ON)
option(KORIN_UI_APPS     "UI sandbox, showcase, examples and pixel checks" ON)

set(KORIN_UI_ASSET_DIR "${CMAKE_CURRENT_SOURCE_DIR}/assets")

add_subdirectory(core)
add_subdirectory(editor)
if(KORIN_UI_NEOVIM AND CMAKE_SYSTEM_NAME STREQUAL "Linux")
    add_subdirectory(neovim)
endif()
if(KORIN_UI_LUA)
    add_subdirectory(lua)
endif()
if(KORIN_UI_VULKAN)
    add_subdirectory(backends/vulkan)
endif()
if(KORIN_UI_OPENGL3)
    add_subdirectory(backends/opengl3)
endif()
if(KORIN_UI_GLFW)
    add_subdirectory(backends/glfw)
endif()
if(KORIN_UI_SDL3)
    add_subdirectory(backends/sdl3)
endif()
if(KORIN_UI_APP)
    add_subdirectory(app)
endif()
# after the backends and app: its optional host target uses them
if(KORIN_UI_IMGUI)
    add_subdirectory(imgui)
endif()

if(KORIN_UI_TESTS)
    add_subdirectory(tests)
endif()

if(KORIN_UI_APPS)
    add_subdirectory(examples)
    if(TARGET korin_ui_vulkan AND TARGET korin_ui_sdl3 AND TARGET korin_ui_app)
        add_subdirectory(sandbox)
        add_subdirectory(showcase)
        add_subdirectory(tools)
    else()
        message(STATUS "Korin UI: sandbox, showcase and pixel checks skipped "
                       "(need KORIN_UI_VULKAN, KORIN_UI_SDL3 and KORIN_UI_APP)")
    endif()
endif()

message(STATUS "Korin UI: vulkan=${KORIN_UI_VULKAN} opengl3=${KORIN_UI_OPENGL3} "
               "sdl3=${KORIN_UI_SDL3} glfw=${KORIN_UI_GLFW} app=${KORIN_UI_APP} "
               "lua=${KORIN_UI_LUA} neovim=${KORIN_UI_NEOVIM} imgui=${KORIN_UI_IMGUI}")
