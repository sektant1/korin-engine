# korin_ui_sandbox: the whole editor UI running standalone (SDL3 + Vulkan), with a Lua init file,
# embedded Neovim text panels and, when available, the Dear ImGui inspector.
if(NOT TARGET korin_ui_lua OR NOT TARGET korin_ui_neovim)
    message(STATUS "Korin UI: sandbox skipped (needs KORIN_UI_LUA and KORIN_UI_NEOVIM)")
    return()
endif()
korin_ui_executable(korin_ui_sandbox EXCEPTIONS
    SOURCES main.cpp editor.cpp
    LINKS korin::ui_editor korin::ui_vulkan korin::ui_sdl3 korin::ui_app korin::ui_lua korin::ui_neovim)
target_compile_definitions(korin_ui_sandbox PRIVATE
    KR_UI_SANDBOX_INIT="${CMAKE_CURRENT_SOURCE_DIR}/init.lua")
if(TARGET korin_ui_imgui_backends)
    target_link_libraries(korin_ui_sandbox PRIVATE korin::ui_imgui korin_ui_imgui_backends)
    target_compile_definitions(korin_ui_sandbox PRIVATE KR_UI_SANDBOX_IMGUI)
endif()
