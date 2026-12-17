if(NOT TARGET vimkorin::lua)
    message(STATUS "sandbox: skipped (needs VIMKORIN_LUA)")
    return()
endif()
add_executable(sandbox main.cpp)
target_link_libraries(sandbox PRIVATE
    vimkorin::core vimkorin::vulkan vimkorin::sdl3 vimkorin::app vimkorin::lua vimkorin_warnings)
target_compile_definitions(sandbox PRIVATE
    VIMKORIN_SANDBOX_INIT="${CMAKE_CURRENT_SOURCE_DIR}/init.lua")
