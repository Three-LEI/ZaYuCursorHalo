#include "effects/timer_widget.h"

#include "core/base.h"
#include "resource.h"

#include <windowsx.h>

#include <algorithm>
#include <cmath>
#include <cwchar>

namespace
{
constexpr wchar_t kWindowClass[] = L"ZaYuCursorHalo.Timer";
constexpr UINT_PTR kTickTimer = 1;
constexpr UINT kTickIntervalMs = 200;
constexpr UINT kMenuMark = 200;
constexpr UINT kMenuReset = 201;
constexpr UINT kMenuUp = 1;
constexpr UINT kMenuPresetBase = 100;
const int kPresets[] = {5, 10, 15, 25, 45, 60};

app::Rgba Alpha(app::Rgba color, float alpha)
{
    color.a = static_cast<uint8_t>(std::lround((std::max)(0.0f, (std::min)(1.0f, alpha * 255.0f))));
    return color;
}

std::wstring TwoDigits(int value)
{
    wchar_t buffer[16] = {};
    swprintf_s(buffer, L"%02d", (std::max)(0, (std::min)(99, value)));
    return buffer;
}
} // namespace

TimerWidget::~TimerWidget()
{
    Destroy();
}

bool TimerWidget::LoadFont()
{
    if (fontCollection_)
        return familyCount_ > 0;
    HRSRC resource = FindResourceW(instance_, MAKEINTRESOURCEW(IDR_TIMER_FONT), RT_RCDATA);
    if (resource)
    {
        HGLOBAL loaded = LoadResource(instance_, resource);
        const DWORD size = SizeofResource(instance_, resource);
        const void* data = loaded ? LockResource(loaded) : nullptr;
        if (data && size)
        {
            const uint8_t* first = static_cast<const uint8_t*>(data);
            fontBytes_.assign(first, first + size);
            fontCollection_ = new Gdiplus::PrivateFontCollection();
            if (fontCollection_->AddMemoryFont(fontBytes_.data(), static_cast<INT>(fontBytes_.size())) == Gdiplus::Ok)
            {
                const INT count = fontCollection_->GetFamilyCount();
                if (count > 0)
                {
                    families_.reset(new Gdiplus::FontFamily[count]);
                    INT found = 0;
                    if (fontCollection_->GetFamilies(count, families_.get(), &found) == Gdiplus::Ok && found > 0)
                        familyCount_ = found;
                    else
                        families_.reset();
                }
            }
        }
    }
    return familyCount_ > 0;
}

bool TimerWidget::Create(HINSTANCE instance, TimerHost* host)
{
    instance_ = instance;
    host_ = host;
    LoadFont();
    if (!LayeredWindow::Create(
            instance,
            kWindowClass,
            WS_EX_TOPMOST | WS_EX_TOOLWINDOW,
            32,
            32,
            L"ZaYuCursorHalo timer"))
    {
        return false;
    }
    scale_ = app::SystemScale();
    return true;
}

void TimerWidget::Destroy()
{
    if (hwnd_)
        KillTimer(hwnd_, kTickTimer);
    LayeredWindow::Destroy();
    delete fontCollection_;
    fontCollection_ = nullptr;
    families_.reset();
    familyCount_ = 0;
    fontBytes_.clear();
    running_ = false;
    dragging_ = false;
    enabled_ = false;
}

void TimerWidget::PaintDigits(
    Gdiplus::Graphics& graphics,
    const Gdiplus::RectF& rect,
    const std::wstring& text,
    float pixelSize,
    app::Rgba color) const
{
    std::unique_ptr<Gdiplus::Font> font;
    if (families_ && familyCount_ > 0)
    {
        font.reset(new Gdiplus::Font(&families_[0], pixelSize, Gdiplus::FontStyleRegular, Gdiplus::UnitPixel));
        if (font->GetLastStatus() != Gdiplus::Ok)
            font.reset();
    }
    if (!font)
        font.reset(new Gdiplus::Font(L"Consolas", pixelSize, Gdiplus::FontStyleBold, Gdiplus::UnitPixel));
    draw::Text(graphics, text, *font, rect, color, draw::TextAlign::Center);
}

