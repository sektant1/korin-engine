# korin::ui_sdl3: SDL3 input routing, DPI and clipboard for the Editor.
find_package(SDL3 CONFIG REQUIRED)
korin_ui_module(sdl3 SOURCES src/platform.cpp src/input_router.cpp)
target_link_libraries(korin_ui_sdl3 PUBLIC korin::ui_editor SDL3::SDL3)
