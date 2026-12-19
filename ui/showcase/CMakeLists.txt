# korin_ui_showcase: every design-system component as the library draws it (like the ImGui demo).
korin_ui_executable(korin_ui_showcase EXCEPTIONS
    SOURCES main.cpp
    LINKS korin::ui korin::ui_vulkan korin::ui_sdl3 korin::ui_app)

# Needs a display and a Vulkan GPU: label `gpu` (excluded from the default test presets).
add_test(NAME ui.showcase_screenshot
         COMMAND korin_ui_showcase --scale 1 --size 1440x900
                 --screenshot ${CMAKE_CURRENT_BINARY_DIR}/showcase.png)
set_tests_properties(ui.showcase_screenshot PROPERTIES LABELS "ui;gpu" TIMEOUT 60)