void TimerWidget::DefaultPosition()
{
    MONITORINFO info = {};
    info.cbSize = sizeof(info);
    HMONITOR monitor = MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTONEAREST);
    if (!GetMonitorInfoW(monitor, &info))
    {
        x_ = 24;
        y_ = 24;
        return;
    }
    const int margin = static_cast<int>(std::lround(24.0f * scale_));
    x_ = info.rcWork.right - width_ - margin;
    y_ = info.rcWork.bottom - height_ - margin;
    x_ = (std::max)(static_cast<int>(info.rcWork.left), x_);
    y_ = (std::max)(static_cast<int>(info.rcWork.top), y_);
}

void TimerWidget::ClampToWorkArea()
{
    MONITORINFO info = {};
    info.cbSize = sizeof(info);
    HMONITOR monitor = MonitorFromPoint(POINT{x_ + width_ / 2, y_ + height_ / 2}, MONITOR_DEFAULTTONEAREST);
    if (!GetMonitorInfoW(monitor, &info))
        return;
    const int maxX = (std::max)(static_cast<int>(info.rcWork.left), static_cast<int>(info.rcWork.right) - width_);
    const int maxY = (std::max)(static_cast<int>(info.rcWork.top), static_cast<int>(info.rcWork.bottom) - height_);
    x_ = (std::max)(static_cast<int>(info.rcWork.left), (std::min)(maxX, x_));
    y_ = (std::max)(static_cast<int>(info.rcWork.top), (std::min)(maxY, y_));
}

void TimerWidget::RebuildLayout(bool keepCenter)
{
    if (!hwnd_)
        return;
    const float oldScale = scale_;
    scale_ = app::SystemScale();
    const int oldWidth = width_;
    const int oldHeight = height_;

    const float s = scale_;
    const float capsuleHeight = 38.0f * s;
    const float margin = 8.0f * s;
    const float padding = 8.0f * s;
    const float gripWidth = 10.0f * s;
    const float buttonSize = 24.0f * s;
    const float gap = 5.0f * s;
    const float textGap = 6.0f * s;

    timeFontPx_ = 20.0f * s;
    Gdiplus::Bitmap scratch(4, 4, PixelFormat32bppPARGB);
    Gdiplus::Graphics scratchGraphics(&scratch);
    const std::wstring pattern = showHours_ ? L"00:00:00" : L"00:00";
    std::unique_ptr<Gdiplus::Font> measureFont;
    if (families_ && familyCount_ > 0)
    {
        measureFont.reset(new Gdiplus::Font(&families_[0], timeFontPx_, Gdiplus::FontStyleRegular, Gdiplus::UnitPixel));
        if (measureFont->GetLastStatus() != Gdiplus::Ok)
            measureFont.reset();
    }
    if (!measureFont)
        measureFont.reset(new Gdiplus::Font(L"Consolas", timeFontPx_, Gdiplus::FontStyleBold, Gdiplus::UnitPixel));
    // GDI+ DrawString adds a little horizontal padding around the measured
    // width. DSEG7 in particular clipped its final digit when only 4 px were
    // reserved, so keep a comfortable margin around the measured layout.
    timeWidth_ = std::ceil(draw::MeasureText(scratchGraphics, pattern, *measureFont, 10000.0f, false).Width) + 18.0f * s;

    segmentWidth_ = marks_.empty() ? 0.0f : 82.0f * s;
    const float contentWidth = padding * 2.0f + gripWidth + gap + buttonSize * 3.0f + gap * 2.0f +
        textGap + timeWidth_ + (marks_.empty() ? 0.0f : gap + segmentWidth_);
    const int newWidth = static_cast<int>(std::ceil(contentWidth + margin * 2.0f));
    const int newHeight = static_cast<int>(std::ceil(capsuleHeight + margin * 2.0f));
    width_ = newWidth;
    height_ = newHeight;
    if (positionSet_ && oldWidth > 0 && oldHeight > 0 && (newWidth != oldWidth || newHeight != oldHeight) &&
        (keepCenter || std::fabs(oldScale - scale_) > 0.0001f))
    {
        x_ -= (newWidth - oldWidth) / 2;
        y_ -= (newHeight - oldHeight) / 2;
    }

    capsuleRect_ = {
        static_cast<LONG>(margin),
        static_cast<LONG>(margin),
        static_cast<LONG>(margin + contentWidth),
        static_cast<LONG>(margin + capsuleHeight),
    };
    float left = margin + padding;
    gripRect_ = {
        static_cast<LONG>(left),
        static_cast<LONG>(margin + (capsuleHeight - buttonSize) * 0.5f),
        static_cast<LONG>(left + gripWidth),
        static_cast<LONG>(margin + (capsuleHeight + buttonSize) * 0.5f),
    };
    left += gripWidth + gap;
    const auto buttonRect = [&](float x) {
        RECT rect;
        rect.left = static_cast<LONG>(x);
        rect.top = static_cast<LONG>(margin + (capsuleHeight - buttonSize) * 0.5f);
        rect.right = static_cast<LONG>(x + buttonSize);
        rect.bottom = static_cast<LONG>(rect.top + buttonSize);
        return rect;
    };
    playRect_ = buttonRect(left);
    left += buttonSize + gap;
    resetRect_ = buttonRect(left);
    left += buttonSize + gap;
    markRect_ = buttonRect(left);
    left += buttonSize + textGap;
    timeRect_ = {
        static_cast<LONG>(left),
        static_cast<LONG>(margin),
        static_cast<LONG>(left + timeWidth_),
        static_cast<LONG>(margin + capsuleHeight),
    };
    left += timeWidth_;
    segmentRect_ = {};
    if (!marks_.empty())
    {
        left += gap;
        segmentRect_ = {
            static_cast<LONG>(left),
            static_cast<LONG>(margin),
            static_cast<LONG>(left + segmentWidth_),
            static_cast<LONG>(margin + capsuleHeight),
        };
    }

    if (!positionSet_)
        DefaultPosition();
    ClampToWorkArea();
    EnsureSurface(width_, height_);
}

