#pragma once

#include <SDL3/SDL.h>

#include <array>

#include "loom/Context.hpp"

namespace loom::sdl3 {

/// Translates SDL3 events into loom::Input and applies loom::FrameOutput (cursor, IME) back.
/// Positions are converted to framebuffer pixels, the space the UI draws in.
class Platform {
public:
    explicit Platform(SDL_Window* window);
    ~Platform();
    Platform(const Platform&) = delete;
    Platform& operator=(const Platform&) = delete;

    /// Feeds one SDL event. Returns true if it was consumed as UI input.
    bool processEvent(const SDL_Event& event);
    /// Updates time and modifiers. Call once per frame before Context::beginFrame.
    void newFrame();
    [[nodiscard]] Input& input() noexcept { return m_input; }
    /// Framebuffer size in pixels.
    [[nodiscard]] Vec2 displaySize() const;
    /// The UI scale SDL recommends for the window's display.
    [[nodiscard]] float displayScale() const;
    /// Cursor shape, text input and IME area.
    void applyOutput(const FrameOutput& out);
    /// Routes the context's clipboard through SDL.
    void installClipboard(Context& ctx);

private:
    SDL_Window* m_window;
    Input m_input;
    std::array<SDL_Cursor*, 7> m_cursors{};
    Cursor m_currentCursor = Cursor::Arrow;
    bool m_textInputOn = false;
};

} // namespace loom::sdl3
