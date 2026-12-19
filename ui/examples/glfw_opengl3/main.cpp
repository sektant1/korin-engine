// A host engine on GLFW + OpenGL 3.3: no SDL, no Vulkan, no GL headers or library.
// The engine owns the window, the context and the game's render target; Korin UI
// routes input (kr::ui::glfw) and draws the editor (kr::ui::opengl3).
//
//   glfw_opengl3 [--frames N] [--screenshot out.ppm]
//
// --frames: quit after N frames (smoke test). --screenshot: write the last frame.
#include "korin/ui/editor.h"
#include "korin/ui/glfw/input_router.h"
#include "korin/ui/opengl3/renderer.h"

#define GLFW_INCLUDE_NONE // NOLINT(readability-identifier-naming): third-party switch
#include <GLFW/glfw3.h>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

namespace {

void* glProc(const char* name) {
    return reinterpret_cast<void*>(glfwGetProcAddress(name));
}

// The few GL calls the "engine" itself makes: clear, a game texture, a screenshot.
struct EngineGl {
    using Clear = void (*)(unsigned);
    using ClearColor = void (*)(float, float, float, float);
    using GenTextures = void (*)(int, unsigned*);
    using BindTexture = void (*)(unsigned, unsigned);
    using TexParameteri = void (*)(unsigned, unsigned, int);
    using TexImage2D = void (*)(unsigned, int, int, int, int, int, unsigned, unsigned, const void*);
    using ReadPixels = void (*)(int, int, int, int, unsigned, unsigned, void*);
    using Viewport = void (*)(int, int, int, int);
    Clear clear = reinterpret_cast<Clear>(glProc("glClear"));
    ClearColor clearColor = reinterpret_cast<ClearColor>(glProc("glClearColor"));
    GenTextures genTextures = reinterpret_cast<GenTextures>(glProc("glGenTextures"));
    BindTexture bindTexture = reinterpret_cast<BindTexture>(glProc("glBindTexture"));
    TexParameteri texParameteri = reinterpret_cast<TexParameteri>(glProc("glTexParameteri"));
    TexImage2D texImage = reinterpret_cast<TexImage2D>(glProc("glTexImage2D"));
    ReadPixels readPixels = reinterpret_cast<ReadPixels>(glProc("glReadPixels"));
    Viewport viewport = reinterpret_cast<Viewport>(glProc("glViewport"));
};

constexpr unsigned kColorBufferBit = 0x4000, kTexture2D = 0x0DE1, kRgba = 0x1908, kRgba8 = 0x8058,
                   kUnsignedByte = 0x1401, kNearest = 0x2600, kMinFilter = 0x2801, kMagFilter = 0x2800;

// Stands in for the game's render target: a checkerboard.
unsigned makeGameTexture(const EngineGl& gl, int w, int h) {
    std::vector<unsigned char> px(std::size_t(w) * h * 4);
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            const bool on = ((x / 32) + (y / 32)) % 2;
            unsigned char* p = &px[(std::size_t(y) * w + x) * 4];
            p[0] = on ? 0x3A : 0x22;
            p[1] = on ? 0x5A : 0x2E;
            p[2] = on ? 0x7A : 0x3A;
            p[3] = 255;
        }
    }
    unsigned tex = 0;
    gl.genTextures(1, &tex);
    gl.bindTexture(kTexture2D, tex);
    gl.texParameteri(kTexture2D, kMinFilter, int(kNearest));
    gl.texParameteri(kTexture2D, kMagFilter, int(kNearest));
    gl.texImage(kTexture2D, 0, int(kRgba8), w, h, 0, kRgba, kUnsignedByte, px.data());
    gl.bindTexture(kTexture2D, 0);
    return tex;
}

std::int64_t nowMs() {
    using namespace std::chrono;
    return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
}

struct Host {
    kr::ui::Editor* editor = nullptr;
    kr::ui::glfw::InputRouter* input = nullptr;
    int gameKeys = 0; // keys the editor handed to the game
};

void run(GLFWwindow* window, const EngineGl& gl, int frames, const char* screenshot);

} // namespace

int main(int argc, char** argv) {
    int frames = -1;
    const char* screenshot = nullptr;
    for (int i = 1; i < argc; ++i) {
        if (!std::strcmp(argv[i], "--frames") && i + 1 < argc) {
            frames = std::atoi(argv[++i]);
        } else if (!std::strcmp(argv[i], "--screenshot") && i + 1 < argc) {
            screenshot = argv[++i];
        }
    }

    if (!glfwInit()) {
        return 2;
    }
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GLFW_TRUE);
    GLFWwindow* window = glfwCreateWindow(1280, 760, "korin ui on GLFW + OpenGL", nullptr, nullptr);
    if (!window) {
        glfwTerminate();
        return 2;
    }
    glfwMakeContextCurrent(window);
    glfwSwapInterval(1);
    const EngineGl gl;
    // Everything holding GL objects dies here, while the context still exists.
    run(window, gl, frames, screenshot);
    glfwDestroyWindow(window);
    glfwTerminate();
    return 0;
}

