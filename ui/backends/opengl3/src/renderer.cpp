#include "korin/ui/opengl3/renderer.h"

#include "korin/ui/error.h"

#include <cstring>
#include <string>

#include "gl.h"

namespace kr::ui::opengl3 {

using namespace gl;

struct Renderer::Gl : gl::Api {};

namespace {

// The shader every kr::ui::DrawData renderer uses: color * texture. Pixel
// coordinates (top-left origin, y down) go to clip space, y flipped for GL.
const char* kVertex = R"(
layout(location = 0) in vec2 in_pos;
layout(location = 1) in vec2 in_uv;
layout(location = 2) in vec4 in_color;
uniform vec2 u_viewport;
out vec2 v_uv;
out vec4 v_color;
void main() {
    v_uv = in_uv;
    v_color = in_color;
    vec2 p = in_pos / u_viewport * 2.0 - 1.0;
    gl_Position = vec4(p.x, -p.y, 0.0, 1.0);
}
)";

// The atlas is R8 swizzled to (1, 1, 1, R) and sampled NEAREST: glyph quads map texel
// for texel, flat fills read the white texel (0, 0). Host images drop their alpha.
const char* kFragment = R"(
uniform sampler2D u_tex;
uniform int u_opaque;
in vec2 v_uv;
in vec4 v_color;
out vec4 out_color;
void main() {
    vec4 c = v_color * texture(u_tex, v_uv);
    if (u_opaque != 0) c.a = 1.0;
    out_color = c;
}
)";

// 0 and the log in `error` if it does not compile.
GLuint
compile(const gl::Api& g, GLenum stage, const std::string& header, const char* body, std::string& error) {
    const GLuint s = g.CreateShader(stage);
    const GLchar* parts[2] = {header.c_str(), body};
    g.ShaderSource(s, 2, parts, nullptr);
    g.CompileShader(s);
    GLint ok = 0;
    g.GetShaderiv(s, COMPILE_STATUS, &ok);
    if (!ok) {
        GLint n = 0;
        g.GetShaderiv(s, INFO_LOG_LENGTH, &n);
        std::string log(std::size_t(n > 0 ? n : 1), '\0');
        g.GetShaderInfoLog(s, n, nullptr, log.data());
        g.DeleteShader(s);
        error = "kr::ui::opengl3: shader compile failed: " + log;
        return 0;
    }
    return s;
}

// GL state render() touches, saved on entry and put back on exit.
struct SavedState {
    GLint active_texture = 0, program = 0, texture = 0, sampler = 0, array_buffer = 0, vao = 0;
    GLint unpack_buffer = 0;
    GLint viewport[4] = {};
    GLint blend_src_rgb = 0, blend_dst_rgb = 0, blend_src_alpha = 0, blend_dst_alpha = 0;
    GLint blend_eq_rgb = 0, blend_eq_alpha = 0;
    GLboolean blend = 0, cull = 0, depth = 0, stencil = 0, scissor = 0;

    explicit SavedState(const gl::Api& g) {
        g.GetIntegerv(ACTIVE_TEXTURE, &active_texture);
        g.ActiveTexture(TEXTURE0);
        g.GetIntegerv(CURRENT_PROGRAM, &program);
        g.GetIntegerv(TEXTURE_BINDING_2D, &texture);
        g.GetIntegerv(SAMPLER_BINDING, &sampler);
        g.GetIntegerv(ARRAY_BUFFER_BINDING, &array_buffer);
        g.GetIntegerv(VERTEX_ARRAY_BINDING, &vao);
        g.GetIntegerv(PIXEL_UNPACK_BUFFER_BINDING, &unpack_buffer);
        g.GetIntegerv(VIEWPORT, viewport);
        g.GetIntegerv(BLEND_SRC_RGB, &blend_src_rgb);
        g.GetIntegerv(BLEND_DST_RGB, &blend_dst_rgb);
        g.GetIntegerv(BLEND_SRC_ALPHA, &blend_src_alpha);
        g.GetIntegerv(BLEND_DST_ALPHA, &blend_dst_alpha);
        g.GetIntegerv(BLEND_EQUATION_RGB, &blend_eq_rgb);
        g.GetIntegerv(BLEND_EQUATION_ALPHA, &blend_eq_alpha);
        blend = g.IsEnabled(BLEND);
        cull = g.IsEnabled(CULL_FACE);
        depth = g.IsEnabled(DEPTH_TEST);
        stencil = g.IsEnabled(STENCIL_TEST);
        scissor = g.IsEnabled(SCISSOR_TEST);
    }

