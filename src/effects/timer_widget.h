#pragma once

#include "core/settings.h"
#include "gfx/draw.h"

#include <vector>

class TimerHost
{
public:
    virtual ~TimerHost() = default;
    virtual void OnTimerModeChanged(TimerMode mode, int countdownMinutes) = 0;
    virtual void OnTimerPositionChanged(int x, int y) = 0;
    virtual void OnTimerOpenSettingsRequested() = 0;
};

class TimerWidget : public LayeredWindow
{
public:
    TimerWidget() = default;
    ~TimerWidget() override;

    bool Create(HINSTANCE instance, TimerHost* host);
    void Destroy();
    void ApplySettings(const AppSettings& settings, bool dark);
    void Start();
    void Pause();
    void Toggle();
    void Reset();
    void MarkSegment();

    bool IsEnabled() const { return enabled_; }
    bool IsRunning() const { return running_; }
    int x() const { return x_; }
    int y() const { return y_; }

protected:
    LRESULT OnMessage(UINT message, WPARAM wParam, LPARAM lParam) override;
    void Render() override;

private:
    struct TimerRenderState;

    bool LoadFont();
    void RebuildLayout(bool keepCenter);
    void Repaint();
    void TickTimer();
    void SetModeFromMenu(TimerMode mode, int countdownMinutes);
    void ShowModeMenu();
    void UpdateHover(int x, int y, bool trackingEnabled);
    void BeginDrag();
    void UpdateDrag();
    void EndDrag(bool commit);
    void ClampToWorkArea();
    void DefaultPosition();
    ULONGLONG ElapsedMs() const;
    ULONGLONG DisplayMs() const;
    std::wstring FormatTime() const;
    std::wstring FormatSegment() const;
    void PaintDigits(Gdiplus::Graphics& graphics, const Gdiplus::RectF& rect, const std::wstring& text, float pixelSize, app::Rgba color) const;

    HINSTANCE instance_ = nullptr;
    TimerHost* host_ = nullptr;
    std::vector<uint8_t> fontBytes_;
    ULONG_PTR privateFontCount_ = 0;
    Gdiplus::PrivateFontCollection* fontCollection_ = nullptr;
    std::unique_ptr<Gdiplus::FontFamily[]> families_;
    int familyCount_ = 0;

    bool enabled_ = true;
    bool showHours_ = true;
    bool resetOnStop_ = false;
    bool dark_ = false;
    bool running_ = false;
    bool countdownFinished_ = false;
    bool positionSet_ = false;
    bool dragging_ = false;
    bool trackingLeave_ = false;
    TimerMode mode_ = TimerMode::CountUp;
    int countdownMinutes_ = 5;
    unsigned accentRgb_ = 0x5B8DFF;
    std::vector<ULONGLONG> marks_;
    ULONGLONG lastSegmentMs_ = 0;
    ULONGLONG accumulatedMs_ = 0;
    ULONGLONG startedAt_ = 0;
    ULONGLONG lastDisplayedSecond_ = static_cast<ULONGLONG>(-1);
    int x_ = 0;
    int y_ = 0;
    int width_ = 0;
    int height_ = 0;
    float scale_ = 1.0f;

    RECT capsuleRect_ = {};
    RECT gripRect_ = {};
    RECT playRect_ = {};
    RECT resetRect_ = {};
    RECT markRect_ = {};
    RECT timeRect_ = {};
    RECT segmentRect_ = {};
    int hoveredButton_ = 0; // 1 play, 2 reset, 3 mark
    bool hoveredGrip_ = false;
    POINT dragStartCursor_ = {};
    POINT dragStartWindow_ = {};
    float timeFontPx_ = 20.0f;
    float timeWidth_ = 0.0f;
    float segmentWidth_ = 0.0f;
};