void TimerWidget::Render()
{
    if (!surface_.Valid())
        return;
    const Palette palette = MakePalette(dark_);
    const app::Rgba accent = app::Rgb(accentRgb_);
    Gdiplus::Graphics graphics(surface_.bitmap());
    graphics.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
    graphics.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
    graphics.SetTextRenderingHint(Gdiplus::TextRenderingHintAntiAliasGridFit);
    graphics.Clear(Gdiplus::Color(0, 0, 0, 0));

    const float s = scale_;
    const Gdiplus::RectF capsule(
        static_cast<float>(capsuleRect_.left),
        static_cast<float>(capsuleRect_.top),
        static_cast<float>(capsuleRect_.right - capsuleRect_.left),
        static_cast<float>(capsuleRect_.bottom - capsuleRect_.top));
    draw::SoftShadow(graphics, capsule, capsule.Height * 0.5f, 4.0f * s, 2.0f * s, dark_ ? 110 : 46, 6);
    const app::Rgba background = dark_ ? app::Rgb(0x1B202A) : app::Rgb(0xF9FAFE);
    const app::Rgba border = dark_ ? app::Rgb(0x303849) : app::Rgb(0xDCE2EE);
    draw::FillRoundRect(graphics, capsule, capsule.Height * 0.5f, background);
    draw::StrokeRoundRect(graphics, capsule, capsule.Height * 0.5f, border, (std::max)(1.0f, s));

    // Grip dots.
    const app::Rgba gripColor = Alpha(palette.muted, 0.75f);
    const float gripCenterX = (gripRect_.left + gripRect_.right) * 0.5f;
    const float gripCenterY = (gripRect_.top + gripRect_.bottom) * 0.5f;
    for (int row = -1; row <= 1; ++row)
    {
        for (int column = -1; column <= 1; ++column)
        {
            const float dotX = gripCenterX + (column == -1 ? -2.2f * s : 2.2f * s);
            const float dotY = gripCenterY + static_cast<float>(row) * 5.2f * s;
            draw::FillCircle(graphics, dotX, dotY, 1.55f * s, gripColor);
        }
    }

    const app::Rgba textColor = palette.text;
    const app::Rgba muted = palette.muted;
    const auto fillButton = [&](const RECT& rect, bool accentFill, bool hovered) {
        const float cx = (rect.left + rect.right) * 0.5f;
        const float cy = (rect.top + rect.bottom) * 0.5f;
        const float radius = (rect.right - rect.left) * 0.5f;
        if (accentFill)
            draw::FillCircle(graphics, cx, cy, radius, hovered ? app::Mix(accent, app::Rgb(0xFFFFFF), 0.15f) : accent);
        else if (hovered)
            draw::FillCircle(graphics, cx, cy, radius, palette.hover);
    };
    const auto drawPlayIcon = [&](const RECT& rect, app::Rgba color) {
        const float cx = (rect.left + rect.right) * 0.5f + 1.2f * s;
        const float cy = (rect.top + rect.bottom) * 0.5f;
        Gdiplus::PointF points[3] = {
            Gdiplus::PointF(cx - 3.2f * s, cy - 5.2f * s),
            Gdiplus::PointF(cx + 5.0f * s, cy),
            Gdiplus::PointF(cx - 3.2f * s, cy + 5.2f * s),
        };
        Gdiplus::SolidBrush brush(draw::ToGp(color));
        graphics.FillPolygon(&brush, points, 3);
    };
    const auto drawPauseIcon = [&](const RECT& rect, app::Rgba color) {
        const float cx = (rect.left + rect.right) * 0.5f;
        const float cy = (rect.top + rect.bottom) * 0.5f;
        draw::FillRoundRect(graphics, Gdiplus::RectF(cx - 5.0f * s, cy - 5.2f * s, 3.4f * s, 10.4f * s), 1.4f * s, color);
        draw::FillRoundRect(graphics, Gdiplus::RectF(cx + 1.6f * s, cy - 5.2f * s, 3.4f * s, 10.4f * s), 1.4f * s, color);
    };
    const auto drawResetIcon = [&](const RECT& rect, app::Rgba color) {
        const float cx = (rect.left + rect.right) * 0.5f;
        const float cy = (rect.top + rect.bottom) * 0.5f;
        // Geometry from the supplied 48x48 SVG: an almost full clockwise
        // circular arrow with a clean corner arrowhead at the upper right.
        const float iconSize = 19.0f * s;
        const float k = iconSize / 48.0f;
        const float ox = cx - 24.0f * k;
        const float oy = cy - 24.0f * k;
        Gdiplus::GraphicsPath path;
        auto addBezier = [&](float x1, float y1, float x2, float y2,
                             float x3, float y3, float x4, float y4) {
            path.AddBezier(ox + x1 * k, oy + y1 * k, ox + x2 * k, oy + y2 * k,
                           ox + x3 * k, oy + y3 * k, ox + x4 * k, oy + y4 * k);
        };
        auto addLine = [&](float x1, float y1, float x2, float y2) {
            path.AddLine(ox + x1 * k, oy + y1 * k, ox + x2 * k, oy + y2 * k);
        };
        path.StartFigure();
        addBezier(36.7279f, 36.7279f, 33.4706f, 39.9853f, 28.9706f, 42.0f, 24.0f, 42.0f);
        addBezier(24.0f, 42.0f, 14.0589f, 42.0f, 6.0f, 33.9411f, 6.0f, 24.0f);
        addBezier(6.0f, 24.0f, 6.0f, 14.0589f, 14.0589f, 6.0f, 24.0f, 6.0f);
        addBezier(24.0f, 6.0f, 28.9706f, 6.0f, 33.4706f, 8.01472f, 36.7279f, 11.2721f);
        addBezier(36.7279f, 11.2721f, 38.3859f, 12.9301f, 42.0f, 17.0f, 42.0f, 17.0f);
        path.StartFigure();
        addLine(42.0f, 8.0f, 42.0f, 17.0f);
        addLine(42.0f, 17.0f, 33.0f, 17.0f);

        Gdiplus::Pen pen(draw::ToGp(color), (std::max)(1.2f, 3.0f * k));
        pen.SetStartCap(Gdiplus::LineCapRound);
        pen.SetEndCap(Gdiplus::LineCapRound);
        pen.SetLineJoin(Gdiplus::LineJoinRound);
        graphics.DrawPath(&pen, &path);
    };
    const auto drawMarkIcon = [&](const RECT& rect, app::Rgba color) {
        const float cx = (rect.left + rect.right) * 0.5f;
        const float top = rect.top + 5.5f * s;
        const float bottom = rect.bottom - 5.5f * s;
        draw::DrawLine(graphics, cx - 3.5f * s, top, cx - 3.5f * s, bottom, color, (std::max)(1.4f, 1.8f * s));
        Gdiplus::PointF points[3] = {
            Gdiplus::PointF(cx - 2.8f * s, top + 1.0f * s),
            Gdiplus::PointF(cx + 5.0f * s, top + 4.0f * s),
            Gdiplus::PointF(cx - 2.8f * s, top + 7.4f * s),
        };
        Gdiplus::SolidBrush brush(draw::ToGp(color));
        graphics.FillPolygon(&brush, points, 3);
    };

    fillButton(playRect_, true, hoveredButton_ == 1);
    const app::Rgba onAccent = ContrastText(accent);
    if (running_)
        drawPauseIcon(playRect_, onAccent);
    else
        drawPlayIcon(playRect_, onAccent);

    fillButton(resetRect_, false, hoveredButton_ == 2);
    drawResetIcon(resetRect_, textColor);
    fillButton(markRect_, false, hoveredButton_ == 3);
    const bool markAvailable = mode_ == TimerMode::CountUp && running_;
    drawMarkIcon(markRect_, markAvailable ? textColor : Alpha(muted, 0.45f));

    const std::wstring time = FormatTime();
    const app::Rgba timeColor = (mode_ == TimerMode::CountDown && countdownFinished_) ? accent : textColor;
    PaintDigits(graphics, Gdiplus::RectF(
        static_cast<float>(timeRect_.left),
        static_cast<float>(timeRect_.top),
        static_cast<float>(timeRect_.right - timeRect_.left),
        static_cast<float>(timeRect_.bottom - timeRect_.top)), time, timeFontPx_, timeColor);

    if (!marks_.empty())
    {
        Gdiplus::Font segmentFont(L"Segoe UI", 11.0f * s, Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
        const std::wstring segment = FormatSegment();
        draw::Text(
            graphics,
            segment,
            segmentFont,
            Gdiplus::RectF(
                static_cast<float>(segmentRect_.left),
                static_cast<float>(segmentRect_.top),
                static_cast<float>(segmentRect_.right - segmentRect_.left),
                static_cast<float>(segmentRect_.bottom - segmentRect_.top)),
            muted,
            draw::TextAlign::Far);
    }
}

void TimerWidget::Repaint()
{
    if (!hwnd_ || !enabled_ || !surface_.Valid())
        return;
    Render();
    PresentAt(x_, y_);
    if (!visible_)
        ShowNoActivate();
}

ULONGLONG TimerWidget::ElapsedMs() const
{
    if (running_)
        return accumulatedMs_ + (app::NowMs() - startedAt_);
    return accumulatedMs_;
}

ULONGLONG TimerWidget::DisplayMs() const
{
    const ULONGLONG elapsed = ElapsedMs();
    if (mode_ == TimerMode::CountUp)
        return elapsed;
    const ULONGLONG total = static_cast<ULONGLONG>(countdownMinutes_) * 60000ULL;
    return elapsed >= total ? 0 : total - elapsed;
}

std::wstring TimerWidget::FormatTime() const
{
    ULONGLONG seconds = DisplayMs() / 1000;
    if (showHours_)
    {
        const int hours = static_cast<int>((std::min)(seconds / 3600, 99ULL));
        const int minutes = static_cast<int>((seconds % 3600) / 60);
        const int secs = static_cast<int>(seconds % 60);
        return TwoDigits(hours) + L":" + TwoDigits(minutes) + L":" + TwoDigits(secs);
    }
    const int minutes = static_cast<int>((std::min)(seconds / 60, 99ULL));
    const int secs = static_cast<int>(seconds % 60);
    return TwoDigits(minutes) + L":" + TwoDigits(secs);
}

std::wstring TimerWidget::FormatSegment() const
{
    if (marks_.empty())
        return std::wstring();
    ULONGLONG seconds = lastSegmentMs_ / 1000;
    const ULONGLONG hours = seconds / 3600;
    seconds %= 3600;
    const ULONGLONG minutes = seconds / 60;
    const ULONGLONG secs = seconds % 60;
    if (hours > 0)
    {
        return app::Format(
            L"S%zu %02llu:%02llu:%02llu",
            marks_.size(),
            static_cast<unsigned long long>(hours),
            static_cast<unsigned long long>(minutes),
            static_cast<unsigned long long>(secs));
    }
    return app::Format(
        L"S%zu %02llu:%02llu",
        marks_.size(),
        static_cast<unsigned long long>(minutes),
        static_cast<unsigned long long>(secs));
}

void TimerWidget::Start()
{
    if (!enabled_ || running_ || !hwnd_)
        return;
    if (mode_ == TimerMode::CountDown &&
        (countdownFinished_ || accumulatedMs_ >= static_cast<ULONGLONG>(countdownMinutes_) * 60000ULL))
    {
        accumulatedMs_ = 0;
        countdownFinished_ = false;
        marks_.clear();
        lastSegmentMs_ = 0;
        RebuildLayout(true);
    }
    if (!visible_)
        ShowNoActivate();
    startedAt_ = app::NowMs();
    running_ = true;
    lastDisplayedSecond_ = static_cast<ULONGLONG>(-1);
    SetTimer(hwnd_, kTickTimer, kTickIntervalMs, nullptr);
    Repaint();
}

void TimerWidget::Pause()
{
    if (running_)
    {
        accumulatedMs_ += app::NowMs() - startedAt_;
        running_ = false;
    }
    if (hwnd_)
        KillTimer(hwnd_, kTickTimer);
    if (resetOnStop_)
    {
        accumulatedMs_ = 0;
        countdownFinished_ = false;
        marks_.clear();
        lastSegmentMs_ = 0;
    }
    RebuildLayout(true);
    Repaint();
}

void TimerWidget::Toggle()
{
    if (running_)
        Pause();
    else
        Start();
}

void TimerWidget::Reset()
{
    if (hwnd_)
        KillTimer(hwnd_, kTickTimer);
    running_ = false;
    accumulatedMs_ = 0;
    countdownFinished_ = false;
    marks_.clear();
    lastSegmentMs_ = 0;
    lastDisplayedSecond_ = static_cast<ULONGLONG>(-1);
    RebuildLayout(true);
    Repaint();
}

void TimerWidget::MarkSegment()
{
    if (mode_ != TimerMode::CountUp || !running_)
        return;
    const ULONGLONG now = ElapsedMs();
    const ULONGLONG previous = marks_.empty() ? 0 : marks_.back();
    lastSegmentMs_ = now - previous;
    marks_.push_back(now);
    RebuildLayout(true);
    Repaint();
}

void TimerWidget::ApplySettings(const AppSettings& settings, bool dark)
{
    if (!hwnd_)
        return;
    const int countdown = ClampCountdownMinutes(settings.timerCountdownMinutes);
    const bool modeChanged = mode_ != settings.timerMode || countdownMinutes_ != countdown;
    const bool resetChanged = resetOnStop_ != settings.timerResetOnStop;
    const bool visualChanged = dark_ != dark || accentRgb_ != settings.accentRgb ||
        showHours_ != settings.timerShowHours;
    if (modeChanged && running_)
    {
        running_ = false;
        KillTimer(hwnd_, kTickTimer);
        accumulatedMs_ = 0;
    }
    if (modeChanged)
    {
        countdownFinished_ = false;
        marks_.clear();
        lastSegmentMs_ = 0;
    }
    enabled_ = settings.timerEnabled;
    resetOnStop_ = settings.timerResetOnStop;
    showHours_ = settings.timerShowHours;
    mode_ = settings.timerMode;
    countdownMinutes_ = countdown;
    dark_ = dark;
    accentRgb_ = settings.accentRgb;
    if (settings.timerHasPosition)
    {
        x_ = settings.timerX;
        y_ = settings.timerY;
        positionSet_ = true;
    }
    if (!enabled_)
    {
        if (running_)
        {
            accumulatedMs_ += app::NowMs() - startedAt_;
            running_ = false;
        }
        KillTimer(hwnd_, kTickTimer);
        if (visible_)
            Hide();
        return;
    }
    if (modeChanged || resetChanged || visualChanged || width_ == 0 || height_ == 0 || !visible_)
    {
        RebuildLayout(true);
        Repaint();
    }
    else
    {
        ClampToWorkArea();
    }
}

void TimerWidget::TickTimer()
{
    if (!running_ || !enabled_)
        return;
    if (mode_ == TimerMode::CountDown &&
        ElapsedMs() >= static_cast<ULONGLONG>(countdownMinutes_) * 60000ULL)
    {
        accumulatedMs_ = static_cast<ULONGLONG>(countdownMinutes_) * 60000ULL;
        running_ = false;
        countdownFinished_ = true;
        KillTimer(hwnd_, kTickTimer);
        Repaint();
        return;
    }
    const ULONGLONG second = DisplayMs() / 1000;
    if (second != lastDisplayedSecond_)
    {
        lastDisplayedSecond_ = second;
        Repaint();
    }
}

void TimerWidget::SetModeFromMenu(TimerMode mode, int countdownMinutes)
{
    const int minutes = ClampCountdownMinutes(countdownMinutes);
    if (mode_ == mode && countdownMinutes_ == minutes)
        return;
    KillTimer(hwnd_, kTickTimer);
    running_ = false;
    mode_ = mode;
    countdownMinutes_ = minutes;
    accumulatedMs_ = 0;
    countdownFinished_ = false;
    marks_.clear();
    lastSegmentMs_ = 0;
    lastDisplayedSecond_ = static_cast<ULONGLONG>(-1);
    RebuildLayout(true);
    Repaint();
    if (host_)
        host_->OnTimerModeChanged(mode_, countdownMinutes_);
}

void TimerWidget::ShowModeMenu()
{
    HMENU menu = CreatePopupMenu();
    if (!menu)
        return;
    AppendMenuW(menu, MF_STRING, kMenuUp, L"正计时");
    CheckMenuItem(menu, kMenuUp, MF_BYCOMMAND | (mode_ == TimerMode::CountUp ? MF_CHECKED : MF_UNCHECKED));
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    bool currentPreset = false;
    for (int i = 0; i < static_cast<int>(sizeof(kPresets) / sizeof(kPresets[0])); ++i)
    {
        wchar_t label[64] = {};
        swprintf_s(label, L"倒计时 %d 分钟", kPresets[i]);
        AppendMenuW(menu, MF_STRING, kMenuPresetBase + i, label);
        const bool checked = mode_ == TimerMode::CountDown && countdownMinutes_ == kPresets[i];
        currentPreset = currentPreset || checked;
        CheckMenuItem(menu, kMenuPresetBase + i, MF_BYCOMMAND | (checked ? MF_CHECKED : MF_UNCHECKED));
    }
    if (mode_ == TimerMode::CountDown && !currentPreset)
    {
        wchar_t label[64] = {};
        swprintf_s(label, L"倒计时 %d 分钟（当前）", countdownMinutes_);
        AppendMenuW(menu, MF_STRING, kMenuPresetBase + 90, label);
        CheckMenuItem(menu, kMenuPresetBase + 90, MF_BYCOMMAND | MF_CHECKED);
    }
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, kMenuMark, L"标记分段");
    EnableMenuItem(menu, kMenuMark, MF_BYCOMMAND | (mode_ == TimerMode::CountUp && running_ ? MF_ENABLED : MF_GRAYED));
    AppendMenuW(menu, MF_STRING, kMenuReset, L"重置计时");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, kMenuPresetBase + 91, L"在设置中调整倒计时时长…");

    POINT cursor = {};
    GetCursorPos(&cursor);
    SetForegroundWindow(hwnd_);
    const UINT command = TrackPopupMenu(
        menu,
        TPM_RETURNCMD | TPM_NONOTIFY | TPM_RIGHTBUTTON,
        cursor.x,
        cursor.y,
        0,
        hwnd_,
        nullptr);
    DestroyMenu(menu);
    PostMessageW(hwnd_, WM_NULL, 0, 0);

    if (command == kMenuUp)
    {
        SetModeFromMenu(TimerMode::CountUp, countdownMinutes_);
    }
    else if (command >= kMenuPresetBase && command < kMenuPresetBase + 6)
    {
        SetModeFromMenu(TimerMode::CountDown, kPresets[command - kMenuPresetBase]);
    }
    else if (command == kMenuPresetBase + 90)
    {
        SetModeFromMenu(TimerMode::CountDown, countdownMinutes_);
    }
    else if (command == kMenuMark)
    {
        MarkSegment();
    }
    else if (command == kMenuReset)
    {
        Reset();
    }
    else if (command == kMenuPresetBase + 91)
    {
        if (host_)
            host_->OnTimerOpenSettingsRequested();
    }
}

