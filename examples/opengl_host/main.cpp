// Loom OpenGL host: the shared demo (examples/common) drawn with Loom::opengl.
//
//   loom_opengl_host [--scale S] [--light] [--gles] [--capture out.png] [--frames N]
//
// The app owns the window and GL context (SDL3, OpenGL 3.3 core or ES 3.0 with --gles). The
// backend loads its GL functions through SDL_GL_GetProcAddress and draws into the bound
// framebuffer. The same demo runs on loom_sdl3_host and loom_vulkan_host.

#include <SDL3/SDL.h>

#include <algorithm>
#include <cstdio>
#include <exception>
#include <filesystem>
#include <stdexcept>
#include <string>
#include <vector>

#include "Demo.hpp"
#include "Sdl3Platform.hpp"
#include "loom/opengl/Renderer.hpp"

namespace {

// The few GL calls the app itself makes (clear, viewport, screenshot), loaded through SDL so
// nothing links libGL. The UI backend loads its own functions the same way.
using GLenumT = unsigned int;
struct AppGl {
    void (*ClearColor)(float, float, float, float) = nullptr;
    void (*Clear)(unsigned int) = nullptr;
    void (*Viewport)(int, int, int, int) = nullptr;
    void (*PixelStorei)(GLenumT, int) = nullptr;
    void (*ReadPixels)(int, int, int, int, GLenumT, GLenumT, void*) = nullptr;
    const unsigned char* (*GetString)(GLenumT) = nullptr;

    bool load() {
        ClearColor = reinterpret_cast<decltype(ClearColor)>(SDL_GL_GetProcAddress("glClearColor"));
        Clear = reinterpret_cast<decltype(Clear)>(SDL_GL_GetProcAddress("glClear"));
        Viewport = reinterpret_cast<decltype(Viewport)>(SDL_GL_GetProcAddress("glViewport"));
        PixelStorei = reinterpret_cast<decltype(PixelStorei)>(SDL_GL_GetProcAddress("glPixelStorei"));
        ReadPixels = reinterpret_cast<decltype(ReadPixels)>(SDL_GL_GetProcAddress("glReadPixels"));
        GetString = reinterpret_cast<decltype(GetString)>(SDL_GL_GetProcAddress("glGetString"));
        return ClearColor && Clear && Viewport && PixelStorei && ReadPixels && GetString;
    }
};
constexpr GLenumT kColorBufferBit = 0x4000, kRgba = 0x1908, kUnsignedByte = 0x1401, kPackAlignment = 0x0D05;
constexpr GLenumT kRendererName = 0x1F01, kVersion = 0x1F02;

/// Saves the back buffer as PNG (GL rows are bottom-up, so flip).
bool saveScreenshot(const AppGl& gl, int w, int h, const char* path) {
    std::vector<unsigned char> px(static_cast<std::size_t>(w) * static_cast<std::size_t>(h) * 4);
    gl.PixelStorei(kPackAlignment, 1);
    gl.ReadPixels(0, 0, w, h, kRgba, kUnsignedByte, px.data());
    const std::size_t row = static_cast<std::size_t>(w) * 4;
    for (int y = 0; y < h / 2; ++y)
        std::swap_ranges(px.begin() + static_cast<std::ptrdiff_t>(static_cast<std::size_t>(y) * row),
                         px.begin() + static_cast<std::ptrdiff_t>(static_cast<std::size_t>(y + 1) * row),
                         px.begin() + static_cast<std::ptrdiff_t>(static_cast<std::size_t>(h - 1 - y) * row));
    SDL_Surface* s = SDL_CreateSurfaceFrom(w, h, SDL_PIXELFORMAT_RGBA32, px.data(), static_cast<int>(row));
    const bool ok = s && SDL_SavePNG(s, path);
    if (!ok) std::fprintf(stderr, "screenshot failed: %s\n", SDL_GetError());
    SDL_DestroySurface(s);
    return ok;
}

std::string glString(const AppGl& gl, GLenumT name) {
    const auto* s = reinterpret_cast<const char*>(gl.GetString(name));
    return s ? s : "";
}

} // namespace

