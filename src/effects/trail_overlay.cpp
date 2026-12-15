#include "effects/trail_overlay.h"

#include "core/trail_raster.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace
{
constexpr wchar_t kWindowClass[] = L"ZaYuCursorHalo.Trail";
constexpr float kTrailLengthDip = 260.0f;
constexpr float kTrailBaseWidthDip = 5.5f;
constexpr float kGlowRadiusDip = 9.0f;
constexpr uint64_t kFadeWindowMs = 180;

float Distance(POINT a, POINT b)
{
    const float dx = static_cast<float>(a.x - b.x);
    const float dy = static_cast<float>(a.y - b.y);
    return std::sqrt(dx * dx + dy * dy);
}
} // namespace

TrailOverlay::~TrailOverlay()
{
    Destroy();
}

bool TrailOverlay::Create(HINSTANCE instance)
{
    return LayeredWindow::Create(
        instance,
        kWindowClass,
        WS_EX_TOPMOST | WS_EX_TRANSPARENT | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
        32,
        32,
        L"ZaYuCursorHalo trail");
}

void TrailOverlay::Destroy()
{
    LayeredWindow::Destroy();
    samples_.clear();
    hasCursor_ = false;
    enabled_ = false;
}

void TrailOverlay::Configure(const AppSettings& settings)
{
    const bool wasEnabled = enabled_;
    enabled_ = settings.trailEnabled;
    scale_ = app::SystemScale();
    lengthPercent_ = (std::max)(50, (std::min)(200, settings.trailLengthPercent));
    lifetimeMs_ = (std::max)(100, (std::min)(1200, settings.trailLifetimeMs));
    smoothness_ = (std::max)(0, (std::min)(100, settings.trailSmoothness));
    widthPercent_ = (std::max)(50, (std::min)(200, settings.trailWidthPercent));
    opacityPercent_ = (std::max)(10, (std::min)(100, settings.trailOpacityPercent));
    glowPercent_ = (std::max)(0, (std::min)(100, settings.trailGlowPercent));
    colorAuto_ = settings.trailColorAuto;
    colorRgb_ = settings.trailColorRgb;
    accentRgb_ = settings.accentRgb;
    if (!enabled_)
    {
        Reset();
        if (visible_)
            Hide();
        return;
    }
    if (!wasEnabled)
    {
        samples_.clear();
        // Keep a baseline cursor position so the very first movement after
        // enabling is sampled immediately instead of being swallowed as the
        // one-frame baseline.
        hasCursor_ = GetCursorPos(&lastCursor_) != FALSE;
        lastMoveAt_ = app::NowMs();
        if (visible_)
            Hide();
    }
}

void TrailOverlay::Reset()
{
    samples_.clear();
    hasCursor_ = false;
    lastMoveAt_ = 0;
}

uint64_t TrailOverlay::LifetimeMs() const
{
    return static_cast<uint64_t>(lifetimeMs_);
}

bool TrailOverlay::NeedsFrame(uint64_t now) const
{
    if (!enabled_ || samples_.empty())
        return false;
    return now < lastMoveAt_ + LifetimeMs();
}

void TrailOverlay::Render()
{
    // Update() writes the software-rasterized premultiplied BGRA surface
    // directly. This method exists to satisfy the window base class.
}

void TrailOverlay::Update(uint64_t now, POINT cursor)
{
    if (!enabled_ || !IsCreated())
        return;

    if (!hasCursor_)
    {
        lastCursor_ = cursor;
        hasCursor_ = true;
        lastMoveAt_ = now;
        return;
    }
    if (cursor.x != lastCursor_.x || cursor.y != lastCursor_.y)
    {
        if (samples_.empty() || Distance(samples_.back().point, cursor) >= 0.75f)
            samples_.push_back(Sample{cursor, now});
        lastCursor_ = cursor;
        lastMoveAt_ = now;
    }

    const uint64_t lifetime = LifetimeMs();
    const uint64_t idle = now >= lastMoveAt_ ? now - lastMoveAt_ : 0;
    if (samples_.empty())
    {
        if (visible_)
            Hide();
        return;
    }
    if (idle >= lifetime)
    {
        // Drop the samples but keep the current cursor as the baseline. The
        // next movement then starts a trail on its first frame.
        samples_.clear();
        lastMoveAt_ = now;
        if (visible_)
            Hide();
        return;
    }

    const uint64_t fadeStart = lifetime > kFadeWindowMs ? lifetime - kFadeWindowMs : 0;
    float fade = 1.0f;
    if (idle > fadeStart)
        fade = 1.0f - static_cast<float>(idle - fadeStart) / static_cast<float>(kFadeWindowMs);
    fade = (std::max)(0.0f, (std::min)(1.0f, fade));

    while (!samples_.empty() && now > samples_.front().time + lifetime)
        samples_.pop_front();
    if (samples_.empty())
    {
        if (visible_)
            Hide();
        return;
    }
    if (samples_.size() > 256)
        samples_.erase(samples_.begin(), samples_.end() - 256);

    // Cap trail length by walking distance, preserving the newest end.
    const float maxLength = kTrailLengthDip * scale_ * static_cast<float>(lengthPercent_) / 100.0f;
    float pathLength = 0.0f;
    for (size_t i = 1; i < samples_.size(); ++i)
        pathLength += Distance(samples_[i - 1].point, samples_[i].point);
    while (samples_.size() > 2 && pathLength > maxLength)
    {
        pathLength -= Distance(samples_[0].point, samples_[1].point);
        samples_.pop_front();
    }

    std::vector<trail::Point> points;
    points.reserve(samples_.size() + 1);
    for (const Sample& sample : samples_)
        points.push_back(trail::Point{static_cast<float>(sample.point.x), static_cast<float>(sample.point.y)});
    if (Distance(samples_.back().point, cursor) >= 0.1f)
        points.push_back(trail::Point{static_cast<float>(cursor.x), static_cast<float>(cursor.y)});

    trail::Params params;
    params.coreWidth = kTrailBaseWidthDip * scale_ * static_cast<float>(widthPercent_) / 100.0f;
    params.glowRadius = kGlowRadiusDip * scale_ * static_cast<float>(glowPercent_) / 100.0f;
    params.opacity = static_cast<float>(opacityPercent_) / 100.0f * fade;
    params.smoothness = static_cast<float>(smoothness_) / 100.0f;
    params.color = app::Rgb(colorAuto_ ? accentRgb_ : colorRgb_);

    RECT clip = {};
    clip.left = GetSystemMetrics(SM_XVIRTUALSCREEN);
    clip.top = GetSystemMetrics(SM_YVIRTUALSCREEN);
    clip.right = clip.left + GetSystemMetrics(SM_CXVIRTUALSCREEN);
    clip.bottom = clip.top + GetSystemMetrics(SM_CYVIRTUALSCREEN);
    const trail::Bitmap bitmap = trail::Rasterize(points, params, &clip);
    if (bitmap.Empty())
    {
        if (visible_)
            Hide();
        return;
    }
    if (!EnsureSurface(bitmap.width, bitmap.height))
        return;
    std::memcpy(surface_.bits(), bitmap.pixels.data(), bitmap.pixels.size());
    PresentAt(bitmap.left, bitmap.top);
    if (!visible_)
        ShowNoActivate();
}
