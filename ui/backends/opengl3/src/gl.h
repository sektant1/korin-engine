// The few OpenGL 3.3 core / OpenGL ES 3.0 entry points and enums the renderer uses,
// loaded through the host's get_proc_address. No system GL header or library needed.
#pragma once

#include <cstddef>

#if defined(_WIN32) && !defined(__CYGWIN__)
#define KR_UI_GL_APIENTRY __stdcall
#else
#define KR_UI_GL_APIENTRY
#endif

namespace kr::ui::opengl3::gl {

// Mirrors the OpenGL API: its type, constant and function names, as the GL headers spell them
// (the loader builds "gl" #name from the function list).
// NOLINTBEGIN(readability-identifier-naming)

using GLenum = unsigned int;
using GLuint = unsigned int;
using GLint = int;
using GLsizei = int;
using GLboolean = unsigned char;
using GLfloat = float;
using GLchar = char;
using GLsizeiptr = std::ptrdiff_t;
using GLintptr = std::ptrdiff_t;

inline constexpr GLenum ZERO = 0, ONE = 1;
inline constexpr GLenum TRIANGLES = 0x0004;
inline constexpr GLenum SRC_ALPHA = 0x0302, ONE_MINUS_SRC_ALPHA = 0x0303;
inline constexpr GLenum CULL_FACE = 0x0B44, DEPTH_TEST = 0x0B71, STENCIL_TEST = 0x0B90;
inline constexpr GLenum VIEWPORT = 0x0BA2, BLEND = 0x0BE2, SCISSOR_TEST = 0x0C11;
inline constexpr GLenum UNPACK_ROW_LENGTH = 0x0CF2, UNPACK_SKIP_ROWS = 0x0CF3;
inline constexpr GLenum UNPACK_SKIP_PIXELS = 0x0CF4, UNPACK_ALIGNMENT = 0x0CF5;
inline constexpr GLenum TEXTURE_2D = 0x0DE1;
inline constexpr GLenum UNSIGNED_BYTE = 0x1401, UNSIGNED_INT = 0x1405, FLOAT = 0x1406;
inline constexpr GLenum RED = 0x1903;
inline constexpr GLenum NEAREST = 0x2600;
inline constexpr GLenum TEXTURE_MAG_FILTER = 0x2800, TEXTURE_MIN_FILTER = 0x2801;
inline constexpr GLenum TEXTURE_WRAP_S = 0x2802, TEXTURE_WRAP_T = 0x2803;
inline constexpr GLenum FUNC_ADD = 0x8006, BLEND_EQUATION_RGB = 0x8009;
inline constexpr GLenum TEXTURE_BINDING_2D = 0x8069;
inline constexpr GLenum BLEND_DST_RGB = 0x80C8, BLEND_SRC_RGB = 0x80C9;
inline constexpr GLenum BLEND_DST_ALPHA = 0x80CA, BLEND_SRC_ALPHA = 0x80CB;
inline constexpr GLenum CLAMP_TO_EDGE = 0x812F;
inline constexpr GLenum R8 = 0x8229;
inline constexpr GLenum TEXTURE0 = 0x84C0, ACTIVE_TEXTURE = 0x84E0;
inline constexpr GLenum VERTEX_ARRAY_BINDING = 0x85B5;
inline constexpr GLenum BLEND_EQUATION_ALPHA = 0x883D;
inline constexpr GLenum ARRAY_BUFFER = 0x8892, ELEMENT_ARRAY_BUFFER = 0x8893;
inline constexpr GLenum ARRAY_BUFFER_BINDING = 0x8894;
inline constexpr GLenum STREAM_DRAW = 0x88E0;
inline constexpr GLenum PIXEL_UNPACK_BUFFER = 0x88EC, PIXEL_UNPACK_BUFFER_BINDING = 0x88EF;
inline constexpr GLenum SAMPLER_BINDING = 0x8919;
inline constexpr GLenum FRAGMENT_SHADER = 0x8B30, VERTEX_SHADER = 0x8B31;
inline constexpr GLenum COMPILE_STATUS = 0x8B81, LINK_STATUS = 0x8B82;
inline constexpr GLenum INFO_LOG_LENGTH = 0x8B84, CURRENT_PROGRAM = 0x8B8D;
inline constexpr GLenum TEXTURE_SWIZZLE_R = 0x8E42, TEXTURE_SWIZZLE_G = 0x8E43;
inline constexpr GLenum TEXTURE_SWIZZLE_B = 0x8E44, TEXTURE_SWIZZLE_A = 0x8E45;

#define KR_UI_GL_FUNCTIONS(X)                                                                                \
    X(void, Enable, (GLenum))                                                                                \
    X(void, Disable, (GLenum))                                                                               \
    X(GLboolean, IsEnabled, (GLenum))                                                                        \
    X(void, GetIntegerv, (GLenum, GLint*))                                                                   \
    X(void, Viewport, (GLint, GLint, GLsizei, GLsizei))                                                      \
    X(void, BlendEquationSeparate, (GLenum, GLenum))                                                         \
    X(void, BlendFuncSeparate, (GLenum, GLenum, GLenum, GLenum))                                             \
    X(void, PixelStorei, (GLenum, GLint))                                                                    \
    X(void, GenTextures, (GLsizei, GLuint*))                                                                 \
    X(void, DeleteTextures, (GLsizei, const GLuint*))                                                        \
    X(void, BindTexture, (GLenum, GLuint))                                                                   \
    X(void, ActiveTexture, (GLenum))                                                                         \
    X(void, TexParameteri, (GLenum, GLenum, GLint))                                                          \
    X(void, TexImage2D, (GLenum, GLint, GLint, GLsizei, GLsizei, GLint, GLenum, GLenum, const void*))        \
    X(void, TexSubImage2D, (GLenum, GLint, GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, const void*))     \
    X(void, BindSampler, (GLuint, GLuint))                                                                   \
    X(GLuint, CreateShader, (GLenum))                                                                        \
    X(void, ShaderSource, (GLuint, GLsizei, const GLchar* const*, const GLint*))                             \
    X(void, CompileShader, (GLuint))                                                                         \
    X(void, GetShaderiv, (GLuint, GLenum, GLint*))                                                           \
    X(void, GetShaderInfoLog, (GLuint, GLsizei, GLsizei*, GLchar*))                                          \
    X(void, DeleteShader, (GLuint))                                                                          \
    X(GLuint, CreateProgram, ())                                                                             \
    X(void, AttachShader, (GLuint, GLuint))                                                                  \
    X(void, DetachShader, (GLuint, GLuint))                                                                  \
    X(void, LinkProgram, (GLuint))                                                                           \
    X(void, GetProgramiv, (GLuint, GLenum, GLint*))                                                          \
    X(void, GetProgramInfoLog, (GLuint, GLsizei, GLsizei*, GLchar*))                                         \
    X(void, DeleteProgram, (GLuint))                                                                         \
    X(void, UseProgram, (GLuint))                                                                            \
    X(GLint, GetUniformLocation, (GLuint, const GLchar*))                                                    \
    X(void, Uniform1i, (GLint, GLint))                                                                       \
    X(void, Uniform2f, (GLint, GLfloat, GLfloat))                                                            \
    X(void, GenVertexArrays, (GLsizei, GLuint*))                                                             \
    X(void, BindVertexArray, (GLuint))                                                                       \
    X(void, DeleteVertexArrays, (GLsizei, const GLuint*))                                                    \
    X(void, GenBuffers, (GLsizei, GLuint*))                                                                  \
    X(void, BindBuffer, (GLenum, GLuint))                                                                    \
    X(void, BufferData, (GLenum, GLsizeiptr, const void*, GLenum))                                           \
    X(void, DeleteBuffers, (GLsizei, const GLuint*))                                                         \
    X(void, VertexAttribPointer, (GLuint, GLint, GLenum, GLboolean, GLsizei, const void*))                   \
    X(void, EnableVertexAttribArray, (GLuint))                                                               \
    X(void, DrawElements, (GLenum, GLsizei, GLenum, const void*))

struct Api {
#define KR_UI_GL_DECLARE(ret, name, args) ret(KR_UI_GL_APIENTRY* name) args = nullptr;
    KR_UI_GL_FUNCTIONS(KR_UI_GL_DECLARE)
#undef KR_UI_GL_DECLARE

    // Returns the first entry point it could not resolve, or nullptr when all loaded.
    template <class GetProc>
    const char* load(GetProc get) {
#define KR_UI_GL_LOAD(ret, name, args)                                                                       \
    name = reinterpret_cast<decltype(name)>(get("gl" #name));                                                \
    if (!name)                                                                                               \
        return "gl" #name;
        KR_UI_GL_FUNCTIONS(KR_UI_GL_LOAD)
#undef KR_UI_GL_LOAD
        return nullptr;
    }
};

// NOLINTEND(readability-identifier-naming)

} // namespace kr::ui::opengl3::gl
