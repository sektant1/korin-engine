add_executable(render_check render_check/main.cpp)
target_link_libraries(render_check PRIVATE
    vimkorin::core vimkorin::vulkan vimkorin::sdl3 vimkorin::app vimkorin_warnings)

# Needs a display and a Vulkan GPU: run with `ctest --preset gpu`.
foreach(scale 1 2 3)
    add_test(NAME render_check_${scale}x
             COMMAND render_check --scale ${scale}
                     --out ${CMAKE_CURRENT_BINARY_DIR}/render_check_${scale}x.png)
    set_tests_properties(render_check_${scale}x PROPERTIES LABELS gpu TIMEOUT 60)
endforeach()
add_test(NAME render_check_unorm COMMAND render_check --scale 1 --unorm
         --out ${CMAKE_CURRENT_BINARY_DIR}/render_check_unorm.png)
set_tests_properties(render_check_unorm PROPERTIES LABELS gpu TIMEOUT 60)
