#include "effects/key_overlay.h"

#include <algorithm>
#include <cmath>

namespace
{
float Clamp01(float value)
{
    return (std::max)(0.0f, (std::min)(1.0f, value));
}

float EaseOutCubic(float t)
{
    t = Clamp01(t);
    const float inv = 1.0f - t;
    return 1.0f - inv * inv * inv;
}

constexpr wchar_t kWindowClass[] = L"ZaYuCursorHalo.Keys";
constexpr float kWindowPadX = 12.0f;
constexpr float kWindowPadY = 10.0f;
constexpr float kBottomMarginDip = 24.0f;
constexpr float kTopMarginDip = 12.0f;
constexpr float kFollowOffsetDip = 26.0f;
constexpr float kPlacementAlpha = 0.62f;
} // namespace

KeyOverlay::~KeyOverlay()
{
    Destroy();
}

bool KeyOverlay::Create(HINSTANCE instance)
{
    instance_ = instance;
    if (!caps_.Initialize())
        return false;
    if (!LayeredWindow::Create(
            instance,
            kWindowClass,
            WS_EX_TOPMOST | WS_EX_TRANSPARENT | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
            32,
            32,
            L"ZaYuCursorHalo keys"))
    {
        caps_.Release();
        return false;
    }
    return true;
}

void KeyOverlay::Destroy()
{
    LayeredWindow::Destroy();
    caps_.Release();
    core_.Reset();
    animations_.clear();
    placementMode_ = false;
    enabled_ = false;
    followAnchorValid_ = false;
    yAnimating_ = false;
}

void KeyOverlay::HideRows()
{
    if (visible_)
        Hide();
    animations_.clear();
    followAnchorValid_ = false;
    yAnimating_ = false;
}

void KeyOverlay::Configure(const AppSettings& settings)
{
    const bool positionChanged = position_ != settings.keyPosition ||
        customX_ != settings.keyCustomX || customY_ != settings.keyCustomY;
    coreConfig_.showLetterKeys = settings.showLetterKeys;
    coreConfig_.stack = settings.keyStack;
    coreConfig_.delayMs = static_cast<uint32_t>(ClampKeyDelay(settings.keyDelayMs));
    coreConfig_.stackDelayMs = static_cast<uint32_t>((std::max)(0, (std::min)(3000, settings.keyStackDelayMs)));
    core_.Configure(coreConfig_);
    style_ = KeyStyleFromSettings(settings);
    position_ = settings.keyPosition;
    customX_ = settings.keyCustomX;
    customY_ = settings.keyCustomY;
    keyScale_ = app::SystemScale() * static_cast<float>((std::max)(70, (std::min)(150, settings.keyScalePercent))) / 100.0f;
    if (positionChanged)
    {
        followAnchorValid_ = false;
        animations_.clear();
    }
    if (position_ == KeyPosition::Custom && !settings.keyCustomSet)
        position_ = KeyPosition::Bottom;
    if (IsCreated() && !placementMode_ && enabled_ && core_.HasRows())
        RenderNow(app::NowMs());
}

void KeyOverlay::SetEnabled(bool enabled)
{
    if (enabled_ == enabled)
        return;
    enabled_ = enabled;
    if (!enabled_)
    {
        core_.Reset();
        HideRows();
    }
}

bool KeyOverlay::NeedsFrame(uint64_t now) const
{
    if (placementMode_)
        return true;
    return yAnimating_ || core_.NeedsFrame(now);
}

void KeyOverlay::OnKey(UINT vk, bool down, uint64_t now)
{
    if (!enabled_ || placementMode_)
        return;
    const bool changed = down ? core_.KeyDown(vk, now) : core_.KeyUp(vk, now);
    if (changed)
        RenderNow(now);
}

bool KeyOverlay::Reconcile(uint64_t now)
{
    if (!enabled_ || placementMode_ || !core_.HasRows())
        return false;
    clock_ = now;
    const bool changed = core_.Reconcile(
        [this](UINT vk) { return AnyAsyncKeyDown(vk); },
        now);
    if (changed)
        RenderNow(now);
    return changed;
}

bool KeyOverlay::AnyAsyncKeyDown(UINT vk)
{
    if (vk == 0)
        return false;
    return (GetAsyncKeyState(static_cast<int>(vk)) & 0x8000) != 0;
}

RECT KeyOverlay::WorkAreaForWindow(HWND foreground)
{
    HMONITOR monitor = nullptr;
    if (foreground && IsWindow(foreground))
        monitor = MonitorFromWindow(foreground, MONITOR_DEFAULTTONEAREST);
    if (!monitor)
        monitor = MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTONEAREST);
    MONITORINFO info = {};
    info.cbSize = sizeof(info);
    if (monitor && GetMonitorInfoW(monitor, &info))
        return info.rcWork;
    RECT fallback = {0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN)};
    return fallback;
}

