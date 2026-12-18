find_package(SDL3 CONFIG REQUIRED)
vimkorin_module(sdl3 SOURCES src/platform.cpp src/input_router.cpp)
target_link_libraries(vimkorin_sdl3 PUBLIC vimkorin::editor SDL3::SDL3)
