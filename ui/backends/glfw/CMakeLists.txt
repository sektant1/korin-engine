# korin::ui_glfw: GLFW input routing, DPI and clipboard for the Editor.
find_package(glfw3 3.3 CONFIG REQUIRED)
korin_ui_module(glfw SOURCES src/input_router.cpp)
target_link_libraries(korin_ui_glfw PUBLIC korin::ui_editor glfw)
