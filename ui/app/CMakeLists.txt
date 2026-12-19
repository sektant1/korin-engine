# korin::ui_app: SDL3 window + Vulkan swapchain helper for the ui sandbox, showcase and pixel
# checks. The engine editor will replace it with core/platform + engine/rhi (docs/building-path).
find_package(SDL3 CONFIG REQUIRED)
find_package(Vulkan REQUIRED)
korin_ui_module(app EXCEPTIONS SOURCES
    src/window.cpp
    src/vk_context.cpp
    src/image_io.cpp
    src/texture.cpp
)
target_include_directories(korin_ui_app SYSTEM PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/../third_party/stb")
target_link_libraries(korin_ui_app PUBLIC korin::ui SDL3::SDL3 Vulkan::Vulkan)
