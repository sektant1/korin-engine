find_package(SDL3 CONFIG REQUIRED)
find_package(Vulkan REQUIRED)
vimkorin_module(app SOURCES
    src/window.cpp
    src/vk_context.cpp
    src/image_io.cpp
    src/texture.cpp
)
target_include_directories(vimkorin_app PRIVATE "${PROJECT_SOURCE_DIR}/third_party/stb")
target_link_libraries(vimkorin_app PUBLIC vimkorin::core SDL3::SDL3 Vulkan::Vulkan)
