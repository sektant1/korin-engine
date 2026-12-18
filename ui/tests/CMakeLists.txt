include(FetchContent)
FetchContent_Declare(doctest
    GIT_REPOSITORY https://github.com/doctest/doctest.git
    GIT_TAG        v2.4.11
    GIT_SHALLOW    TRUE)
set(DOCTEST_NO_INSTALL ON CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(doctest)

add_executable(vimkorin_tests
    main.cpp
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
target_link_libraries(vimkorin_tests PRIVATE vimkorin::core doctest::doctest vimkorin_warnings)

include(${doctest_SOURCE_DIR}/scripts/cmake/doctest.cmake)
doctest_discover_tests(vimkorin_tests)

add_executable(vimkorin_editor_tests main.cpp test_editor_api.cpp)
target_link_libraries(vimkorin_editor_tests PRIVATE vimkorin::editor doctest::doctest vimkorin_warnings)
doctest_discover_tests(vimkorin_editor_tests)
if(VIMKORIN_INSTALL AND PROJECT_IS_TOP_LEVEL)
    add_test(NAME external_consumer COMMAND ${CMAKE_COMMAND}
        "-DROOT=${PROJECT_SOURCE_DIR}" "-DBUILD=${PROJECT_BINARY_DIR}"
        "-DGENERATOR=${CMAKE_GENERATOR}" "-DCOMPILER=${CMAKE_CXX_COMPILER}"
        "-DCONFIG=$<CONFIG>" "-DLIBDIR=${CMAKE_INSTALL_LIBDIR}"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/consumer.cmake")
endif()
if(TARGET vimkorin::glfw)
    target_sources(vimkorin_editor_tests PRIVATE test_glfw_router.cpp)
    target_link_libraries(vimkorin_editor_tests PRIVATE vimkorin::glfw)
endif()
if(TARGET vimkorin::sdl3)
    target_sources(vimkorin_editor_tests PRIVATE test_input_router.cpp)
    target_link_libraries(vimkorin_editor_tests PRIVATE vimkorin::sdl3)
endif()

if(TARGET vimkorin::neovim)
    add_executable(vimkorin_neovim_tests main.cpp
        ${PROJECT_SOURCE_DIR}/neovim/tests/test_rpc.cpp
        ${PROJECT_SOURCE_DIR}/neovim/tests/test_grid.cpp)
    find_program(VIMKORIN_NVIM_EXECUTABLE nvim)
    if(VIMKORIN_NVIM_EXECUTABLE)
        target_sources(vimkorin_neovim_tests PRIVATE ${PROJECT_SOURCE_DIR}/neovim/tests/test_session.cpp)
        if(TARGET vimkorin::lua)
            target_sources(vimkorin_neovim_tests PRIVATE
                ${PROJECT_SOURCE_DIR}/sandbox/test_editor.cpp ${PROJECT_SOURCE_DIR}/sandbox/editor.cpp)
            target_include_directories(vimkorin_neovim_tests PRIVATE ${PROJECT_SOURCE_DIR}/sandbox)
            target_link_libraries(vimkorin_neovim_tests PRIVATE vimkorin::lua vimkorin::editor)
        endif()
    else()
        message(STATUS "neovim: integration tests skipped (no nvim on PATH); "
                       "RPC and grid tests still run")
    endif()
    target_include_directories(vimkorin_neovim_tests PRIVATE ${PROJECT_SOURCE_DIR}/neovim/src)
    target_include_directories(vimkorin_neovim_tests SYSTEM PRIVATE "${VIMKORIN_MSGPACK_INCLUDE}")
    target_compile_definitions(vimkorin_neovim_tests PRIVATE MSGPACK_NO_BOOST
        VIMKORIN_RPC_PEER="${PROJECT_SOURCE_DIR}/neovim/tests/rpc_peer.py")
    target_link_libraries(vimkorin_neovim_tests PRIVATE vimkorin::neovim doctest::doctest vimkorin_warnings)
    doctest_discover_tests(vimkorin_neovim_tests TEST_PREFIX "neovim: ")
endif()

# Lua runtime tests: a separate binary, so vimkorin_tests keeps linking only the core.
if(TARGET vimkorin::lua)
    add_executable(vimkorin_lua_tests main.cpp ${PROJECT_SOURCE_DIR}/lua/tests/test_lua_runtime.cpp)
    target_link_libraries(vimkorin_lua_tests PRIVATE vimkorin::lua doctest::doctest vimkorin_warnings)
    doctest_discover_tests(vimkorin_lua_tests TEST_PREFIX "lua: ")
endif()

# Dear ImGui panels: headless ImGui, no window or GPU.
if(TARGET vimkorin::imgui)
    add_executable(vimkorin_imgui_tests main.cpp ${PROJECT_SOURCE_DIR}/imgui/tests/test_imgui_panel.cpp)
    target_link_libraries(vimkorin_imgui_tests PRIVATE vimkorin::imgui doctest::doctest vimkorin_warnings)
    doctest_discover_tests(vimkorin_imgui_tests TEST_PREFIX "imgui: ")
endif()
