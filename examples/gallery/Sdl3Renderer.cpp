#include "Sdl3Renderer.hpp"

#include <algorithm>
#include <cmath>

#include "loom/Font.hpp"

namespace loom::sdl3 {

Renderer::Renderer(SDL_Renderer* renderer) : m_renderer(renderer) {}

Renderer::~Renderer() {
    if (m_atlas) SDL_DestroyTexture(m_atlas);
}

void Renderer::syncAtlas(const FontAtlas& atlas) {
    if (m_atlas && atlas.version() == m_atlasVersion) return;
    if (!m_atlas || atlas.width() != m_atlasW || atlas.height() != m_atlasH) {
        if (m_atlas) SDL_DestroyTexture(m_atlas);
        // FontAtlas pixels are bytes R,G,B,A in memory: SDL_PIXELFORMAT_RGBA32 is that byte order.
        m_atlas = SDL_CreateTexture(m_renderer, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC, atlas.width(), atlas.height());
        SDL_SetTextureBlendMode(m_atlas, SDL_BLENDMODE_BLEND);
        SDL_SetTextureScaleMode(m_atlas, SDL_SCALEMODE_LINEAR);
        m_atlasW = atlas.width();
        m_atlasH = atlas.height();
    }
    SDL_UpdateTexture(m_atlas, nullptr, atlas.pixels().data(), atlas.width() * 4);
    m_atlasVersion = atlas.version();
}

void Renderer::render(const DrawData& data) {
    m_drawCalls = 0;
    if (!data.atlas) return;
    syncAtlas(*data.atlas);
    const Rect screen{{0, 0}, data.displaySize};

    for (const DrawList* list : data.lists) {
        const auto vertices = list->vertices();
        const auto indices = list->indices();
        if (indices.empty()) continue;
        m_colors.resize(vertices.size());
        for (std::size_t i = 0; i < vertices.size(); ++i) {
            const Color c = vertices[i].color;
            m_colors[i] = {c.r / 255.0f, c.g / 255.0f, c.b / 255.0f, c.a / 255.0f};
        }
        for (const DrawCmd& cmd : list->commands()) {
            const Rect clip = cmd.clip.intersect(screen);
            if (clip.empty()) continue;
            const SDL_Rect r{static_cast<int>(std::floor(clip.min.x)), static_cast<int>(std::floor(clip.min.y)),
                             static_cast<int>(std::ceil(clip.max.x) - std::floor(clip.min.x)),
                             static_cast<int>(std::ceil(clip.max.y) - std::floor(clip.min.y))};
            SDL_SetRenderClipRect(m_renderer, &r);
            SDL_Texture* texture = cmd.texture == kAtlasTexture ? m_atlas
                                                                : reinterpret_cast<SDL_Texture*>(static_cast<std::uintptr_t>(cmd.texture));
            SDL_RenderGeometryRaw(m_renderer, texture, &vertices[0].pos.x, sizeof(Vertex), m_colors.data(), sizeof(SDL_FColor),
                                  &vertices[0].uv.x, sizeof(Vertex), static_cast<int>(vertices.size()), indices.data() + cmd.indexOffset,
                                  static_cast<int>(cmd.indexCount), sizeof(std::uint32_t));
            ++m_drawCalls;
        }
    }
    SDL_SetRenderClipRect(m_renderer, nullptr);
}

} // namespace loom::sdl3
