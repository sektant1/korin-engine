// vim-korin OpenGL 3.3 core / OpenGL ES 3.0 renderer backend.
//
// Like Dear ImGui's OpenGL3 backend: the host owns the context, the window and the
// framebuffer; this draws a vimkorin::DrawList into whatever framebuffer is bound.
// It needs no GL headers or GL library at build time: the host passes its loader
// (SDL_GL_GetProcAddress, glfwGetProcAddress, eglGetProcAddress...), which must also
// resolve GL 1.x entry points (SDL and GLFW do).
//
//   vimkorin::opengl3::Renderer ui({.get_proc_address = SDL_GL_GetProcAddress}, atlas);
//   // each frame, with the context current and the target framebuffer bound:
//   ui.render(theme, metrics, frame.windows, width_px, height_px);
//   ui.render(theme, metrics, frame.overlays, width_px, height_px);
//
// render() saves and restores the GL state it changes (program, VAO, buffers, the
// texture on unit 0, its sampler, blend, cull, depth, stencil and scissor tests,
// viewport, pixel unpack state), so it can run in the middle of the host's frame.
//
// Host images (a game view): any GL texture name is its TextureId.
//
//   canvas.image(rect, vimkorin::opengl3::texture_id(scene_color_tex));
//
// The texture's own filter and wrap parameters apply. It is drawn opaque.
//
// Color space: with GL_FRAMEBUFFER_SRGB enabled on an sRGB framebuffer, pass
// ColorSpace::linear; otherwise ColorSpace::srgb. Either way text on `editor` lands
// as #E6E1D6 (guide 11.2).
#pragma once

#include "vimkorin/cell_metrics.hpp"
#include "vimkorin/draw_data.hpp"
#include "vimkorin/draw_list.hpp"
#include "vimkorin/font_atlas.hpp"
#include "vimkorin/theme.hpp"

#include <memory>

namespace vimkorin::opengl3 {

using GetProcAddress = void* (*)(const char* name);

struct InitInfo {
    GetProcAddress get_proc_address = nullptr;
    ColorSpace color_space = ColorSpace::srgb;
    // "#version 330 core" for desktop GL 3.3+, "#version 300 es" for GLES 3 / WebGL 2.
    const char* glsl_version = "#version 330 core";
};

// The TextureId of a host GL texture name, like ImGui's ImTextureID.
inline TextureId texture_id(unsigned int gl_texture) { return gl_texture; }

class Renderer {
public:
    // With the host's context current. A missing entry point or a shader that does not
    // compile goes to vimkorin::fatal (error.hpp): std::runtime_error by default.
    Renderer(const InitInfo& info, FontAtlas& atlas);
    // With the same context current.
    ~Renderer();
    Renderer(const Renderer&) = delete;
    Renderer& operator=(const Renderer&) = delete;

    // Tessellates `list` and draws it into the bound framebuffer, `width` x `height`
    // physical px. Uploads new glyphs first.
    void render(const Theme& theme, const CellMetrics& metrics, const DrawList& list, int width,
                int height);
    // Draws already tessellated data (vimkorin::tessellate with this atlas). Upload the
    // atlas first with update_atlas() if it is dirty.
    void render(const DrawData& data, int width, int height);
    // Uploads the atlas' dirty rect, if any, and clears it.
    void update_atlas();

    ColorSpace color_space() const { return color_space_; }

private:
    struct Gl;
    std::unique_ptr<Gl> gl_;
    FontAtlas& atlas_;
    ColorSpace color_space_;
    unsigned int program_ = 0, vao_ = 0, vbo_ = 0, ibo_ = 0, atlas_tex_ = 0;
    int u_viewport_ = -1, u_opaque_ = -1, u_tex_ = -1;
    DrawData data_;  // reused by render(list)
};

}  // namespace vimkorin::opengl3
