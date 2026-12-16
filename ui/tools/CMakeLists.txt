add_executable(render_check render_check/main.cpp)
target_link_libraries(render_check PRIVATE
    vimkorin::core vimkorin::vulkan vimkorin::sdl3 vimkorin::app vimkorin_warnings)