int main(int argc, char** argv) {
    demo::Options opt;
    bool gles = false;
    for (int i = 1; i < argc; ++i) {
        if (std::string(argv[i]) == "--gles") gles = true;
        else if (!demo::parseCommonArg(opt, i, argc, argv)) std::fprintf(stderr, "unknown argument: %s\n", argv[i]);
    }

    if (!SDL_Init(SDL_INIT_VIDEO)) {
        std::fprintf(stderr, "SDL_Init failed: %s\n", SDL_GetError());
        return 1;
    }
    // OpenGL 3.3 core, or OpenGL ES 3.0 with --gles. The backend detects which one it got.
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, gles ? SDL_GL_CONTEXT_PROFILE_ES : SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, gles ? 0 : 3);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    SDL_Window* window =
        SDL_CreateWindow("Loom - OpenGL host", 1280, 800, SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY);
    SDL_GLContext glContext = window ? SDL_GL_CreateContext(window) : nullptr;
    AppGl gl;
    if (!glContext || !gl.load()) {
        std::fprintf(stderr, "window/GL context creation failed: %s\n", SDL_GetError());
        return 1;
    }
    SDL_GL_MakeCurrent(window, glContext);
    SDL_GL_SetSwapInterval(1);
    const std::string version = glString(gl, kVersion), device = glString(gl, kRendererName);
    std::printf("GL: %s (%s)\n", version.c_str(), device.c_str());

    int status = 0;
    try { // the renderer is destroyed at the end of this scope, while the context is current
        loom::sdl3::Platform platform(window);
        loom::opengl::Renderer renderer({.loader = SDL_GL_GetProcAddress});

        loom::FontAtlas atlas;
        atlas.setScale(opt.scale > 0.0f ? opt.scale : platform.displayScale());
        const std::filesystem::path fontPath = std::filesystem::path(SDL_GetBasePath()) / "fonts" / "Inter-Regular.ttf";
        loom::Font* font = atlas.addFontFromFile(fontPath, 15.0f);
        if (!font) throw std::runtime_error(atlas.lastError());
        loom::Context ctx(atlas, *font);
        ctx.setScale(atlas.scale());
        platform.installClipboard(ctx);

        demo::State state;
        demo::setup(ctx, state, opt);
        const std::vector<std::uint32_t> pixels = demo::gradientImage();
        demo::HostInfo host{.backend = renderer.isGles() ? "OpenGL ES" : "OpenGL",
                            .device = device,
                            .image = renderer.createTexture(pixels.data(), demo::kImageSize, demo::kImageSize)};

        bool running = true;
        int frame = 0;
        while (running) {
            SDL_Event e;
            while (SDL_PollEvent(&e)) {
                if (e.type == SDL_EVENT_QUIT || e.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) running = false;
                platform.processEvent(e);
            }
            platform.newFrame();
            ctx.beginFrame(platform.input(), platform.displaySize());
            demo::build(ctx, state, host);
            const loom::DrawData& draw = ctx.endFrame();
            platform.input().clearFrameEvents();
            platform.applyOutput(ctx.output());

            int w = 0, h = 0;
            SDL_GetWindowSizeInPixels(window, &w, &h);
            const loom::Color bg = demo::clearColor(state);
            gl.Viewport(0, 0, w, h);
            gl.ClearColor(static_cast<float>(bg.r) / 255.0f, static_cast<float>(bg.g) / 255.0f, static_cast<float>(bg.b) / 255.0f, 1.0f);
            gl.Clear(kColorBufferBit);
            renderer.render(draw);
            host.drawCalls = renderer.lastDrawCalls();
            host.vertices = draw.totalVertices();

            if (opt.capture && ++frame >= opt.frames) {
                saveScreenshot(gl, w, h, opt.capture);
                running = false;
            }
            SDL_GL_SwapWindow(window);
            demo::applySettings(ctx, state, platform.input().mouseDown[0]);
        }
    } catch (const std::exception& ex) {
        std::fprintf(stderr, "error: %s\n", ex.what());
        status = 1;
    }
    SDL_GL_DestroyContext(glContext);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return status;
}
