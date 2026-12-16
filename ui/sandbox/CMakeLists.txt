add_executable(sandbox main.cpp)
target_link_libraries(sandbox PRIVATE
    vimkorin::core vimkorin::vulkan vimkorin::sdl3 vimkorin::app vimkorin_warnings)
