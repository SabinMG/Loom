// Loom SDL3 host: the shared demo (examples/common) drawn with SDL_Renderer.
//
//   loom_sdl3_host [--scale S] [--light] [--capture out.png] [--frames N]
//
// --capture renders N frames (default 5), saves a PNG of the last one and exits.
// The same demo runs on loom_opengl_host and loom_vulkan_host, for comparing backends.

#include <SDL3/SDL.h>

#include <cstdio>
#include <filesystem>
#include <string>

#include "Demo.hpp"
#include "Sdl3Platform.hpp"
#include "Sdl3Renderer.hpp"

int main(int argc, char** argv) {
    demo::Options opt;
    for (int i = 1; i < argc; ++i)
        if (!demo::parseCommonArg(opt, i, argc, argv)) std::fprintf(stderr, "unknown argument: %s\n", argv[i]);

    if (!SDL_Init(SDL_INIT_VIDEO)) {
        std::fprintf(stderr, "SDL_Init failed: %s\n", SDL_GetError());
        return 1;
    }
    SDL_Window* window = SDL_CreateWindow("Loom - SDL3 host", 1280, 800, SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY);
    SDL_Renderer* sdlRenderer = window ? SDL_CreateRenderer(window, nullptr) : nullptr;
    if (!sdlRenderer) {
        std::fprintf(stderr, "window/renderer creation failed: %s\n", SDL_GetError());
        return 1;
    }
    SDL_SetRenderVSync(sdlRenderer, 1);

    loom::sdl3::Platform platform(window);
    loom::sdl3::Renderer renderer(sdlRenderer);

    loom::FontAtlas atlas;
    atlas.setScale(opt.scale > 0.0f ? opt.scale : platform.displayScale());
    const std::filesystem::path fontPath = std::filesystem::path(SDL_GetBasePath()) / "fonts" / "Inter-Regular.ttf";
    loom::Font* font = atlas.addFontFromFile(fontPath, 15.0f);
    if (!font) {
        std::fprintf(stderr, "%s\n", atlas.lastError().c_str());
        return 1;
    }
    loom::Context ctx(atlas, *font);
    ctx.setScale(atlas.scale());
    platform.installClipboard(ctx);

    demo::State state;
    demo::setup(ctx, state, opt);

    // The demo's image, as an SDL_Texture passed through as a TextureId.
    const std::vector<std::uint32_t> pixels = demo::gradientImage();
    SDL_Texture* gradient = SDL_CreateTexture(sdlRenderer, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC, demo::kImageSize, demo::kImageSize);
    SDL_UpdateTexture(gradient, nullptr, pixels.data(), demo::kImageSize * 4);

    const std::string device = SDL_GetRendererName(sdlRenderer) ? std::string("SDL driver: ") + SDL_GetRendererName(sdlRenderer) : std::string();
    demo::HostInfo host{.backend = "SDL_Renderer", .device = device, .image = loom::sdl3::Renderer::textureId(gradient)};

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

        const loom::Color bg = demo::clearColor(state);
        SDL_SetRenderDrawColor(sdlRenderer, bg.r, bg.g, bg.b, 255);
        SDL_RenderClear(sdlRenderer);
        renderer.render(draw);
        host.drawCalls = static_cast<std::uint32_t>(renderer.lastDrawCalls());
        host.vertices = draw.totalVertices();

        if (opt.capture && ++frame >= opt.frames) {
            if (SDL_Surface* shot = SDL_RenderReadPixels(sdlRenderer, nullptr)) {
                if (!SDL_SavePNG(shot, opt.capture)) std::fprintf(stderr, "SDL_SavePNG failed: %s\n", SDL_GetError());
                SDL_DestroySurface(shot);
            }
            running = false;
        }
        SDL_RenderPresent(sdlRenderer);
        demo::applySettings(ctx, state, platform.input().mouseDown[0]);
    }

    SDL_DestroyTexture(gradient);
    SDL_DestroyRenderer(sdlRenderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 0;
}