    void restore(const gl::Api& g) const {
        auto set = [&](GLenum cap, GLboolean on) { on ? g.Enable(cap) : g.Disable(cap); };
        g.UseProgram(GLuint(program));
        g.BindTexture(TEXTURE_2D, GLuint(texture));
        g.BindSampler(0, GLuint(sampler));
        g.ActiveTexture(GLenum(active_texture));
        g.BindVertexArray(GLuint(vao));
        g.BindBuffer(ARRAY_BUFFER, GLuint(array_buffer));
        g.BindBuffer(PIXEL_UNPACK_BUFFER, GLuint(unpack_buffer));
        g.BlendEquationSeparate(GLenum(blend_eq_rgb), GLenum(blend_eq_alpha));
        g.BlendFuncSeparate(
            GLenum(blend_src_rgb), GLenum(blend_dst_rgb), GLenum(blend_src_alpha), GLenum(blend_dst_alpha));
        set(BLEND, blend);
        set(CULL_FACE, cull);
        set(DEPTH_TEST, depth);
        set(STENCIL_TEST, stencil);
        set(SCISSOR_TEST, scissor);
        g.Viewport(viewport[0], viewport[1], viewport[2], viewport[3]);
    }
};

// Uploads `r` of the atlas into the bound texture, from client memory.
void upload(const gl::Api& g, const FontAtlas& atlas, Rect r) {
    GLint row = 0, skip_rows = 0, skip_pixels = 0, align = 0;
    g.GetIntegerv(UNPACK_ROW_LENGTH, &row);
    g.GetIntegerv(UNPACK_SKIP_ROWS, &skip_rows);
    g.GetIntegerv(UNPACK_SKIP_PIXELS, &skip_pixels);
    g.GetIntegerv(UNPACK_ALIGNMENT, &align);
    g.PixelStorei(UNPACK_ROW_LENGTH, FontAtlas::kSize);
    g.PixelStorei(UNPACK_SKIP_ROWS, 0);
    g.PixelStorei(UNPACK_SKIP_PIXELS, 0);
    g.PixelStorei(UNPACK_ALIGNMENT, 1);
    const auto* src = atlas.pixels().data() + std::size_t(r.y) * FontAtlas::kSize + std::size_t(r.x);
    g.TexSubImage2D(TEXTURE_2D, 0, r.x, r.y, r.w, r.h, RED, UNSIGNED_BYTE, src);
    g.PixelStorei(UNPACK_ROW_LENGTH, row);
    g.PixelStorei(UNPACK_SKIP_ROWS, skip_rows);
    g.PixelStorei(UNPACK_SKIP_PIXELS, skip_pixels);
    g.PixelStorei(UNPACK_ALIGNMENT, align);
}

} // namespace