void TimerWidget::UpdateHover(int x, int y, bool trackingEnabled)
{
    const auto inside = [x, y](const RECT& rect) {
        return x >= rect.left && x < rect.right && y >= rect.top && y < rect.bottom;
    };
    const int button = inside(playRect_) ? 1 : (inside(resetRect_) ? 2 : (inside(markRect_) ? 3 : 0));
    const bool grip = inside(gripRect_);
    if (button != hoveredButton_ || grip != hoveredGrip_)
    {
        hoveredButton_ = button;
        hoveredGrip_ = grip;
        Repaint();
    }
    if (trackingEnabled && !trackingLeave_)
    {
        TRACKMOUSEEVENT track = {};
        track.cbSize = sizeof(track);
        track.dwFlags = TME_LEAVE;
        track.hwndTrack = hwnd_;
        TrackMouseEvent(&track);
        trackingLeave_ = true;
    }
}

void TimerWidget::BeginDrag()
{
    dragging_ = true;
    hoveredButton_ = 0;
    hoveredGrip_ = true;
    GetCursorPos(&dragStartCursor_);
    dragStartWindow_ = POINT{x_, y_};
    SetCapture(hwnd_);
    Repaint();
}

void TimerWidget::UpdateDrag()
{
    if (!dragging_)
        return;
    POINT cursor = {};
    GetCursorPos(&cursor);
    x_ = dragStartWindow_.x + (cursor.x - dragStartCursor_.x);
    y_ = dragStartWindow_.y + (cursor.y - dragStartCursor_.y);
    ClampToWorkArea();
    MoveTo(x_, y_, true);
}

