find_package(SDL3 CONFIG REQUIRED)
vimkorin_module(sdl3 SOURCES src/platform.cpp)
target_link_libraries(vimkorin_sdl3 PUBLIC vimkorin::core SDL3::SDL3)
