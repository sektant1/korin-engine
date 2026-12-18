# Pixel checks: render_check (Vulkan) and gl_check (OpenGL) draw the same card (card.h) and must
# read back identical pixels. Need a display and a GPU: label `gpu`.
korin_ui_executable(korin_ui_render_check EXCEPTIONS
    SOURCES render_check/main.cpp
    LINKS korin::ui korin::ui_vulkan korin::ui_sdl3 korin::ui_app)

foreach(scale 1 2 3)
    add_test(NAME ui.render_check_${scale}x
             COMMAND korin_ui_render_check --scale ${scale}
                     --out ${CMAKE_CURRENT_BINARY_DIR}/render_check_${scale}x.png)
    set_tests_properties(ui.render_check_${scale}x PROPERTIES LABELS "ui;gpu" TIMEOUT 60)
endforeach()
add_test(NAME ui.render_check_unorm COMMAND korin_ui_render_check --scale 1 --unorm
         --out ${CMAKE_CURRENT_BINARY_DIR}/render_check_unorm.png)
set_tests_properties(ui.render_check_unorm PROPERTIES LABELS "ui;gpu" TIMEOUT 60)

# The same card through the OpenGL backend. Links the system GL only for the tool's own
# offscreen framebuffer and readback; korin::ui_opengl3 itself links no GL.
if(TARGET korin_ui_opengl3)
    find_package(OpenGL COMPONENTS OpenGL)
    if(OpenGL_OpenGL_FOUND)
        korin_ui_executable(korin_ui_gl_check EXCEPTIONS
            SOURCES gl_check/main.cpp
            LINKS korin::ui korin::ui_opengl3 korin::ui_app OpenGL::OpenGL)
        foreach(scale 1 2 3)
            add_test(NAME ui.gl_check_${scale}x
                     COMMAND korin_ui_gl_check --scale ${scale}
                             --out ${CMAKE_CURRENT_BINARY_DIR}/gl_check_${scale}x.png)
            set_tests_properties(ui.gl_check_${scale}x PROPERTIES LABELS "ui;gpu" TIMEOUT 60)
        endforeach()
        add_test(NAME ui.gl_check_unorm COMMAND korin_ui_gl_check --unorm
                 --out ${CMAKE_CURRENT_BINARY_DIR}/gl_check_unorm.png)
        add_test(NAME ui.gl_check_es COMMAND korin_ui_gl_check --es
                 --out ${CMAKE_CURRENT_BINARY_DIR}/gl_check_es.png)
        set_tests_properties(ui.gl_check_unorm ui.gl_check_es PROPERTIES LABELS "ui;gpu" TIMEOUT 60)
    endif()
endif()