Renderer::Renderer(const InitInfo& info, FontAtlas& atlas)
    : gl_(std::make_unique<Gl>()), atlas_(atlas), color_space_(info.color_space) {
    if (!info.get_proc_address) {
        fatal("kr::ui::opengl3: InitInfo::get_proc_address is null");
    }
    if (const char* missing = gl_->load(info.get_proc_address)) {
        fatal(std::string("kr::ui::opengl3: cannot load ") + missing);
    }
    const Gl& g = *gl_;
    const SavedState saved(g);

    std::string header = info.glsl_version ? info.glsl_version : "#version 330 core";
    header += '\n';
    if (header.find(" es") != std::string::npos) {
        header += "precision highp float;\n";
    }
    std::string error;
    const GLuint vs = compile(g, VERTEX_SHADER, header, kVertex, error);
    const GLuint fs = vs ? compile(g, FRAGMENT_SHADER, header, kFragment, error) : 0;
    if (!fs) {
        if (vs) {
            g.DeleteShader(vs);
        }
        saved.restore(g);
        fatal(error);
    }
    program_ = g.CreateProgram();
    g.AttachShader(program_, vs);
    g.AttachShader(program_, fs);
    g.LinkProgram(program_);
    g.DetachShader(program_, vs);
    g.DetachShader(program_, fs);
    g.DeleteShader(vs);
    g.DeleteShader(fs);
    GLint linked = 0;
    g.GetProgramiv(program_, LINK_STATUS, &linked);
    if (!linked) {
        GLint n = 0;
        g.GetProgramiv(program_, INFO_LOG_LENGTH, &n);
        std::string log(std::size_t(n > 0 ? n : 1), '\0');
        g.GetProgramInfoLog(program_, n, nullptr, log.data());
        g.DeleteProgram(program_);
        saved.restore(g);
        fatal("kr::ui::opengl3: program link failed: " + log);
    }
    u_viewport_ = g.GetUniformLocation(program_, "u_viewport");
    u_opaque_ = g.GetUniformLocation(program_, "u_opaque");
    u_tex_ = g.GetUniformLocation(program_, "u_tex");

    g.GenVertexArrays(1, &vao_);
    g.GenBuffers(1, &vbo_);
    g.GenBuffers(1, &ibo_);
    g.BindVertexArray(vao_);
    g.BindBuffer(ARRAY_BUFFER, vbo_);
    g.BindBuffer(ELEMENT_ARRAY_BUFFER, ibo_);
    const auto stride = GLsizei(sizeof(DrawVertex));
    g.EnableVertexAttribArray(0);
    g.VertexAttribPointer(0, 2, FLOAT, 0, stride, reinterpret_cast<const void*>(offsetof(DrawVertex, pos)));
    g.EnableVertexAttribArray(1);
    g.VertexAttribPointer(1, 2, FLOAT, 0, stride, reinterpret_cast<const void*>(offsetof(DrawVertex, uv)));
    g.EnableVertexAttribArray(2);
    g.VertexAttribPointer(2, 4, FLOAT, 0, stride, reinterpret_cast<const void*>(offsetof(DrawVertex, color)));

    g.GenTextures(1, &atlas_tex_);
    g.BindTexture(TEXTURE_2D, atlas_tex_);
    g.TexParameteri(TEXTURE_2D, TEXTURE_MIN_FILTER, GLint(NEAREST));
    g.TexParameteri(TEXTURE_2D, TEXTURE_MAG_FILTER, GLint(NEAREST));
    g.TexParameteri(TEXTURE_2D, TEXTURE_WRAP_S, GLint(CLAMP_TO_EDGE));
    g.TexParameteri(TEXTURE_2D, TEXTURE_WRAP_T, GLint(CLAMP_TO_EDGE));
    // Coverage in alpha, white in color: the shader is color * texture.
    g.TexParameteri(TEXTURE_2D, TEXTURE_SWIZZLE_R, GLint(ONE));
    g.TexParameteri(TEXTURE_2D, TEXTURE_SWIZZLE_G, GLint(ONE));
    g.TexParameteri(TEXTURE_2D, TEXTURE_SWIZZLE_B, GLint(ONE));
    g.TexParameteri(TEXTURE_2D, TEXTURE_SWIZZLE_A, GLint(RED));
    g.BindBuffer(PIXEL_UNPACK_BUFFER, 0);
    g.TexImage2D(
        TEXTURE_2D, 0, GLint(R8), FontAtlas::kSize, FontAtlas::kSize, 0, RED, UNSIGNED_BYTE, nullptr);
    upload(g, atlas_, {0, 0, FontAtlas::kSize, FontAtlas::kSize});
    atlas_.clear_dirty();
    saved.restore(g);
}

