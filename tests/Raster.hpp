#pragma once
// A CPU rasterizer for DrawData, used by the golden-image tests. It follows the renderer
// contract like a GPU backend: per-command scissor, bilinear atlas sampling (textures other than
// the atlas sample white), straight-alpha blending, pixel-centre sampling with a top-left rule.

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

#include "loom/DrawList.hpp"

namespace raster {

struct Image {
    int width = 0, height = 0;
    std::vector<std::uint8_t> rgba; ///< width × height × 4
};

Image render(const loom::DrawData& draw, int width, int height, loom::Color clear);

bool savePng(const Image& image, const std::filesystem::path& path);
bool loadPng(const std::filesystem::path& path, Image& out);

struct Comparison {
    bool sameSize = false;
    std::size_t differing = 0; ///< pixels with any channel off by more than the tolerance
    int maxDelta = 0;
    Image diff;                ///< red where pixels differ, faded actual elsewhere
};
Comparison compare(const Image& expected, const Image& actual, int tolerance);

} // namespace raster
