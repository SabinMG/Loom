// Loom Vulkan host: the shared demo (examples/common) drawn with Loom::vulkan.
//
//   loom_vulkan_host [--scale S] [--light] [--gpu cpu] [--validation|--no-validation]
//                    [--capture out.png] [--frames N]
//
// The application owns all Vulkan setup (VulkanContext: instance, device, swapchain, frames in
// flight); the backend only records into the command buffer it is given each frame.
// Validation is on by default in Debug builds. The same demo runs on loom_sdl3_host and
// loom_opengl_host.

#include <SDL3/SDL.h>

#include <cstdio>
#include <exception>
#include <filesystem>
#include <stdexcept>
#include <string>
#include <vector>

#include "Demo.hpp"
#include "Sdl3Platform.hpp"
#include "VulkanContext.hpp"
#include "loom/vulkan/Renderer.hpp"

int main(int argc, char** argv) {
    demo::Options opt;
    bool preferCpu = false;
#ifndef NDEBUG
    bool validation = true;
#else
    bool validation = false;
#endif
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        if (a == "--gpu" && i + 1 < argc) preferCpu = std::string(argv[++i]) == "cpu";
        else if (a == "--validation") validation = true;
        else if (a == "--no-validation") validation = false;
        else if (!demo::parseCommonArg(opt, i, argc, argv)) std::fprintf(stderr, "unknown argument: %s\n", a.c_str());
    }

    if (!SDL_Init(SDL_INIT_VIDEO)) {
        std::fprintf(stderr, "SDL_Init failed: %s\n", SDL_GetError());
        return 1;
    }
    SDL_Window* window =
        SDL_CreateWindow("Loom - Vulkan host", 1280, 800, SDL_WINDOW_VULKAN | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY);
    if (!window) {
        std::fprintf(stderr, "SDL_CreateWindow failed: %s\n", SDL_GetError());
        return 1;
    }

    int status = 0;
    std::uint32_t validationErrors = 0;
    {
        VulkanContext vk;
        std::string error;
        if (!vk.init(window, {.validation = validation, .preferCpu = preferCpu}, error)) {
            std::fprintf(stderr, "Vulkan init failed: %s\n", error.c_str());
            status = 1;
        } else {
            std::printf("Vulkan device: %s (validation %s)\n", vk.deviceName().c_str(), validation ? "on" : "off");
            try {
                loom::sdl3::Platform platform(window);
                loom::FontAtlas atlas;
                atlas.setScale(opt.scale > 0.0f ? opt.scale : platform.displayScale());
                const std::filesystem::path fontPath = std::filesystem::path(SDL_GetBasePath()) / "fonts" / "Inter-Regular.ttf";
                loom::Font* font = atlas.addFontFromFile(fontPath, 15.0f);
                if (!font) throw std::runtime_error(atlas.lastError());
                loom::Context ctx(atlas, *font);
                ctx.setScale(atlas.scale());
                platform.installClipboard(ctx);

                // The backend: the app hands over its device, queue and render-target format.
                loom::vulkan::Renderer renderer({
                    .physicalDevice = vk.physicalDevice(),
                    .device = vk.device(),
                    .queue = vk.queue(),
                    .queueFamily = vk.queueFamily(),
                    .colorFormat = vk.colorFormat(),
                    .framesInFlight = VulkanContext::kFramesInFlight,
                });

                demo::State state;
                demo::setup(ctx, state, opt);
                const std::vector<std::uint32_t> pixels = demo::gradientImage();
                demo::HostInfo host{.backend = "Vulkan",
                                    .device = vk.deviceName(),
                                    .image = renderer.createTexture(pixels.data(), demo::kImageSize, demo::kImageSize)};

                bool running = true;
                int frame = 0;
                while (running) {
                    SDL_Event e;
                    while (SDL_PollEvent(&e)) {
                        if (e.type == SDL_EVENT_QUIT || e.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) running = false;
                        if (e.type == SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED) vk.requestResize();
                        platform.processEvent(e);
                    }
                    VkCommandBuffer cmd = vk.beginFrame();
                    if (!cmd) { // minimised or swapchain rebuilt: skip this frame
                        SDL_Delay(10);
                        continue;
                    }
                    platform.newFrame();
                    const VkExtent2D extent = vk.extent();
                    ctx.beginFrame(platform.input(), {static_cast<float>(extent.width), static_cast<float>(extent.height)});
                    demo::build(ctx, state, host);
                    const loom::DrawData& draw = ctx.endFrame();
                    platform.input().clearFrameEvents();
                    platform.applyOutput(ctx.output());

                    const std::uint32_t slot = vk.frameIndex();
                    renderer.prepare(cmd, slot, draw); // uploads: outside the rendering pass
                    // The swapchain is *_UNORM, so the sRGB-encoded clear colour is written as is.
                    const loom::Color bg = demo::clearColor(state);
                    const float clear[4] = {static_cast<float>(bg.r) / 255.0f, static_cast<float>(bg.g) / 255.0f,
                                            static_cast<float>(bg.b) / 255.0f, 1.0f};
                    vk.beginRendering(cmd, clear);
                    renderer.render(cmd, slot, draw);
                    const bool captureNow = opt.capture && ++frame >= opt.frames;
                    if (captureNow) vk.armCapture();
                    vk.endRendering(cmd);
                    vk.endFrame(cmd, captureNow ? opt.capture : nullptr);
                    host.drawCalls = renderer.lastDrawCalls();
                    host.vertices = draw.totalVertices();
                    if (captureNow) running = false;
                    demo::applySettings(ctx, state, platform.input().mouseDown[0]);
                }
                vk.waitIdle(); // the renderer is destroyed next: nothing may be in flight
            } catch (const std::exception& ex) {
                std::fprintf(stderr, "error: %s\n", ex.what());
                vk.waitIdle();
                status = 1;
            }
        }
        validationErrors = vk.validationErrors();
    }
    SDL_DestroyWindow(window);
    SDL_Quit();
    if (validationErrors > 0) {
        std::fprintf(stderr, "%u Vulkan validation error(s)\n", validationErrors);
        if (status == 0) status = 2;
    }
    return status;
}
