find_package(glfw3 3.3 CONFIG REQUIRED)
vimkorin_module(glfw SOURCES src/input_router.cpp)
target_link_libraries(vimkorin_glfw PUBLIC vimkorin::editor glfw)
