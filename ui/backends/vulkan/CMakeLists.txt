# korin::ui_vulkan: Vulkan 1.3 renderer (dynamic rendering). Takes the host's device and queue.
find_package(Vulkan REQUIRED COMPONENTS glslc)

set(gen_dir "${CMAKE_CURRENT_BINARY_DIR}/generated")
file(MAKE_DIRECTORY "${gen_dir}")
set(shader_incs)
foreach(stage vert frag)
    set(src "${CMAKE_CURRENT_SOURCE_DIR}/shaders/cell.${stage}")
    set(out "${gen_dir}/cell.${stage}.inc")
    add_custom_command(OUTPUT "${out}"
        COMMAND Vulkan::glslc -O --target-env=vulkan1.3 -mfmt=c "${src}" -o "${out}"
        DEPENDS "${src}" VERBATIM
        COMMENT "glslc cell.${stage}")
    list(APPEND shader_incs "${out}")
endforeach()

korin_ui_module(vulkan EXCEPTIONS SOURCES src/renderer.cpp ${shader_incs})
target_include_directories(korin_ui_vulkan PRIVATE "${gen_dir}")
target_link_libraries(korin_ui_vulkan PUBLIC korin::ui Vulkan::Vulkan)
