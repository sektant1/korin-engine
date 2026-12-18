# vimkorin::imgui: Dear ImGui panels confined to vim-korin windows (CLAUDE.md, the
# inspector buffer). Uses the host's `imgui` target when there is one (set
# VIMKORIN_IMGUI_TARGET), else fetches Dear ImGui and builds its core files.
set(VIMKORIN_IMGUI_TARGET "" CACHE STRING "Existing Dear ImGui target to use (empty: fetch it)")

if(VIMKORIN_IMGUI_TARGET STREQUAL "")
    include(FetchContent)
    FetchContent_Declare(vimkorin_dear_imgui
        GIT_REPOSITORY https://github.com/ocornut/imgui.git
        GIT_TAG        v1.93.1
        GIT_SHALLOW    TRUE)
    FetchContent_MakeAvailable(vimkorin_dear_imgui)
    set(src "${vimkorin_dear_imgui_SOURCE_DIR}")
    set(VIMKORIN_DEAR_IMGUI_DIR "${src}" CACHE INTERNAL "")
    add_library(vimkorin_dear_imgui STATIC
        ${src}/imgui.cpp ${src}/imgui_draw.cpp ${src}/imgui_tables.cpp
        ${src}/imgui_widgets.cpp ${src}/imgui_demo.cpp)
    add_library(vimkorin::dear_imgui ALIAS vimkorin_dear_imgui)
    set_target_properties(vimkorin_dear_imgui PROPERTIES EXPORT_NAME dear_imgui)
    target_include_directories(vimkorin_dear_imgui SYSTEM PUBLIC
        $<BUILD_INTERFACE:${src}> $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}/imgui>)
    set(VIMKORIN_EXPORT_TARGETS ${VIMKORIN_EXPORT_TARGETS} vimkorin_dear_imgui CACHE INTERNAL "")
    if(VIMKORIN_INSTALL)
        install(FILES ${src}/imgui.h ${src}/imconfig.h ${src}/LICENSE.txt
                DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/imgui)
    endif()
    set(VIMKORIN_IMGUI_TARGET vimkorin_dear_imgui)
endif()

vimkorin_module(imgui SOURCES src/panel.cpp src/inspector.cpp src/fields.cpp)
target_link_libraries(vimkorin_imgui PUBLIC vimkorin::editor ${VIMKORIN_IMGUI_TARGET})

# Dear ImGui's own Vulkan + SDL3 backends, for the sandbox only (hosts use theirs).
if(PROJECT_IS_TOP_LEVEL AND TARGET vimkorin_dear_imgui AND VIMKORIN_BACKEND_VULKAN AND VIMKORIN_BACKEND_SDL3)
    find_package(Vulkan REQUIRED)
    find_package(SDL3 CONFIG REQUIRED)
    add_library(vimkorin_imgui_backends STATIC
        ${VIMKORIN_DEAR_IMGUI_DIR}/backends/imgui_impl_vulkan.cpp
        ${VIMKORIN_DEAR_IMGUI_DIR}/backends/imgui_impl_sdl3.cpp)
    target_include_directories(vimkorin_imgui_backends SYSTEM PUBLIC ${VIMKORIN_DEAR_IMGUI_DIR}/backends)
    target_link_libraries(vimkorin_imgui_backends PUBLIC vimkorin_dear_imgui Vulkan::Vulkan SDL3::SDL3)
endif()