namespace {

void run(GLFWwindow* window, const EngineGl& gl, int frames, const char* screenshot) {
    using namespace kr::ui;
    Editor editor({.name = "glfw-opengl3"}, {}, glfw::integerScale(window));
    std::uint64_t selected = 1;
    EditorConfig config;
    config.scene = {[] { return std::vector<SceneNode>{{1, "Player", {}, {}}, {2, "Camera", {}, {}}}; },
                    [&] { return selected; },
                    [&](std::uint64_t id) { selected = id; }};
    config.layout.tabs = {"hierarchy", "explorer"};
    config.layout.initial = "hierarchy";
    config.layout.pages = {{"Game", "game", {}}};
    config.actions = {{.name = "BuildGame",
                       .label = "Build game",
                       .menu = "Build",
                       .keys = "<F5>",
                       .run = [](const CommandArgs&) { return CommandResult{true, "build: ok"}; }}};
    config.initialWorkspace = "Game";

    // The renderer: the context's own loader, sRGB tokens passed through (default
    // framebuffer without GL_FRAMEBUFFER_SRGB).
    opengl3::Renderer ui({.getProcAddress = glProc}, editor.atlas());
    const unsigned gameTex = makeGameTexture(gl, 640, 360);
    editor.setGameTexture(opengl3::textureId(gameTex), 640, 360);
    // After the game texture: the initial workspace shows it.
    if (const auto started = editor.start(config); !started.ok) {
        std::fprintf(stderr, "start: %s\n", started.message.c_str());
    }

    glfw::InputRouter input(editor, window);
    editor.setClipboard(glfw::clipboard(window));
    Host host{&editor, &input};
    glfwSetWindowUserPointer(window, &host);
    glfwSetKeyCallback(window, [](GLFWwindow* w, int key, int sc, int action, int mods) {
        auto* h = static_cast<Host*>(glfwGetWindowUserPointer(w));
        if (h->input->key(key, sc, action, mods, nowMs()) == InputTarget::Game) {
            ++h->gameKeys;
        }
    });
    glfwSetCharCallback(window, [](GLFWwindow* w, unsigned cp) {
        auto* h = static_cast<Host*>(glfwGetWindowUserPointer(w));
        if (h->input->character(cp, nowMs()) == InputTarget::Game) {
            ++h->gameKeys;
        }
    });
    glfwSetCursorPosCallback(window, [](GLFWwindow* w, double x, double y) {
        static_cast<Host*>(glfwGetWindowUserPointer(w))->input->cursor(x, y, nowMs());
    });
    glfwSetMouseButtonCallback(window, [](GLFWwindow* w, int b, int action, int mods) {
        static_cast<Host*>(glfwGetWindowUserPointer(w))->input->button(b, action, mods, nowMs());
    });
    glfwSetScrollCallback(window, [](GLFWwindow* w, double dx, double dy) {
        static_cast<Host*>(glfwGetWindowUserPointer(w))->input->scroll(dx, dy, nowMs());
    });
    glfwSetWindowFocusCallback(window, [](GLFWwindow* w, int focused) {
        static_cast<Host*>(glfwGetWindowUserPointer(w))->input->focus(focused != 0);
    });
    glfwSetWindowContentScaleCallback(window, [](GLFWwindow* w, float, float) {
        auto* h = static_cast<Host*>(glfwGetWindowUserPointer(w));
        h->editor->setScale(glfw::integerScale(w));
    });

    float desk[3];
    tokenColor(editor.theme(), Token::Desk, ui.colorSpace(), desk);
    int w = 0, h = 0;
    for (int frame = 0; !glfwWindowShouldClose(window) && !editor.quit(); ++frame) {
        if (frames >= 0 && frame >= frames) {
            break;
        }
        glfwPollEvents();
        glfwGetFramebufferSize(window, &w, &h);
        if (w == 0 || h == 0) {
            continue; // minimized
        }
        gl.viewport(0, 0, w, h);
        gl.clearColor(desk[0], desk[1], desk[2], 1.0f);
        gl.clear(kColorBufferBit);
        // ... the engine renders its game texture here ...
        const auto& uiFrame = editor.draw(w, h, nowMs());
        ui.render(editor.theme(), editor.metrics(), uiFrame.windows, w, h);
        ui.render(editor.theme(), editor.metrics(), uiFrame.overlays, w, h);
        if (screenshot && frames >= 0 && frame == frames - 1) {
            std::vector<unsigned char> px(std::size_t(w) * h * 4);
            gl.readPixels(0, 0, w, h, kRgba, kUnsignedByte, px.data());
            if (FILE* f = std::fopen(screenshot, "wb")) {
                std::fprintf(f, "P6\n%d %d\n255\n", w, h);
                for (int y = h - 1; y >= 0; --y) {
                    for (int x = 0; x < w; ++x) {
                        std::fwrite(&px[(std::size_t(y) * w + x) * 4], 1, 3, f);
                    }
                }
                std::fclose(f);
            }
        }
        glfwSwapBuffers(window);
    }
    std::printf("%d keys went to the game\n", host.gameKeys);
}

} // namespace