Renderer::~Renderer() {
    const Gl& g = *gl_;
    g.DeleteTextures(1, &atlas_tex_);
    g.DeleteBuffers(1, &vbo_);
    g.DeleteBuffers(1, &ibo_);
    g.DeleteVertexArrays(1, &vao_);
    g.DeleteProgram(program_);
}

void Renderer::update_atlas() {
    if (!atlas_.dirty()) {
        return;
    }
    const Gl& g = *gl_;
    GLint active = 0, bound = 0, unpack = 0;
    g.GetIntegerv(ACTIVE_TEXTURE, &active);
    g.ActiveTexture(TEXTURE0);
    g.GetIntegerv(TEXTURE_BINDING_2D, &bound);
    g.GetIntegerv(PIXEL_UNPACK_BUFFER_BINDING, &unpack);
    g.BindBuffer(PIXEL_UNPACK_BUFFER, 0);
    g.BindTexture(TEXTURE_2D, atlas_tex_);
    upload(g, atlas_, atlas_.dirty_rect());
    atlas_.clear_dirty();
    g.BindTexture(TEXTURE_2D, GLuint(bound));
    g.BindBuffer(PIXEL_UNPACK_BUFFER, GLuint(unpack));
    g.ActiveTexture(GLenum(active));
}

void Renderer::render(
    const Theme& theme, const CellMetrics& metrics, const DrawList& list, int width, int height) {
    data_.clear();
    TessellateOptions options;
    options.color_space = color_space_;
    tessellate(list, theme, metrics, atlas_, options, data_);
    update_atlas();
    render(data_, width, height);
}

void Renderer::render(const DrawData& data, int width, int height) {
    if (data.batches.empty() || width <= 0 || height <= 0) {
        return;
    }
    const Gl& g = *gl_;
    const SavedState saved(g);

    g.Enable(BLEND);
    g.BlendEquationSeparate(FUNC_ADD, FUNC_ADD);
    g.BlendFuncSeparate(SRC_ALPHA, ONE_MINUS_SRC_ALPHA, ONE, ONE_MINUS_SRC_ALPHA);
    g.Disable(CULL_FACE);
    g.Disable(DEPTH_TEST);
    g.Disable(STENCIL_TEST);
    g.Disable(SCISSOR_TEST); // text is clipped on the CPU
    g.Viewport(0, 0, width, height);
    g.UseProgram(program_);
    g.Uniform2f(u_viewport_, float(width), float(height));
    g.Uniform1i(u_tex_, 0);
    g.BindSampler(0, 0);
    g.BindVertexArray(vao_);
    g.BindBuffer(ARRAY_BUFFER, vbo_);
    g.BufferData(ARRAY_BUFFER,
                 GLsizeiptr(data.vertices.size() * sizeof(DrawVertex)),
                 data.vertices.data(),
                 STREAM_DRAW);
    g.BufferData(ELEMENT_ARRAY_BUFFER,
                 GLsizeiptr(data.indices.size() * sizeof(DrawIndex)),
                 data.indices.data(),
                 STREAM_DRAW);

    GLuint bound = 0;
    int opaque = -1;
    for (const DrawBatch& b : data.batches) {
        const GLuint tex = b.texture == kFontAtlasTexture ? atlas_tex_ : GLuint(b.texture);
        if (tex != bound) {
            g.BindTexture(TEXTURE_2D, tex);
            bound = tex;
        }
        if (opaque != int(b.opaque)) {
            opaque = int(b.opaque);
            g.Uniform1i(u_opaque_, opaque);
        }
        g.DrawElements(TRIANGLES,
                       GLsizei(b.index_count),
                       UNSIGNED_INT,
                       reinterpret_cast<const void*>(std::size_t(b.index_offset) * sizeof(DrawIndex)));
    }
    saved.restore(g);
}

} // namespace kr::ui::opengl3
