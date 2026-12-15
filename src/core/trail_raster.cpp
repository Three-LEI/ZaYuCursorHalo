#include "core/trail_raster.h"

#include <algorithm>
#include <cmath>

namespace trail
{
namespace
{
using app::Rgba;

float Clamp01(float value)
{
    return (std::max)(0.0f, (std::min)(1.0f, value));
}

float Distance(Point a, Point b)
{
    const float dx = a.x - b.x;
    const float dy = a.y - b.y;
    return std::sqrt(dx * dx + dy * dy);
}

std::vector<Point> Smooth(const std::vector<Point>& input, float smoothness)
{
    std::vector<Point> points;
    points.reserve(input.size());
    for (const Point& point : input)
    {
        if (points.empty() || Distance(points.back(), point) > 0.05f)
            points.push_back(point);
    }
    if (points.size() < 3 || smoothness <= 0.02f)
        return points;

    const int subdivisions = 1 + static_cast<int>(std::lround(Clamp01(smoothness) * 8.0f));
    std::vector<Point> smooth;
    smooth.reserve((points.size() - 1) * static_cast<size_t>(subdivisions) + 1);
    const auto spline = [](float a, float b, float c, float d, float t) {
        const float t2 = t * t;
        const float t3 = t2 * t;
        return 0.5f * ((2.0f * b) + (-a + c) * t +
            (2.0f * a - 5.0f * b + 4.0f * c - d) * t2 +
            (-a + 3.0f * b - 3.0f * c + d) * t3);
    };
    for (size_t i = 0; i + 1 < points.size(); ++i)
    {
        const Point& p0 = points[i == 0 ? i : i - 1];
        const Point& p1 = points[i];
        const Point& p2 = points[i + 1];
        const Point& p3 = points[(i + 2 < points.size()) ? i + 2 : i + 1];
        for (int step = 0; step < subdivisions; ++step)
        {
            const float t = static_cast<float>(step) / static_cast<float>(subdivisions);
            smooth.push_back(Point{spline(p0.x, p1.x, p2.x, p3.x, t), spline(p0.y, p1.y, p2.y, p3.y, t)});
        }
    }
    smooth.push_back(points.back());
    return smooth;
}

float DistanceToSegment(Point p, Point a, Point b)
{
    const float vx = b.x - a.x;
    const float vy = b.y - a.y;
    const float lengthSquared = vx * vx + vy * vy;
    if (lengthSquared < 1e-7f)
        return Distance(p, a);
    const float wx = p.x - a.x;
    const float wy = p.y - a.y;
    const float t = Clamp01((wx * vx + wy * vy) / lengthSquared);
    const float cx = a.x + vx * t;
    const float cy = a.y + vy * t;
    const float dx = p.x - cx;
    const float dy = p.y - cy;
    return std::sqrt(dx * dx + dy * dy);
}

struct Stamp
{
    Point a;
    Point b;
    float progress = 0.0f;
};

void MakeStamps(const std::vector<Point>& path, std::vector<Stamp>& stamps, float& totalLength)
{
    totalLength = 0.0f;
    if (path.empty())
        return;
    if (path.size() == 1)
    {
        stamps.push_back(Stamp{path[0], path[0], 1.0f});
        return;
    }

    for (size_t i = 1; i < path.size(); ++i)
        totalLength += Distance(path[i - 1], path[i]);
    if (totalLength < 0.01f)
    {
        stamps.push_back(Stamp{path.back(), path.back(), 1.0f});
        totalLength = 0.0f;
        return;
    }

    const float step = 1.25f;
    Point previous = path[0];
    float walked = 0.0f;
    float nextStampAt = step;
    for (size_t i = 1; i < path.size(); ++i)
    {
        const Point a = path[i - 1];
        const Point b = path[i];
        const float segment = Distance(a, b);
        if (segment <= 1e-5f)
            continue;
        while (nextStampAt <= walked + segment)
        {
            const float f = (nextStampAt - walked) / segment;
            const Point current{a.x + (b.x - a.x) * f, a.y + (b.y - a.y) * f};
            stamps.push_back(Stamp{previous, current, nextStampAt / totalLength});
            previous = current;
            nextStampAt += step;
        }
        walked += segment;
    }
    stamps.push_back(Stamp{previous, path.back(), 1.0f});
}

struct LayerBuffers
{
    int width = 0;
    int height = 0;
    std::vector<uint8_t> core;
    std::vector<uint8_t> glow;
};

void StampCapsule(
    LayerBuffers& buffers,
    Point a,
    Point b,
    float progress,
    float coreWidth,
    float glowRadius,
    float opacity,
    float left,
    float top)
{
    const float t = Clamp01(progress);
    const float taper = 0.16f + 0.84f * std::pow(t, 0.85f);
    const float coreRadius = (std::max)(0.35f, 0.5f * coreWidth * taper);
    const float glowScale = 0.25f + 0.75f * std::pow(t, 0.90f);
    const float glowOuter = glowRadius > 0.01f ? glowRadius * glowScale : 0.0f;
    const float outerRadius = coreRadius + glowOuter + 1.0f;

    const float coreAlpha = opacity * (0.22f + 0.78f * std::pow(t, 1.15f));
    const float glowAlpha = opacity * 0.42f * (0.35f + 0.65f * std::pow(t, 0.95f));

    const Point la{a.x - left, a.y - top};
    const Point lb{b.x - left, b.y - top};
    const float minX = (std::min)(la.x, lb.x) - outerRadius;
    const float maxX = (std::max)(la.x, lb.x) + outerRadius;
    const float minY = (std::min)(la.y, lb.y) - outerRadius;
    const float maxY = (std::max)(la.y, lb.y) + outerRadius;

    const int x0 = (std::max)(0, static_cast<int>(std::floor(minX)));
    const int x1 = (std::min)(buffers.width - 1, static_cast<int>(std::ceil(maxX)));
    const int y0 = (std::max)(0, static_cast<int>(std::floor(minY)));
    const int y1 = (std::min)(buffers.height - 1, static_cast<int>(std::ceil(maxY)));
    if (x1 < x0 || y1 < y0)
        return;

    for (int y = y0; y <= y1; ++y)
    {
        const float py = static_cast<float>(y) + 0.5f;
        for (int x = x0; x <= x1; ++x)
        {
            const float px = static_cast<float>(x) + 0.5f;
            const float distance = DistanceToSegment(Point{px, py}, la, lb);
            const size_t index = static_cast<size_t>(y) * static_cast<size_t>(buffers.width) + static_cast<size_t>(x);

            const float coreCoverage = Clamp01(coreRadius - distance + 0.5f);
            if (coreCoverage > 0.0f)
            {
                const float value = coreCoverage * coreAlpha;
                const uint8_t alpha = static_cast<uint8_t>(std::lround((std::max)(0.0f, (std::min)(1.0f, value)) * 255.0f));
                if (alpha > buffers.core[index])
                    buffers.core[index] = alpha;
            }

            if (glowOuter > 0.01f)
            {
                const float outer = coreRadius + glowOuter;
                if (distance < outer)
                {
                    float falloff = (outer - distance) / outer;
                    falloff = falloff * falloff * (3.0f - 2.0f * falloff);
                    const float value = glowAlpha * std::pow(falloff, 1.55f);
                    const uint8_t alpha = static_cast<uint8_t>(std::lround((std::max)(0.0f, (std::min)(1.0f, value)) * 255.0f));
                    if (alpha > buffers.glow[index])
                        buffers.glow[index] = alpha;
                }
            }
        }
    }
}
} // namespace

Bitmap Rasterize(const std::vector<Point>& points, const Params& params, const RECT* clip)
{
    Bitmap result;
    const float coreWidth = (std::max)(0.1f, params.coreWidth);
    const float glowRadius = (std::max)(0.0f, params.glowRadius);
    const float opacity = Clamp01(params.opacity);
    if (points.empty() || opacity <= 0.001f)
        return result;

    std::vector<Point> path = Smooth(points, params.smoothness);
    if (path.empty())
        return result;
    std::vector<Stamp> stamps;
    float totalLength = 0.0f;
    MakeStamps(path, stamps, totalLength);
    if (stamps.empty())
        return result;

    float minX = path[0].x;
    float maxX = path[0].x;
    float minY = path[0].y;
    float maxY = path[0].y;
    for (const Point& point : path)
    {
        minX = (std::min)(minX, point.x);
        maxX = (std::max)(maxX, point.x);
        minY = (std::min)(minY, point.y);
        maxY = (std::max)(maxY, point.y);
    }
    const float padding = 0.5f * coreWidth + glowRadius + 3.0f;
    int left = static_cast<int>(std::floor(minX - padding));
    int top = static_cast<int>(std::floor(minY - padding));
    int right = static_cast<int>(std::ceil(maxX + padding));
    int bottom = static_cast<int>(std::ceil(maxY + padding));
    if (clip)
    {
        left = (std::max)(left, static_cast<int>(clip->left));
        top = (std::max)(top, static_cast<int>(clip->top));
        right = (std::min)(right, static_cast<int>(clip->right));
        bottom = (std::min)(bottom, static_cast<int>(clip->bottom));
    }
    const int width = right - left;
    const int height = bottom - top;
    if (width <= 0 || height <= 0 || width > 8192 || height > 8192 ||
        static_cast<int64_t>(width) * static_cast<int64_t>(height) > 32 * 1024 * 1024)
    {
        return result;
    }

    LayerBuffers buffers;
    buffers.width = width;
    buffers.height = height;
    buffers.core.assign(static_cast<size_t>(width) * static_cast<size_t>(height), 0);
    if (glowRadius > 0.01f)
        buffers.glow.assign(static_cast<size_t>(width) * static_cast<size_t>(height), 0);

    const float localLeft = static_cast<float>(left);
    const float localTop = static_cast<float>(top);
    for (const Stamp& stamp : stamps)
    {
        StampCapsule(
            buffers,
            stamp.a,
            stamp.b,
            stamp.progress,
            coreWidth,
            glowRadius,
            opacity,
            localLeft,
            localTop);
    }

    const Rgba color = params.color;
    result.left = left;
    result.top = top;
    result.width = width;
    result.height = height;
    result.pixels.resize(static_cast<size_t>(width) * static_cast<size_t>(height) * 4);
    const bool hasGlow = !buffers.glow.empty();
    for (size_t i = 0; i < buffers.core.size(); ++i)
    {
        const float core = static_cast<float>(buffers.core[i]) / 255.0f;
        const float glow = hasGlow ? static_cast<float>(buffers.glow[i]) / 255.0f : 0.0f;
        const float alpha = Clamp01(core + glow * (1.0f - core));
        if (alpha <= 0.0005f)
            continue;
        const uint8_t alphaByte = static_cast<uint8_t>(std::lround(alpha * 255.0f));
        uint8_t* pixel = result.pixels.data() + i * 4;
        pixel[0] = static_cast<uint8_t>(std::lround(color.b * alpha));
        pixel[1] = static_cast<uint8_t>(std::lround(color.g * alpha));
        pixel[2] = static_cast<uint8_t>(std::lround(color.r * alpha));
        pixel[3] = alphaByte;
    }
    return result;
}
} // namespace trail
