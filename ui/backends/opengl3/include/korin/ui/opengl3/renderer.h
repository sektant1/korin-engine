// Korin UI OpenGL 3.3 core / OpenGL ES 3.0 renderer backend.
//
// Like Dear ImGui's OpenGL3 backend: the host owns the context, the window and the
// framebuffer; this draws a kr::ui::DrawList into whatever framebuffer is bound.
// It needs no GL headers or GL library at build time: the host passes its loader
// (SDL_GL_GetProcAddress, glfwGetProcAddress, eglGetProcAddress...), which must also
// resolve GL 1.x entry points (SDL and GLFW do).
//
//   kr::ui::opengl3::Renderer ui({.getProcAddress = SDL_GL_GetProcAddress}, atlas);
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
//   canvas.image(rect, kr::ui::opengl3::textureId(scene_color_tex));
//
// The texture's own filter and wrap parameters apply. It is drawn opaque.
//
// Color space: with GL_FRAMEBUFFER_SRGB enabled on an sRGB framebuffer, pass
// ColorSpace::Linear; otherwise ColorSpace::Srgb. Either way text on `editor` lands
// as #E6E1D6 (guide 11.2).
#pragma once

#include "korin/ui/cell_metrics.h"
#include "korin/ui/draw_data.h"
#include "korin/ui/draw_list.h"
#include "korin/ui/font_atlas.h"
#include "korin/ui/theme.h"

#include <memory>

namespace kr::ui::opengl3 {

using GetProcAddress = void* (*)(const char* name);

struct InitInfo {
    GetProcAddress getProcAddress = nullptr;
    ColorSpace colorSpace = ColorSpace::Srgb;
    // "#version 330 core" for desktop GL 3.3+, "#version 300 es" for GLES 3 / WebGL 2.
    const char* glslVersion = "#version 330 core";
};

// The TextureId of a host GL texture name, like ImGui's ImTextureID.
inline TextureId textureId(unsigned int glTexture) {
    return glTexture;
}

class Renderer {
  public:
    // With the host's context current. A missing entry point or a shader that does not
    // compile goes to kr::ui::fatal (error.h): std::runtime_error by default.
    Renderer(const InitInfo& info, FontAtlas& atlas);
    // With the same context current.
    ~Renderer();
    Renderer(const Renderer&) = delete;
    Renderer& operator=(const Renderer&) = delete;

    // Tessellates `list` and draws it into the bound framebuffer, `width` x `height`
    // physical px. Uploads new glyphs first.
    void render(const Theme& theme, const CellMetrics& metrics, const DrawList& list, int width, int height);
    // Draws already tessellated data (kr::ui::tessellate with this atlas). Upload the
    // atlas first with updateAtlas() if it is dirty.
    void render(const DrawData& data, int width, int height);
    // Uploads the atlas' dirty rect, if any, and clears it.
    void updateAtlas();

    ColorSpace colorSpace() const { return m_colorSpace; }

  private:
    struct Gl;
    std::unique_ptr<Gl> m_gl;
    FontAtlas& m_atlas;
    ColorSpace m_colorSpace;
    unsigned int m_program = 0, m_vao = 0, m_vbo = 0, m_ibo = 0, m_atlasTex = 0;
    int m_uViewport = -1, m_uOpaque = -1, m_uTex = -1;
    DrawData m_data; // reused by render(list)
};

} // namespace kr::ui::opengl3
