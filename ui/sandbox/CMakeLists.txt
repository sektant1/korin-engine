if(NOT TARGET vimkorin::lua OR NOT TARGET vimkorin::neovim)
    message(STATUS "sandbox: skipped (needs VIMKORIN_LUA and VIMKORIN_NEOVIM)")
    return()
endif()
add_executable(sandbox main.cpp editor.cpp)
target_link_libraries(sandbox PRIVATE
    vimkorin::editor vimkorin::vulkan vimkorin::sdl3 vimkorin::app vimkorin::lua vimkorin::neovim
    vimkorin_warnings)
target_compile_definitions(sandbox PRIVATE
    VIMKORIN_SANDBOX_INIT="${CMAKE_CURRENT_SOURCE_DIR}/init.lua")
if(TARGET vimkorin_imgui_backends)
    target_link_libraries(sandbox PRIVATE vimkorin::imgui vimkorin_imgui_backends)
    target_compile_definitions(sandbox PRIVATE VIMKORIN_SANDBOX_IMGUI)
endif()
