// gl_check: draws the render_check test card with the OpenGL backend
// (kr::ui::opengl3) into an offscreen framebuffer and verifies it pixel by pixel,
// with the same checks as render_check (Vulkan). Both should write the same PNG.
//
//   gl_check [--scale N] [--out card.png] [--unorm] [--es]
//
// --unorm: an RGBA8 target with sRGB tokens passed through (else SRGB8_ALPHA8 with
// GL_FRAMEBUFFER_SRGB and linear tokens). --es: an OpenGL ES 3.0 context.
#include "korin/ui/app/image_io.h"
#include "korin/ui/font_atlas.h"
#include "korin/ui/opengl3/renderer.h"

#include <SDL3/SDL.h>

#include "../render_check/card.h"

#define GL_GLEXT_PROTOTYPES // NOLINT(readability-identifier-naming): third-party switch
#include <GL/glcorearb.h>
#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <string>

using card::report;

namespace {

void* getProc(const char* name) {
    return reinterpret_cast<void*>(SDL_GL_GetProcAddress(name));
}

GLuint makeTexture(GLint internal, int w, int h, const void* pixels) {
    GLuint t = 0;
    glGenTextures(1, &t);
    glBindTexture(GL_TEXTURE_2D, t);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D, 0, internal, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
    glBindTexture(GL_TEXTURE_2D, 0);
    return t;
}

} // namespace

int main(int argc, char** argv) {
    int scale = 1;
    std::string out = "gl_check.png";
    bool unorm = false, es = false;
    for (int i = 1; i < argc; ++i) {
        if (!std::strcmp(argv[i], "--scale") && i + 1 < argc) {
            scale = std::atoi(argv[++i]);
        } else if (!std::strcmp(argv[i], "--out") && i + 1 < argc) {
            out = argv[++i];
        } else if (!std::strcmp(argv[i], "--unorm")) {
            unorm = true;
        } else if (!std::strcmp(argv[i], "--es")) {
            es = true;
        }
    }
    if (scale <= 0) {
        scale = 1;
    }
    const int w = 900, h = 560; // the render_check window size

    if (!SDL_Init(SDL_INIT_VIDEO)) {
        std::fprintf(stderr, "error: SDL_Init: %s\n", SDL_GetError());
        return 2;
    }
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK,
                        es ? SDL_GL_CONTEXT_PROFILE_ES : SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, es ? 0 : 3);
    SDL_Window* window = SDL_CreateWindow("gl_check", 64, 64, SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN);
    SDL_GLContext ctx = window ? SDL_GL_CreateContext(window) : nullptr;
    if (!ctx) {
        std::fprintf(stderr, "error: no GL context: %s\n", SDL_GetError());
        return 2;
    }

    try {
        std::printf("gl %s, %s, target %s, scale %dx\n",
                    reinterpret_cast<const char*>(glGetString(GL_VERSION)),
                    reinterpret_cast<const char*>(glGetString(GL_RENDERER)),
                    unorm ? "UNORM" : "sRGB",
                    scale);
        kr::ui::FontAtlas atlas;
        const kr::ui::Theme theme;
        const kr::ui::CellMetrics m = kr::ui::measureCellMetrics(atlas, theme, scale);
        const auto space = unorm ? kr::ui::ColorSpace::Srgb : kr::ui::ColorSpace::Linear;
        kr::ui::opengl3::Renderer renderer({.getProcAddress = getProc,
                                            .colorSpace = space,
                                            .glslVersion = es ? "#version 300 es" : "#version 330 core"},
                                           atlas);

        // Offscreen target, like the swapchain image render_check reads back.
        const GLuint target = makeTexture(unorm ? GL_RGBA8 : GL_SRGB8_ALPHA8, w, h, nullptr);
        GLuint fbo = 0;
        glGenFramebuffers(1, &fbo);
        glBindFramebuffer(GL_FRAMEBUFFER, fbo);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, target, 0);
        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
            throw std::runtime_error("offscreen framebuffer incomplete");
        }
        if (!unorm && !es) {
            glEnable(GL_FRAMEBUFFER_SRGB);
        }

        const auto rgba = card::imageRgba(theme);
        const GLuint image = makeTexture(unorm ? GL_RGBA8 : GL_SRGB8_ALPHA8, 2, 2, rgba.data());
        const card::Card k = card::build(theme, m, w, kr::ui::opengl3::textureId(image));

        float desk[3];
        kr::ui::tokenColor(theme, kr::ui::Token::Desk, space, desk);
        glClearColor(desk[0], desk[1], desk[2], 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);
        // Frame 1: a few glyphs. Frame 2: the card, whose other glyphs arrive through
        // the incremental atlas upload.
        renderer.render(theme, m, card::warmUp(theme, m), w, h);
        glClear(GL_COLOR_BUFFER_BIT);
        renderer.render(theme, m, k.windows, w, h);
        renderer.render(theme, m, k.images, w, h);

        // The backend restores what it changed.
        GLint boundFbo = 0, prog = 0;
        glGetIntegerv(GL_FRAMEBUFFER_BINDING, &boundFbo);
        glGetIntegerv(GL_CURRENT_PROGRAM, &prog);
        report(GLuint(boundFbo) == fbo && prog == 0, "GL state restored after render");
        report(glGetError() == GL_NO_ERROR, "no GL error");

        // Read back as stored (sRGB-encoded bytes), top row first.
        std::vector<std::uint8_t> bottomUp(std::size_t(w) * h * 4), pixels(bottomUp.size());
        glPixelStorei(GL_PACK_ALIGNMENT, 1);
        glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, bottomUp.data());
        const std::size_t row = std::size_t(w) * 4;
        for (int y = 0; y < h; ++y) {
            std::memcpy(&pixels[std::size_t(y) * row], &bottomUp[std::size_t(h - 1 - y) * row], row);
        }
        if (!kr::ui::app::writePng(out, w, h, pixels)) {
            std::printf("error: cannot write %s\n", out.c_str());
        } else {
            std::printf("wrote %s (%dx%d)\n", out.c_str(), w, h);
        }

        card::check(k, {pixels, w, h}, theme, m, w);
        glDeleteFramebuffers(1, &fbo);
        glDeleteTextures(1, &target);
        glDeleteTextures(1, &image);
    } catch (const std::exception& e) {
        std::fprintf(stderr, "error: %s\n", e.what());
        return 2;
    }
    SDL_GL_DestroyContext(ctx);
    SDL_DestroyWindow(window);
    SDL_Quit();
    std::printf("%s\n", card::g_failures ? "gl_check: FAILED" : "gl_check: all ok");
    return card::g_failures ? 1 : 0;
}
