#include "Raster.hpp"

#include <algorithm>
#include <cmath>

#include "loom/Font.hpp"

#define STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STBI_ONLY_PNG
#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wconversion"
#pragma GCC diagnostic ignored "-Wsign-conversion"
#pragma GCC diagnostic ignored "-Wdouble-promotion"
#pragma GCC diagnostic ignored "-Wcast-qual"
#pragma GCC diagnostic ignored "-Wold-style-cast"
#pragma GCC diagnostic ignored "-Wuseless-cast"
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"
#pragma GCC diagnostic ignored "-Wshadow"
#pragma GCC diagnostic ignored "-Wunused-but-set-variable"
#pragma GCC diagnostic ignored "-Wimplicit-fallthrough"
#pragma GCC diagnostic ignored "-Wunused-function"
#elif defined(_MSC_VER)
#pragma warning(push, 0)
#endif
#include "stb_image.h"
#include "stb_image_write.h"
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#elif defined(_MSC_VER)
#pragma warning(pop)
#endif

namespace raster {

namespace {
struct Rgba {
    float r, g, b, a;
};

/// Bilinear sample of the atlas at texel coordinates (clamped to the edge), 0..1 per channel.
Rgba sampleAtlas(const loom::FontAtlas& atlas, float u, float v) {
    const int w = atlas.width(), h = atlas.height();
    const auto& px = atlas.pixels();
    const float x = u - 0.5f, y = v - 0.5f;
    const int x0 = static_cast<int>(std::floor(x)), y0 = static_cast<int>(std::floor(y));
    const float fx = x - static_cast<float>(x0), fy = y - static_cast<float>(y0);
    auto texel = [&](int tx, int ty) {
        tx = std::clamp(tx, 0, w - 1);
        ty = std::clamp(ty, 0, h - 1);
        const std::uint32_t p = px[static_cast<std::size_t>(ty * w + tx)];
        return Rgba{static_cast<float>(p & 0xFF) / 255.0f, static_cast<float>((p >> 8) & 0xFF) / 255.0f,
                    static_cast<float>((p >> 16) & 0xFF) / 255.0f, static_cast<float>(p >> 24) / 255.0f};
    };
    const Rgba a = texel(x0, y0), b = texel(x0 + 1, y0), c = texel(x0, y0 + 1), d = texel(x0 + 1, y0 + 1);
    auto mix = [&](float p, float q, float r, float s) { return (p * (1 - fx) + q * fx) * (1 - fy) + (r * (1 - fx) + s * fx) * fy; };
    return {mix(a.r, b.r, c.r, d.r), mix(a.g, b.g, c.g, d.g), mix(a.b, b.b, c.b, d.b), mix(a.a, b.a, c.a, d.a)};
}

float edge(loom::Vec2 a, loom::Vec2 b, float px, float py) { return (b.x - a.x) * (py - a.y) - (b.y - a.y) * (px - a.x); }

/// Top-left rule: pixels exactly on an edge belong to top or left edges only.
bool topLeft(loom::Vec2 a, loom::Vec2 b) { return (a.y == b.y && b.x < a.x) || b.y > a.y; }

void drawTriangle(Image& img, const loom::Vertex& v0, const loom::Vertex& v1in, const loom::Vertex& v2in, loom::Rect clip,
                  const loom::FontAtlas* atlas, bool atlasTexture) {
    loom::Vertex v1 = v1in, v2 = v2in;
    float area = edge(v0.pos, v1.pos, v2.pos.x, v2.pos.y);
    if (area == 0.0f) return;
    if (area < 0.0f) { // make the winding consistent
        std::swap(v1, v2);
        area = -area;
    }
    const float minX = std::max({std::min({v0.pos.x, v1.pos.x, v2.pos.x}), clip.min.x, 0.0f});
    const float maxX = std::min({std::max({v0.pos.x, v1.pos.x, v2.pos.x}), clip.max.x, static_cast<float>(img.width)});
    const float minY = std::max({std::min({v0.pos.y, v1.pos.y, v2.pos.y}), clip.min.y, 0.0f});
    const float maxY = std::min({std::max({v0.pos.y, v1.pos.y, v2.pos.y}), clip.max.y, static_cast<float>(img.height)});
    const bool tl0 = topLeft(v1.pos, v2.pos), tl1 = topLeft(v2.pos, v0.pos), tl2 = topLeft(v0.pos, v1.pos);
    for (int y = static_cast<int>(std::floor(minY)); y < static_cast<int>(std::ceil(maxY)); ++y) {
        const float py = static_cast<float>(y) + 0.5f;
        if (py < clip.min.y || py >= clip.max.y) continue;
        for (int x = static_cast<int>(std::floor(minX)); x < static_cast<int>(std::ceil(maxX)); ++x) {
            const float px = static_cast<float>(x) + 0.5f;
            if (px < clip.min.x || px >= clip.max.x) continue;
            const float w0 = edge(v1.pos, v2.pos, px, py), w1 = edge(v2.pos, v0.pos, px, py), w2 = edge(v0.pos, v1.pos, px, py);
            if (w0 < 0 || w1 < 0 || w2 < 0) continue;
            if ((w0 == 0 && !tl0) || (w1 == 0 && !tl1) || (w2 == 0 && !tl2)) continue;
            const float b0 = w0 / area, b1 = w1 / area, b2 = w2 / area;
            auto lerp = [&](std::uint8_t a, std::uint8_t b, std::uint8_t c) {
                return (b0 * static_cast<float>(a) + b1 * static_cast<float>(b) + b2 * static_cast<float>(c)) / 255.0f;
            };
            Rgba src{lerp(v0.color.r, v1.color.r, v2.color.r), lerp(v0.color.g, v1.color.g, v2.color.g),
                     lerp(v0.color.b, v1.color.b, v2.color.b), lerp(v0.color.a, v1.color.a, v2.color.a)};
            if (atlasTexture && atlas) {
                // uvs are normalised by DrawList::finish(); back to texels for sampling.
                const float u = (b0 * v0.uv.x + b1 * v1.uv.x + b2 * v2.uv.x) * static_cast<float>(atlas->width());
                const float v = (b0 * v0.uv.y + b1 * v1.uv.y + b2 * v2.uv.y) * static_cast<float>(atlas->height());
                const Rgba t = sampleAtlas(*atlas, u, v);
                src = {src.r * t.r, src.g * t.g, src.b * t.b, src.a * t.a};
            }
            std::uint8_t* d = &img.rgba[static_cast<std::size_t>((y * img.width + x) * 4)];
            auto blend = [&](float s, std::uint8_t dst) {
                const float out = s * src.a + static_cast<float>(dst) / 255.0f * (1.0f - src.a);
                return static_cast<std::uint8_t>(std::lround(std::clamp(out, 0.0f, 1.0f) * 255.0f));
            };
            d[0] = blend(src.r, d[0]);
            d[1] = blend(src.g, d[1]);
            d[2] = blend(src.b, d[2]);
            d[3] = 255;
        }
    }
}
} // namespace

Image render(const loom::DrawData& draw, int width, int height, loom::Color clear) {
    Image img{width, height, std::vector<std::uint8_t>(static_cast<std::size_t>(width * height * 4))};
    for (std::size_t i = 0; i < img.rgba.size(); i += 4) {
        img.rgba[i] = clear.r;
        img.rgba[i + 1] = clear.g;
        img.rgba[i + 2] = clear.b;
        img.rgba[i + 3] = 255;
    }
    for (const loom::DrawList* list : draw.lists) {
        const auto vertices = list->vertices();
        const auto indices = list->indices();
        for (const loom::DrawCmd& cmd : list->commands())
            for (std::uint32_t i = 0; i + 2 < cmd.indexCount; i += 3) {
                const std::uint32_t at = cmd.indexOffset + i;
                drawTriangle(img, vertices[indices[at]], vertices[indices[at + 1]], vertices[indices[at + 2]], cmd.clip, draw.atlas,
                             cmd.texture == loom::kAtlasTexture);
            }
    }
    return img;
}

bool savePng(const Image& image, const std::filesystem::path& path) {
    std::filesystem::create_directories(path.parent_path());
    return stbi_write_png(path.string().c_str(), image.width, image.height, 4, image.rgba.data(), image.width * 4) != 0;
}

bool loadPng(const std::filesystem::path& path, Image& out) {
    int w = 0, h = 0, n = 0;
    unsigned char* data = stbi_load(path.string().c_str(), &w, &h, &n, 4);
    if (!data) return false;
    out.width = w;
    out.height = h;
    out.rgba.assign(data, data + static_cast<std::size_t>(w * h * 4));
    stbi_image_free(data);
    return true;
}

Comparison compare(const Image& expected, const Image& actual, int tolerance) {
    Comparison c;
    c.sameSize = expected.width == actual.width && expected.height == actual.height;
    if (!c.sameSize) return c;
    c.diff = actual;
    for (std::size_t i = 0; i < actual.rgba.size(); i += 4) {
        int delta = 0;
        for (std::size_t k = 0; k < 3; ++k) delta = std::max(delta, std::abs(int(expected.rgba[i + k]) - int(actual.rgba[i + k])));
        c.maxDelta = std::max(c.maxDelta, delta);
        if (delta > tolerance) {
            ++c.differing;
            c.diff.rgba[i] = 255;
            c.diff.rgba[i + 1] = c.diff.rgba[i + 2] = 0;
        } else {
            for (std::size_t k = 0; k < 3; ++k) c.diff.rgba[i + k] = static_cast<std::uint8_t>(actual.rgba[i + k] / 4);
        }
    }
    return c;
}

} // namespace raster
