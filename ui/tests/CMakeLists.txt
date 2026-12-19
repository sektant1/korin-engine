# UI unit tests: doctest, no window or GPU. Each binary links as little as it can: the core
# tests link only korin::ui. Every test is registered with ctest under `ui.` with label `ui`.
include(FetchContent)
FetchContent_Declare(korin_ui_doctest
    GIT_REPOSITORY https://github.com/doctest/doctest.git
    GIT_TAG        v2.4.11
    GIT_SHALLOW    TRUE
    SOURCE_SUBDIR  do-not-configure)  # header + ctest script only: don't run doctest's CMake
FetchContent_MakeAvailable(korin_ui_doctest)
include(${korin_ui_doctest_SOURCE_DIR}/scripts/cmake/doctest.cmake)
add_library(korin_ui_doctest INTERFACE)
target_include_directories(korin_ui_doctest SYSTEM INTERFACE ${korin_ui_doctest_SOURCE_DIR})

# korin_ui_test(<name> PREFIX <ctest prefix> SOURCES ... LINKS ...)
function(korin_ui_test name)
    cmake_parse_arguments(PARSE_ARGV 1 arg "" "PREFIX" "SOURCES;LINKS")
    korin_ui_executable(${name} EXCEPTIONS
        SOURCES main.cpp ${arg_SOURCES}
        LINKS ${arg_LINKS} korin_ui_doctest)
    doctest_discover_tests(${name} TEST_PREFIX "${arg_PREFIX}" PROPERTIES LABELS ui)
endfunction()

korin_ui_test(korin_ui_tests PREFIX "ui." LINKS korin::ui SOURCES
    test_theme.cpp
    test_canvas.cpp
    test_layout_tree.cpp
    test_focus.cpp
    test_status_line.cpp
    test_menu_bar.cpp
    test_split_view.cpp
    test_key_notation.cpp
    test_command_registry.cpp
    test_line_editor.cpp
    test_keymap.cpp
    test_modal_input.cpp
    test_command_line.cpp
    test_showcase.cpp
    test_tree_view.cpp
    test_file_tree.cpp
    test_key_help.cpp
    test_which_key.cpp
    test_text_view.cpp
    test_workspace.cpp
    test_font_atlas.cpp
    test_draw_data.cpp
    test_clipboard.cpp
    test_hierarchy.cpp
    test_finder.cpp
    test_actions.cpp
    test_settings.cpp
    test_texture_usage.cpp
)

set(_editor_test_sources test_editor_api.cpp)
set(_editor_test_links korin::ui_editor)
if(TARGET korin_ui_glfw)
    list(APPEND _editor_test_sources test_glfw_router.cpp)
    list(APPEND _editor_test_links korin::ui_glfw)
endif()
if(TARGET korin_ui_sdl3)
    list(APPEND _editor_test_sources test_input_router.cpp)
    list(APPEND _editor_test_links korin::ui_sdl3)
endif()
korin_ui_test(korin_ui_editor_tests PREFIX "ui.editor." SOURCES ${_editor_test_sources}
    LINKS ${_editor_test_links})

if(TARGET korin_ui_neovim)
    set(_nvim_dir "${CMAKE_CURRENT_SOURCE_DIR}/../neovim")
    set(_sandbox_dir "${CMAKE_CURRENT_SOURCE_DIR}/../sandbox")
    set(_nvim_sources ${_nvim_dir}/tests/test_rpc.cpp ${_nvim_dir}/tests/test_grid.cpp)
    set(_nvim_links korin::ui_neovim)
    find_program(KORIN_UI_NVIM_EXECUTABLE nvim)
    if(KORIN_UI_NVIM_EXECUTABLE)
        list(APPEND _nvim_sources ${_nvim_dir}/tests/test_session.cpp)
        if(TARGET korin_ui_lua)
            list(APPEND _nvim_sources ${_sandbox_dir}/test_editor.cpp ${_sandbox_dir}/editor.cpp)
            list(APPEND _nvim_links korin::ui_lua korin::ui_editor)
        endif()
    else()
        message(STATUS "Korin UI: Neovim integration tests skipped (no nvim on PATH); "
                       "RPC and grid tests still run")
    endif()
    korin_ui_test(korin_ui_neovim_tests PREFIX "ui.neovim." SOURCES ${_nvim_sources}
        LINKS ${_nvim_links})
    target_include_directories(korin_ui_neovim_tests PRIVATE ${_nvim_dir}/src ${_sandbox_dir})
    target_include_directories(korin_ui_neovim_tests SYSTEM PRIVATE "${KORIN_UI_MSGPACK_INCLUDE}")
    target_compile_definitions(korin_ui_neovim_tests PRIVATE MSGPACK_NO_BOOST
        KR_UI_RPC_PEER="${_nvim_dir}/tests/rpc_peer.py")
endif()

if(TARGET korin_ui_lua)
    korin_ui_test(korin_ui_lua_tests PREFIX "ui.lua."
        SOURCES ${CMAKE_CURRENT_SOURCE_DIR}/../lua/tests/test_lua_runtime.cpp
        LINKS korin::ui_lua)
endif()

# Dear ImGui panels: headless ImGui, no window or GPU.
if(TARGET korin_ui_imgui)
    korin_ui_test(korin_ui_imgui_tests PREFIX "ui.imgui."
        SOURCES ${CMAKE_CURRENT_SOURCE_DIR}/../imgui/tests/test_imgui_panel.cpp
        LINKS korin::ui_imgui)
endif()
