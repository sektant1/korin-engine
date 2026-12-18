# Minimal host integrations, built in-tree.
#   minimal       : Editor::start, events and draw lists; no window, GPU, Lua, ImGui or Neovim.
#   glfw_opengl3  : a real window through GLFW + the OpenGL 3 backend.
korin_ui_executable(korin_ui_example_minimal
    SOURCES minimal/main.cpp
    LINKS korin::ui_editor)
add_test(NAME ui.example_minimal COMMAND korin_ui_example_minimal)
set_tests_properties(ui.example_minimal PROPERTIES LABELS ui)

if(TARGET korin_ui_glfw AND TARGET korin_ui_opengl3)
    # No GL library is linked: every GL call goes through glfwGetProcAddress.
    korin_ui_executable(korin_ui_example_glfw_opengl3
        SOURCES glfw_opengl3/main.cpp
        LINKS korin::ui_editor korin::ui_glfw korin::ui_opengl3)
    add_test(NAME ui.example_glfw_opengl3 COMMAND korin_ui_example_glfw_opengl3 --frames 3)
    set_tests_properties(ui.example_glfw_opengl3 PROPERTIES LABELS "ui;gpu" TIMEOUT 60)
endif()
