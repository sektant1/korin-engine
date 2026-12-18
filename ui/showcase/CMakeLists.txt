add_executable(showcase main.cpp)
target_link_libraries(showcase PRIVATE
    vimkorin::core vimkorin::vulkan vimkorin::sdl3 vimkorin::app vimkorin_warnings)

# Needs a display and a Vulkan GPU: run with `ctest --preset gpu`.
add_test(NAME showcase_screenshot
         COMMAND showcase --scale 1 --size 1440x900
                 --screenshot ${CMAKE_CURRENT_BINARY_DIR}/showcase.png)
set_tests_properties(showcase_screenshot PROPERTIES LABELS gpu TIMEOUT 60)
