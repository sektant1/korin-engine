# Layer 9: tools. docs/13-editor-tools.md, docs/building-path/phase-09-editor-shell.md
# korin_editor is the engine + the editor UI (ui/, korin::ui_editor) in an SDL3 window with a
# Vulkan swapchain. Without those UI modules it builds the version-printing stub, so the
# engine still configures on a machine with no window libraries.
if(TARGET korin_ui_editor AND TARGET korin_ui_vulkan AND TARGET korin_ui_sdl3 AND TARGET korin_ui_app)
    # Engine rules (no exceptions, no RTTI); a korin::ui_app startup failure terminates with
    # its message.
    korin_add_executable(korin_editor
        SOURCES src/main.cpp src/scene.cpp
        LINKS korin_engine korin::ui_editor korin::ui_vulkan korin::ui_sdl3 korin::ui_app)
    if(TARGET korin_ui_imgui_host)
        target_link_libraries(korin_editor PRIVATE korin::ui_imgui_host)
        target_compile_definitions(korin_editor PRIVATE KR_EDITOR_IMGUI)
    endif()
    # Opens a window on the GPU: label gpu, outside the default test presets.
    add_test(NAME editor.screenshot
        COMMAND korin_editor --size 1280x720 --scale 1 --screenshot ${CMAKE_CURRENT_BINARY_DIR}/editor.png)
    set_tests_properties(editor.screenshot PROPERTIES LABELS "editor;gpu" TIMEOUT 60)
else()
    message(STATUS "korin_editor: stub (the UI shell needs KORIN_UI_VULKAN, KORIN_UI_SDL3 and KORIN_UI_APP)")
    korin_add_executable(korin_editor
        SOURCES src/stub.cpp
        LINKS korin_engine)
endif()
