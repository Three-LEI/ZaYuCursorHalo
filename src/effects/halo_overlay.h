#pragma once

#include "core/settings.h"
#include "gfx/draw.h"

void PaintHalo(
    Gdiplus::Graphics& graphics,
    float centerX,
    float centerY,
    float radiusPx,
    float scale,
    app::Rgba accent,
    float opacity,
    HaloStyle style);

class HaloOverlay : public LayeredWindow
{
public:
    HaloOverlay() = default;
    ~HaloOverlay() override;

    bool Create(HINSTANCE instance);
    void Destroy();
    void Invalidate();
    void Update(const AppSettings& settings, POINT cursor);

private:
    void Render() override;

    bool enabled_ = false;
    bool cacheValid_ = false;
    int lastX_ = INT_MIN;
    int lastY_ = INT_MIN;
    int radiusDip_ = 36;
    int opacityPercent_ = 95;
    unsigned accentRgb_ = 0x5B8DFF;
    HaloStyle style_ = HaloStyle::Ring;
    float scale_ = 1.0f;
    int surfaceSize_ = 0;
};
