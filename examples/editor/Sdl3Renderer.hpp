#pragma once

#include <SDL3/SDL.h>

#include <cstdint>
#include <vector>

#include "loom/DrawList.hpp"

namespace loom::sdl3 {

/// Draws loom::DrawData with SDL_Renderer (any SDL backend: GPU, Vulkan, Metal, D3D, GL, software).
/// Owns the font atlas texture and re-uploads it when FontAtlas::version() changes.
/// Application textures: pass an SDL_Texture* as the TextureId (see textureId()).
class Renderer {
public:
    explicit Renderer(SDL_Renderer* renderer);
    ~Renderer();
    Renderer(const Renderer&) = delete;
    Renderer& operator=(const Renderer&) = delete;

    void render(const DrawData& data);

    [[nodiscard]] static TextureId textureId(SDL_Texture* texture) {
        return static_cast<TextureId>(reinterpret_cast<std::uintptr_t>(texture));
    }

    /// Draw calls issued by the last render() (for stats overlays).
    [[nodiscard]] int lastDrawCalls() const noexcept { return m_drawCalls; }

private:
    void syncAtlas(const FontAtlas& atlas);

    SDL_Renderer* m_renderer;
    SDL_Texture* m_atlas = nullptr;
    std::uint64_t m_atlasVersion = 0;
    int m_atlasW = 0, m_atlasH = 0;
    std::vector<SDL_FColor> m_colors; ///< scratch: SDL wants float colours
    int m_drawCalls = 0;
};

} // namespace loom::sdl3
