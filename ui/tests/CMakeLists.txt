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
)
target_link_libraries(vimkorin_tests PRIVATE vimkorin::core doctest::doctest vimkorin_warnings)

include(${doctest_SOURCE_DIR}/scripts/cmake/doctest.cmake)
doctest_discover_tests(vimkorin_tests)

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
            target_link_libraries(vimkorin_neovim_tests PRIVATE vimkorin::lua)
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
