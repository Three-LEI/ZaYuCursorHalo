#include "effects/halo_overlay.h"

#include <algorithm>
#include <cmath>

namespace
{
app::Rgba Fade(app::Rgba color, float opacity)
{
    color.a = static_cast<uint8_t>(std::lround((std::max)(0.0f, (std::min)(1.0f, opacity)) * 255.0f));
    return color;
}

} // namespace

void PaintHalo(
    Gdiplus::Graphics& graphics,
    float centerX,
    float centerY,
    float radiusPx,
    float scale,
    app::Rgba accent,
    float opacity,
    HaloStyle style)
{
    opacity = (std::max)(0.0f, (std::min)(1.0f, opacity));
    const auto drawRing = [&](float offsetDip, float thicknessDip, float alpha) {
        const float radius = radiusPx + offsetDip * scale;
        const float thickness = (std::max)(0.8f, thicknessDip * scale);
        draw::StrokeCircle(graphics, centerX, centerY, radius, Fade(accent, alpha * opacity), thickness);
    };
    const auto drawTick = [&](float x1, float y1, float x2, float y2, float thickness, float alpha) {
        draw::DrawLine(
            graphics,
            centerX + x1 * scale,
            centerY + y1 * scale,
            centerX + x2 * scale,
            centerY + y2 * scale,
            Fade(accent, alpha * opacity),
            (std::max)(0.8f, thickness * scale));
    };

    if (style == HaloStyle::Dot)
    {
        draw::FillCircle(graphics, centerX, centerY, radiusPx + 9.0f * scale, Fade(accent, 0.10f * opacity));
        draw::FillCircle(graphics, centerX, centerY, radiusPx, Fade(accent, 0.08f * opacity));
        drawRing(0.0f, 1.4f, 0.78f);
        draw::FillCircle(graphics, centerX, centerY, 3.8f * scale, Fade(accent, 0.92f * opacity));
        draw::FillCircle(graphics, centerX, centerY, 1.5f * scale, app::Rgba{255, 255, 255, static_cast<uint8_t>(std::lround(0.62f * opacity * 255.0f))});
        return;
    }

    // Soft outer halo + subtle dark rim for contrast on bright desktops.
    drawRing(8.0f, 14.0f, 0.045f);
    drawRing(3.0f, 6.0f, 0.10f);
    draw::StrokeCircle(graphics, centerX, centerY, radiusPx + 1.2f * scale, app::Rgba{0, 0, 0, static_cast<uint8_t>(std::lround(0.35f * opacity * 255.0f))}, (std::max)(1.0f, 1.4f * scale));
    drawRing(0.0f, 2.0f, 0.95f);

    if (style == HaloStyle::Double)
    {
        drawRing(-10.0f, 1.6f, 0.56f);
        drawRing(-17.0f, 1.0f, 0.22f);
    }
    else if (style == HaloStyle::Crosshair)
    {
        const float inner = radiusPx / (std::max)(scale, 0.01f) + 5.0f;
        const float outer = radiusPx / (std::max)(scale, 0.01f) + 16.0f;
        drawTick(0.0f, -inner, 0.0f, -outer, 2.2f, 0.82f);
        drawTick(0.0f, inner, 0.0f, outer, 2.2f, 0.82f);
        drawTick(-inner, 0.0f, -outer, 0.0f, 2.2f, 0.82f);
        drawTick(inner, 0.0f, outer, 0.0f, 2.2f, 0.82f);
        draw::FillCircle(graphics, centerX, centerY, 2.4f * scale, Fade(accent, 0.90f * opacity));
    }

    const float innerRadius = radiusPx - 2.4f * scale;
    if (innerRadius > 1.0f)
    {
        draw::StrokeCircle(
            graphics,
            centerX,
            centerY,
            innerRadius,
            app::Rgba{255, 255, 255, static_cast<uint8_t>(std::lround(0.38f * opacity * 255.0f))},
            (std::max)(0.8f, 1.0f * scale));
    }
}

HaloOverlay::~HaloOverlay()
{
    Destroy();
}

bool HaloOverlay::Create(HINSTANCE instance)
{
    return LayeredWindow::Create(
        instance,
        L"ZaYuCursorHalo.Halo",
        WS_EX_TOPMOST | WS_EX_TRANSPARENT | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
        32,
        32,
        L"ZaYuCursorHalo halo");
}

void HaloOverlay::Destroy()
{
    LayeredWindow::Destroy();
    cacheValid_ = false;
    enabled_ = false;
    lastX_ = INT_MIN;
    lastY_ = INT_MIN;
}

void HaloOverlay::Invalidate()
{
    cacheValid_ = false;
    lastX_ = INT_MIN;
    lastY_ = INT_MIN;
}

void HaloOverlay::Render()
{
    Gdiplus::Graphics graphics(surface_.bitmap());
    graphics.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
    graphics.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
    graphics.Clear(Gdiplus::Color(0, 0, 0, 0));
    const float scale = scale_;
    PaintHalo(
        graphics,
        static_cast<float>(surface_.width()) * 0.5f,
        static_cast<float>(surface_.height()) * 0.5f,
        static_cast<float>(radiusDip_) * scale,
        scale,
        app::Rgb(accentRgb_),
        static_cast<float>(opacityPercent_) / 100.0f,
        style_);
}

void HaloOverlay::Update(const AppSettings& settings, POINT cursor)
{
    if (!hwnd_)
        return;
    if (!settings.enabled)
    {
        enabled_ = false;
        if (visible_)
            Hide();
        return;
    }
    enabled_ = true;
    const float scale = app::SystemScale();
    const int surfaceSize = (std::max)(32, static_cast<int>(std::ceil((settings.radiusDip + 18.0f) * 2.0f * scale)) + 2) & ~1;
    const bool visualChanged = !cacheValid_ || radiusDip_ != settings.radiusDip ||
        opacityPercent_ != settings.opacityPercent || accentRgb_ != settings.accentRgb ||
        style_ != settings.haloStyle || surfaceSize != surfaceSize_ ||
        std::fabs(scale - scale_) > 0.0001f;
    const int x = cursor.x - surfaceSize / 2;
    const int y = cursor.y - surfaceSize / 2;
    if (visualChanged)
    {
        radiusDip_ = settings.radiusDip;
        opacityPercent_ = settings.opacityPercent;
        accentRgb_ = settings.accentRgb;
        style_ = settings.haloStyle;
        scale_ = scale;
        surfaceSize_ = surfaceSize;
        if (!EnsureSurface(surfaceSize, surfaceSize))
            return;
        Render();
        PresentAt(x, y);
        cacheValid_ = true;
        lastX_ = x;
        lastY_ = y;
        if (!visible_)
        {
            ShowNoActivate();
            // Establish topmost z-order once per reveal. Per-move updates use
            // SWP_NOZORDER, which is noticeably cheaper and avoids reordering
            // the topmost window band on every mouse message.
            MoveTo(x, y, true);
        }
        return;
    }

    if (!visible_)
    {
        PresentAt(x, y);
        ShowNoActivate();
        MoveTo(x, y, true);
        lastX_ = x;
        lastY_ = y;
    }
    else if (x != lastX_ || y != lastY_)
    {
        MoveTo(x, y, false);
        lastX_ = x;
        lastY_ = y;
    }
}
