#include "effects/click_ripples.h"

#include "gfx/draw.h"

#include <algorithm>
#include <cmath>

namespace
{
constexpr UINT_PTR kLifetimeMs = 420;
constexpr float kWindowDip = 132.0f;
}

class ClickRipples::RippleWindow : public LayeredWindow
{
public:
    bool active = false;
    uint64_t startedAt = 0;
    POINT center = {};
    app::Rgba color = app::Rgb(0x5B8DFF);
    float scale = 1.0f;
    int buttonDown = 0;

    void Render() override
    {
        if (!surface_.Valid())
            return;
        const float progress = (std::max)(0.0f, (std::min)(1.0f,
            static_cast<float>(app::NowMs() > startedAt ? app::NowMs() - startedAt : 0) / static_cast<float>(kLifetimeMs)));
        const float fade = std::pow(1.0f - progress, 1.25f);
        Gdiplus::Graphics graphics(surface_.bitmap());
        graphics.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        graphics.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
        graphics.Clear(Gdiplus::Color(0, 0, 0, 0));

        const float centerX = static_cast<float>(surface_.width()) * 0.5f;
        const float centerY = static_cast<float>(surface_.height()) * 0.5f;
        const float radius = (10.0f + 46.0f * progress) * scale;
        const float glowWidth = (10.0f - 6.0f * progress) * scale;
        const float mainWidth = (1.0f + 3.4f * (1.0f - progress)) * scale;
        const auto alphaColor = [fade](app::Rgba c, float alpha) {
            c.a = static_cast<uint8_t>(std::lround((std::max)(0.0f, (std::min)(1.0f, alpha * fade)) * 255.0f));
            return c;
        };
        draw::StrokeCircle(graphics, centerX, centerY, radius, alphaColor(color, 0.10f), glowWidth);
        draw::StrokeCircle(graphics, centerX, centerY, radius, alphaColor(color, 0.95f), mainWidth);
        if (progress < 0.55f)
        {
            const float dotAlpha = 0.55f * (1.0f - progress / 0.55f);
            const app::Rgba mixed = app::Mix(color, app::Rgb(0xFFFFFF), 0.35f);
            const float dotRadius = (3.2f + 4.0f * progress) * scale;
            draw::FillCircle(graphics, centerX, centerY, dotRadius, alphaColor(mixed, dotAlpha));
        }
    }
};

ClickRipples::ClickRipples() = default;

ClickRipples::~ClickRipples()
{
    Destroy();
}

bool ClickRipples::Create(HINSTANCE instance)
{
    Destroy();
    instance_ = instance;
    scale_ = app::SystemScale();
    size_ = (std::max)(48, static_cast<int>(std::lround(kWindowDip * scale_)));
    slots_.reserve(4);
    // No layered windows/bitmaps are allocated until the first click ripple.
    // The common case (ripple effect disabled) costs nothing at idle.
    return true;
}

ClickRipples::RippleWindow* ClickRipples::AddSlot()
{
    if (!instance_ || slots_.size() >= 4)
        return nullptr;
    auto slot = std::make_unique<RippleWindow>();
    slot->scale = scale_;
    if (!slot->Create(
            instance_,
            L"ZaYuCursorHalo.Ripple",
            WS_EX_TOPMOST | WS_EX_TRANSPARENT | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
            size_,
            size_,
            L"ZaYuCursorHalo ripple"))
        return nullptr;
    RippleWindow* raw = slot.get();
    slots_.push_back(std::move(slot));
    return raw;
}

void ClickRipples::Destroy()
{
    for (auto& slot : slots_)
        slot->Destroy();
    slots_.clear();
    instance_ = nullptr;
}

void ClickRipples::Trigger(int button, POINT point, app::Rgba color)
{
    if (!instance_)
        return;
    RippleWindow* chosen = nullptr;
    for (auto& slot : slots_)
    {
        if (!slot->active)
        {
            chosen = slot.get();
            break;
        }
    }
    if (!chosen && slots_.size() < 4)
        chosen = AddSlot();
    if (!chosen)
    {
        if (slots_.empty())
            return;
        chosen = slots_.front().get();
        for (auto& slot : slots_)
        {
            if (slot->startedAt < chosen->startedAt)
                chosen = slot.get();
        }
    }
    chosen->active = true;
    chosen->startedAt = app::NowMs();
    chosen->center = point;
    chosen->buttonDown = button;
    chosen->color = color;
    chosen->Render();
    chosen->PresentAt(point.x - size_ / 2, point.y - size_ / 2);
    if (!chosen->IsVisible())
        chosen->ShowNoActivate();
}

bool ClickRipples::NeedsFrame() const
{
    for (const auto& slot : slots_)
    {
        if (slot->active)
            return true;
    }
    return false;
}

void ClickRipples::AppendVisibleWindows(std::vector<HWND>& windows) const
{
    for (const auto& slot : slots_)
    {
        if (slot->IsVisible() && slot->hwnd())
            windows.push_back(slot->hwnd());
    }
}

void ClickRipples::Tick(uint64_t now)
{
    for (auto& slot : slots_)
    {
        if (!slot->active)
            continue;
        if (now >= slot->startedAt + kLifetimeMs)
        {
            slot->active = false;
            slot->Hide();
            continue;
        }
        slot->Render();
        slot->PresentAt(slot->center.x - size_ / 2, slot->center.y - size_ / 2);
    }
}
