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

# The same card through the OpenGL backend. Links the system GL only for the tool's own
# offscreen framebuffer and readback; vimkorin::opengl3 itself links no GL.
if(VIMKORIN_BACKEND_OPENGL3)
    find_package(OpenGL COMPONENTS OpenGL)
    if(OpenGL_OpenGL_FOUND)
        add_executable(gl_check gl_check/main.cpp)
        target_link_libraries(gl_check PRIVATE
            vimkorin::core vimkorin::opengl3 vimkorin::app OpenGL::OpenGL vimkorin_warnings)
        foreach(scale 1 2 3)
            add_test(NAME gl_check_${scale}x
                     COMMAND gl_check --scale ${scale}
                             --out ${CMAKE_CURRENT_BINARY_DIR}/gl_check_${scale}x.png)
            set_tests_properties(gl_check_${scale}x PROPERTIES LABELS gpu TIMEOUT 60)
        endforeach()
        add_test(NAME gl_check_unorm COMMAND gl_check --unorm
                 --out ${CMAKE_CURRENT_BINARY_DIR}/gl_check_unorm.png)
        add_test(NAME gl_check_es COMMAND gl_check --es
                 --out ${CMAKE_CURRENT_BINARY_DIR}/gl_check_es.png)
        set_tests_properties(gl_check_unorm gl_check_es PROPERTIES LABELS gpu TIMEOUT 60)
    endif()
endif()
