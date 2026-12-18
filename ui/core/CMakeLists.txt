find_package(Freetype REQUIRED)

# Fonts embedded in the library, so hosts need no asset path (like ImGui's default font).
set(gen_dir "${CMAKE_CURRENT_BINARY_DIR}/generated")
file(MAKE_DIRECTORY "${gen_dir}")
set(font_incs)
foreach(face Regular Bold)
    set(src "${VIMKORIN_ASSET_DIR}/fonts/JetBrainsMonoNL-${face}.ttf")
    set(out "${gen_dir}/JetBrainsMonoNL-${face}.ttf.inc")
    add_custom_command(OUTPUT "${out}"
        COMMAND ${CMAKE_COMMAND} -DINPUT=${src} -DOUTPUT=${out}
                -P "${PROJECT_SOURCE_DIR}/cmake/EmbedFile.cmake"
        DEPENDS "${src}" "${PROJECT_SOURCE_DIR}/cmake/EmbedFile.cmake" VERBATIM
        COMMENT "embed JetBrainsMonoNL-${face}.ttf")
    list(APPEND font_incs "${out}")
endforeach()

vimkorin_module(core SOURCES
    src/theme.cpp
    src/cell_metrics.cpp
    src/draw_list.cpp
    src/draw_data.cpp
    src/error.cpp
    src/canvas.cpp
    src/font_atlas.cpp
    src/layout_tree.cpp
    src/focus.cpp
    src/status_line.cpp
    src/menu_bar.cpp
    src/split_view.cpp
    src/key_notation.cpp
    src/command_registry.cpp
    src/line_editor.cpp
    src/keymap.cpp
    src/modal_input.cpp
    src/command_line.cpp
    src/console.cpp
    src/showcase.cpp
    src/tree_view.cpp
    src/file_tree.cpp
    src/finder.cpp
    src/key_help.cpp
    src/which_key.cpp
    src/text_view.cpp
    src/workspace.cpp
    src/clipboard.cpp
    src/workspace_finder.cpp
    src/navigation.cpp
    src/actions.cpp
    src/settings.cpp
    src/settings_view.cpp
    src/workspace_settings.cpp
    src/hierarchy.cpp
    ${font_incs}
)
target_include_directories(vimkorin_core PRIVATE "${gen_dir}")
target_link_libraries(vimkorin_core PRIVATE Freetype::Freetype)