RECT KeyOverlay::WorkAreaForPoint(POINT point)
{
    HMONITOR monitor = MonitorFromPoint(point, MONITOR_DEFAULTTONEAREST);
    MONITORINFO info = {};
    info.cbSize = sizeof(info);
    if (monitor && GetMonitorInfoW(monitor, &info))
        return info.rcWork;
    return WorkAreaForWindow(nullptr);
}

void KeyOverlay::Tick(uint64_t now)
{
    if (!IsCreated())
        return;
    clock_ = now;
    if (placementMode_)
    {
        RenderNow(now);
        return;
    }
    if (!enabled_)
        return;
    const bool changed = core_.Tick(now);
    if (changed || core_.NeedsFrame(now) || yAnimating_)
        RenderNow(now);
    else if (core_.HasRows() && !visible_)
        RenderNow(now);
}

void KeyOverlay::RenderNow(uint64_t now)
{
    if (!IsCreated())
        return;
    clock_ = now;
    Render();
}

bool KeyOverlay::BeginPlacement()
{
    if (!IsCreated() || !enabled_)
    {
        // Placement previews must still work when key display is disabled.
        if (!IsCreated())
            return false;
    }
    placementMode_ = true;
    core_.Reset();
    animations_.clear();
    followAnchorValid_ = false;
    yAnimating_ = false;
    RenderNow(app::NowMs());
    return true;
}

void KeyOverlay::EndPlacement()
{
    placementMode_ = false;
    core_.Reset();
    HideRows();
    if (IsCreated())
        InvalidateRect(hwnd_, nullptr, FALSE);
}

void KeyOverlay::RenderPlacement()
{
    const std::vector<std::wstring> labels = {L"Ctrl", L"S"};
    KeyStyle style = style_;
    const std::vector<float> widths = caps_.Measure(labels, keyScale_, style);
    const float rowWidth = KeycapRenderer::RowWidth(widths, keyScale_);
    const float capHeight = KeycapRenderer::CapHeight(keyScale_);
    const int width = static_cast<int>(std::ceil(rowWidth + 2.0f * kWindowPadX * keyScale_));
    const int height = static_cast<int>(std::ceil(capHeight + 2.0f * kWindowPadY * keyScale_));
    if (!EnsureSurface(width, height))
        return;
    Gdiplus::Graphics graphics(surface_.bitmap());
    graphics.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
    graphics.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
    graphics.SetTextRenderingHint(Gdiplus::TextRenderingHintAntiAliasGridFit);
    graphics.Clear(Gdiplus::Color(0, 0, 0, 0));
    style.opacity *= kPlacementAlpha;
    caps_.DrawRow(
        graphics,
        labels,
        widths,
        (static_cast<float>(width) - rowWidth) * 0.5f,
        kWindowPadY * keyScale_,
        keyScale_,
        style,
        1.0f);
    POINT cursor = {};
    GetCursorPos(&cursor);
    const int x = cursor.x - width / 2;
    const int y = cursor.y - height / 2;
    PresentAt(x, y);
    if (!visible_)
        ShowNoActivate();
}

