#pragma once

#include "core/base.h"

#include <vector>

namespace trail
{
struct Point
{
    float x = 0.0f;
    float y = 0.0f;
};

struct Params
{
    float coreWidth = 5.5f;
    float glowRadius = 5.4f;
    float opacity = 1.0f;
    float smoothness = 0.7f;
    app::Rgba color = app::Rgb(0x5B8DFF);
};

struct Bitmap
{
    int left = 0;
    int top = 0;
    int width = 0;
    int height = 0;
    // Premultiplied BGRA, top-down. The rasterizer unions stamps by taking the
    // maximum alpha per pixel, so self-crossing paths never XOR/cancel holes.
    std::vector<uint8_t> pixels;

    bool Empty() const { return width <= 0 || height <= 0 || pixels.empty(); }
};

Bitmap Rasterize(const std::vector<Point>& points, const Params& params, const RECT* clip = nullptr);
} // namespace trail