void TimerWidget::EndDrag(bool commit)
{
    if (!dragging_)
        return;
    dragging_ = false;
    if (GetCapture() == hwnd_)
        ReleaseCapture();
    positionSet_ = true;
    ClampToWorkArea();
    if (commit && host_)
        host_->OnTimerPositionChanged(x_, y_);
    Repaint();
}

LRESULT TimerWidget::OnMessage(UINT message, WPARAM wParam, LPARAM lParam)
{
    switch (message)
    {
    case WM_NCHITTEST:
        return HTCLIENT;
    case WM_MOUSEACTIVATE:
        return MA_ACTIVATE;
    case WM_TIMER:
        if (wParam == kTickTimer)
        {
            TickTimer();
            return 0;
        }
        break;
    case WM_MOUSEMOVE:
    {
        const int x = GET_X_LPARAM(lParam);
        const int y = GET_Y_LPARAM(lParam);
        if (dragging_)
            UpdateDrag();
        else
            UpdateHover(x, y, true);
        return 0;
    }
    case WM_MOUSELEAVE:
        trackingLeave_ = false;
        hoveredButton_ = 0;
        hoveredGrip_ = false;
        Repaint();
        return 0;
    case WM_LBUTTONDOWN:
    {
        const int x = GET_X_LPARAM(lParam);
        const int y = GET_Y_LPARAM(lParam);
        if (x >= playRect_.left && x < playRect_.right && y >= playRect_.top && y < playRect_.bottom)
            return 0;
        if (x >= resetRect_.left && x < resetRect_.right && y >= resetRect_.top && y < resetRect_.bottom)
            return 0;
        if (x >= markRect_.left && x < markRect_.right && y >= markRect_.top && y < markRect_.bottom)
            return 0;
        BeginDrag();
        return 0;
    }
    case WM_LBUTTONUP:
    {
        if (dragging_)
        {
            EndDrag(true);
            return 0;
        }
        const int x = GET_X_LPARAM(lParam);
        const int y = GET_Y_LPARAM(lParam);
        if (x >= playRect_.left && x < playRect_.right && y >= playRect_.top && y < playRect_.bottom)
            Toggle();
        else if (x >= resetRect_.left && x < resetRect_.right && y >= resetRect_.top && y < resetRect_.bottom)
            Reset();
        else if (x >= markRect_.left && x < markRect_.right && y >= markRect_.top && y < markRect_.bottom)
            MarkSegment();
        return 0;
    }
    case WM_RBUTTONUP:
        ShowModeMenu();
        return 0;
    case WM_CAPTURECHANGED:
        if (dragging_)
            EndDrag(true);
        return 0;
    case WM_MOUSEWHEEL:
        return 0;
    case WM_SETCURSOR:
        if (LOWORD(lParam) == HTCLIENT)
        {
            POINT cursor = {};
            GetCursorPos(&cursor);
            ScreenToClient(hwnd_, &cursor);
            if (dragging_ || (cursor.x >= gripRect_.left && cursor.x < gripRect_.right &&
                cursor.y >= gripRect_.top && cursor.y < gripRect_.bottom))
            {
                SetCursor(LoadCursorW(nullptr, IDC_SIZEALL));
            }
            else if ((cursor.x >= playRect_.left && cursor.x < playRect_.right && cursor.y >= playRect_.top && cursor.y < playRect_.bottom) ||
                (cursor.x >= resetRect_.left && cursor.x < resetRect_.right && cursor.y >= resetRect_.top && cursor.y < resetRect_.bottom) ||
                (cursor.x >= markRect_.left && cursor.x < markRect_.right && cursor.y >= markRect_.top && cursor.y < markRect_.bottom))
            {
                SetCursor(LoadCursorW(nullptr, IDC_HAND));
            }
            else
            {
                SetCursor(LoadCursorW(nullptr, IDC_ARROW));
            }
            return TRUE;
        }
        break;
    case WM_DISPLAYCHANGE:
        RebuildLayout(true);
        Repaint();
        return 0;
    case WM_DESTROY:
        KillTimer(hwnd_, kTickTimer);
        return 0;
    default:
        break;
    }
    return LayeredWindow::OnMessage(message, wParam, lParam);
}
