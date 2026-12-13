#pragma once
// The demo UI shared by the renderer host apps (sdl3_host, opengl_host, vulkan_host), so every
// backend draws exactly the same windows and the results can be compared side by side.

#include <cstddef>
#include <cstdint>
#include <array>
#include <string>
#include <string_view>
#include <vector>

#include "loom/loom.hpp"

namespace demo {

/// Command-line options every host understands.
struct Options {
    float scale = 0.0f; ///< 0 = from the display
    bool light = false;
    const char* capture = nullptr; ///< render `frames` frames, save a PNG of the last one, exit
    int frames = 5;
};

/// Consumes argv[i] (and its value) if it is a common option. Returns false for anything else,
/// so hosts can handle their own flags first and report the rest as unknown.
bool parseCommonArg(Options& o, int& i, int argc, char** argv);

/// What the host reports about its backend; shown in the Stats and About windows.
struct HostInfo {
    std::string_view backend;     ///< e.g. "SDL_Renderer", "OpenGL 3.3", "Vulkan 1.3"
    std::string_view device;      ///< GPU or driver name; may be empty
    loom::TextureId image = 0;    ///< gradientImage() uploaded by the host's renderer
    std::uint32_t drawCalls = 0;  ///< from the previous frame
    std::size_t vertices = 0;     ///< from the previous frame
};

/// Application state the demo edits.
struct FileRow {
    std::string name;
    int sizeKb = 0;
    std::string kind;
};

struct State {
    bool vsync = true, notifications = true, autosave = false;
    int theme = 0, accent = 0;             ///< 0 dark, 1 light, 2 high contrast; accent preset
    int quality = 1, renderer = 0, selectedFile = 2, align = 0, samples = 4;
    float volume = 0.65f, exposure = 0.0f, speed = 1.0f;
    float exposureBefore = 0.0f; ///< exposure when the current drag started (undo demo)
    bool lockValues = false;
    float tint[3] = {0.30f, 0.52f, 0.94f};
    float tintAlpha = 0.8f;
    std::string name = "Untitled scene";
    std::string search;
    std::string password = "hunter2";
    std::vector<std::string> log;
    bool showAbout = true;
    int clicks = 0;
    float uiScale = 1.0f;
    float position[3] = {0.0f, 1.5f, -4.0f};
    std::vector<FileRow> files;              ///< the table demo (filled on first use)
    std::array<int, 3> slots{-1, -1, -1};    ///< drag-and-drop demo: asset index per slot
    std::string notes = "Multi-line text.\nEnter starts a new line;\nthe text scrolls both ways.";
    int appliedTheme = 0, appliedAccent = 0; ///< what is currently set on the context
    // Frame timing.
    double lastTime = 0.0;
    float fps = 0.0f;
};

/// Applies options to a fresh context and state (theme, initial scale).
void setup(loom::Context& ctx, State& s, const Options& o);

/// Builds every demo window. Call between ctx.beginFrame() and ctx.endFrame().
void build(loom::Context& ctx, State& s, const HostInfo& host);

/// Applies settings changed this frame (theme, UI scale). Call after the frame is rendered.
void applySettings(loom::Context& ctx, State& s, bool mouseDown);

/// Background colour behind the windows, matching the theme.
loom::Color clearColor(const State& s);

/// The 128x128 RGBA8 gradient (bytes R,G,B,A) shown in the "Image" tab.
inline constexpr int kImageSize = 128;
std::vector<std::uint32_t> gradientImage();

} // namespace demo
