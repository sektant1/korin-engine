# korin::ui_imgui: Dear ImGui panels confined to ui windows (the inspector buffer). ImGui never
# owns layout. Uses an existing Dear ImGui target when KORIN_UI_IMGUI_TARGET names one (the
# engine's, once vendor/ has it), else fetches Dear ImGui and builds its core files.
set(KORIN_UI_IMGUI_TARGET "" CACHE STRING "Existing Dear ImGui target to use (empty: fetch it)")

set(_ui_imgui_target "${KORIN_UI_IMGUI_TARGET}")
if(_ui_imgui_target STREQUAL "")
    include(FetchContent)
    FetchContent_Declare(korin_ui_dear_imgui
        GIT_REPOSITORY https://github.com/ocornut/imgui.git
        GIT_TAG        v1.93.1
        GIT_SHALLOW    TRUE)
    FetchContent_MakeAvailable(korin_ui_dear_imgui)
    set(src "${korin_ui_dear_imgui_SOURCE_DIR}")
    set(KORIN_UI_DEAR_IMGUI_DIR "${src}" CACHE INTERNAL "")
    # Third-party: no Korin warnings.
    add_library(korin_ui_dear_imgui STATIC
        ${src}/imgui.cpp ${src}/imgui_draw.cpp ${src}/imgui_tables.cpp
        ${src}/imgui_widgets.cpp ${src}/imgui_demo.cpp)
    add_library(korin::ui_dear_imgui ALIAS korin_ui_dear_imgui)
    target_compile_features(korin_ui_dear_imgui PUBLIC cxx_std_20)
    target_include_directories(korin_ui_dear_imgui SYSTEM PUBLIC ${src})
    set(_ui_imgui_target korin_ui_dear_imgui)
endif()

korin_ui_module(imgui EXCEPTIONS SOURCES src/panel.cpp src/inspector.cpp src/fields.cpp)
target_link_libraries(korin_ui_imgui PUBLIC korin::ui_editor ${_ui_imgui_target})

# Dear ImGui's own Vulkan + SDL3 backends, for the ui sandbox and the engine editor (an engine
# that runs Dear ImGui already keeps its own).
if(TARGET korin_ui_dear_imgui AND KORIN_UI_VULKAN AND KORIN_UI_SDL3)
    find_package(Vulkan REQUIRED)
    find_package(SDL3 CONFIG REQUIRED)
    add_library(korin_ui_imgui_backends STATIC
        ${KORIN_UI_DEAR_IMGUI_DIR}/backends/imgui_impl_vulkan.cpp
        ${KORIN_UI_DEAR_IMGUI_DIR}/backends/imgui_impl_sdl3.cpp)
    target_include_directories(korin_ui_imgui_backends SYSTEM PUBLIC ${KORIN_UI_DEAR_IMGUI_DIR}/backends)
    target_link_libraries(korin_ui_imgui_backends PUBLIC korin_ui_dear_imgui Vulkan::Vulkan SDL3::SDL3)
endif()

# korin_ui_imgui_host: those backends on a korin::ui_app window (korin/ui/imgui/vulkan_host.h).
if(TARGET korin_ui_imgui_backends AND TARGET korin_ui_app)
    add_library(korin_ui_imgui_host STATIC host/src/vulkan_host.cpp)
    add_library(korin::ui_imgui_host ALIAS korin_ui_imgui_host)
    target_include_directories(korin_ui_imgui_host PUBLIC host/include)
    target_link_libraries(korin_ui_imgui_host PUBLIC korin::ui_imgui korin::ui_app korin_ui_imgui_backends)
    korin_ui_exception_model(korin_ui_imgui_host EXCEPTIONS)
    korin_ui_warnings(korin_ui_imgui_host)
endif()