void KeyOverlay::Render()
{
    if (!IsCreated())
        return;
    if (placementMode_)
    {
        RenderPlacement();
        return;
    }
    const uint64_t now = clock_ ? clock_ : app::NowMs();
    const std::vector<KeyDisplayRow>& rows = core_.Rows();
    if (rows.empty())
    {
        HideRows();
        return;
    }

    struct RowView
    {
        const KeyDisplayRow* row = nullptr;
        std::vector<float> widths;
        float rowWidth = 0.0f;
        float alpha = 0.0f;
        float enter = 0.0f;
        float targetY = 0.0f;
    };
    std::vector<RowView> views;
    views.reserve(rows.size());
    float maxRowWidth = 0.0f;
    for (const KeyDisplayRow& row : rows)
    {
        RowView view;
        view.row = &row;
        view.widths = caps_.Measure(row.labels, keyScale_, style_);
        view.rowWidth = KeycapRenderer::RowWidth(view.widths, keyScale_);
        maxRowWidth = (std::max)(maxRowWidth, view.rowWidth);
        const float enterElapsed = static_cast<float>(now > row.bornAt ? now - row.bornAt : 0);
        view.enter = Clamp01(enterElapsed / static_cast<float>(KeyDisplayCore::kEnterMs));
        float exitAlpha = 1.0f;
        if (!row.active)
        {
            const uint64_t fadeStart = row.expireAt;
            const float fadeElapsed = now > fadeStart ? static_cast<float>(now - fadeStart) : 0.0f;
            exitAlpha = Clamp01(1.0f - fadeElapsed / static_cast<float>(KeyDisplayCore::kFadeMs));
        }
        view.alpha = view.enter * exitAlpha;
        views.push_back(std::move(view));
    }

    const float scale = keyScale_;
    const float capHeight = KeycapRenderer::CapHeight(scale);
    const float pitch = KeycapRenderer::RowPitch(scale);
    const float padX = kWindowPadX * scale;
    const float padY = kWindowPadY * scale;
    const size_t slotCount = coreConfig_.stack ? KeyDisplayCore::kMaxRows : 1;
    const int width = static_cast<int>(std::ceil(maxRowWidth + padX * 2.0f));
    const int height = static_cast<int>(std::ceil(pitch * static_cast<float>(slotCount) + padY * 2.0f));
    if (width < 8 || height < 8)
    {
        HideRows();
        return;
    }

    RECT work = {};
    bool topAligned = false;
    int windowX = 0;
    int windowY = 0;
    const HWND foreground = GetForegroundWindow();
    switch (position_)
    {
    case KeyPosition::Top:
        work = WorkAreaForWindow(foreground);
        topAligned = true;
        windowX = (work.left + work.right) / 2 - width / 2;
        windowY = work.top + static_cast<int>(std::lround(kTopMarginDip * scale));
        break;
    case KeyPosition::FollowCursor:
    {
        if (!followAnchorValid_)
        {
            if (!GetCursorPos(&followAnchor_))
                followAnchor_ = POINT{(work.left + work.right) / 2, (work.top + work.bottom) / 2};
            followAnchorValid_ = true;
        }
        work = WorkAreaForPoint(followAnchor_);
        topAligned = true;
        windowX = followAnchor_.x - width / 2;
        windowY = followAnchor_.y + static_cast<int>(std::lround(kFollowOffsetDip * scale));
        break;
    }
    case KeyPosition::Custom:
    {
        const POINT anchor = {customX_, customY_};
        work = WorkAreaForPoint(anchor);
        topAligned = false;
        windowX = customX_ - width / 2;
        const int bottom = customY_ + static_cast<int>(std::lround(capHeight * 0.5f + padY));
        windowY = bottom - height;
        break;
    }
    case KeyPosition::Bottom:
    default:
        work = WorkAreaForWindow(foreground);
        topAligned = false;
        windowX = (work.left + work.right) / 2 - width / 2;
        windowY = work.bottom - static_cast<int>(std::lround(kBottomMarginDip * scale)) - height;
        break;
    }

    const int minX = work.left;
    const int maxX = (std::max)(work.left, work.right - width);
    const int minY = work.top;
    const int maxY = (std::max)(work.top, work.bottom - height);
    windowX = (std::max)(minX, (std::min)(maxX, windowX));
    windowY = (std::max)(minY, (std::min)(maxY, windowY));

    const size_t count = views.size();
    for (size_t i = 0; i < count; ++i)
    {
        if (topAligned)
            views[i].targetY = padY + static_cast<float>(i) * pitch;
        else
            views[i].targetY = static_cast<float>(height) - padY - capHeight - static_cast<float>(count - 1 - i) * pitch;
    }

    bool moving = false;
    if (coreConfig_.stack)
    {
        std::unordered_map<uint64_t, RowAnimation> next;
        for (size_t i = 0; i < count; ++i)
        {
            RowView& view = views[i];
            const uint64_t id = view.row->id;
            auto existing = animations_.find(id);
            RowAnimation animation;
            if (existing != animations_.end())
            {
                animation = existing->second;
                const float dt = static_cast<float>((now > animation.lastMs ? now - animation.lastMs : 0)) / 1000.0f;
                if (dt > 0.0f)
                {
                    const float factor = 1.0f - std::exp(-(std::min)(0.05f, dt) * 20.0f);
                    animation.y += (view.targetY - animation.y) * factor;
                    if (std::fabs(view.targetY - animation.y) < 0.2f)
                        animation.y = view.targetY;
                }
                animation.lastMs = now;
            }
            else
            {
                animation.y = view.targetY + 10.0f * scale;
                animation.lastMs = now;
            }
            if (std::fabs(view.targetY - animation.y) > 0.25f)
                moving = true;
            next[id] = animation;
        }
        animations_.swap(next);
        yAnimating_ = moving;
    }
    else
    {
        if (!animations_.empty())
            animations_.clear();
        yAnimating_ = false;
    }

    if (!EnsureSurface(width, height))
        return;
    Gdiplus::Graphics graphics(surface_.bitmap());
    graphics.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
    graphics.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
    graphics.SetTextRenderingHint(Gdiplus::TextRenderingHintAntiAliasGridFit);
    graphics.Clear(Gdiplus::Color(0, 0, 0, 0));

    for (size_t i = 0; i < count; ++i)
    {
        RowView& view = views[i];
        if (view.alpha <= 0.004f)
            continue;
        float y = view.targetY;
        if (coreConfig_.stack)
        {
            const auto found = animations_.find(view.row->id);
            if (found != animations_.end())
                y = found->second.y;
        }
        const float enterOffset = (1.0f - EaseOutCubic(view.enter)) * 10.0f * scale;
        y += enterOffset;
        const float x = (static_cast<float>(width) - view.rowWidth) * 0.5f;
        caps_.DrawRow(graphics, view.row->labels, view.widths, x, y, scale, style_, view.alpha);
    }

    PresentAt(windowX, windowY);
    if (!visible_)
        ShowNoActivate();
}
