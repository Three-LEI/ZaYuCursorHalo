#pragma once

#include "core/settings.h"
#include "gfx/draw.h"
#include "gfx/keycaps.h"

#include <functional>
#include <memory>
#include <string>
#include <vector>

class SettingsHost
{
public:
    virtual ~SettingsHost() = default;
    virtual void OnSettingsChanged(SettingsDomain domain) = 0;
    virtual bool BeginHotkeyCapture() = 0;
    virtual void CancelHotkeyCapture() = 0;
    virtual bool CommitHotkey(const HotkeyBinding& binding, std::wstring& error) = 0;
    virtual void RequestCustomKeyPlacement() = 0;
    virtual void PreviewClickSound(bool right) = 0;
    virtual bool ImportClickSoundFile(const std::wstring& source, std::wstring& error) = 0;
    virtual void ResetAllSettings() = 0;
    virtual void ResetTimer() = 0;
    virtual void ToggleTimerRunning() = 0;
    virtual void OnSettingsWindowClosed() = 0;
    virtual void OnSettingsWindowMinimized() = 0;
};

// Rebuilt settings UI: one feature per page, no duplicated toggles.
//   0 鼠标高亮 | 1 按键显示（含外观/配色/堆叠） | 2 鼠标拖尾
//   3 点击反馈 | 4 计时器 | 5 通用 | 6 关于
class SettingsWindow : public LayeredWindow
{
public:
    SettingsWindow() = default;
    ~SettingsWindow() override;

    bool Initialize(HINSTANCE instance, AppSettings* settings, SettingsHost* host, bool screenshotMode);
    void Shutdown();
    void ShowSettings();
    void Refresh();
    void SelectPage(int page);
    int CurrentPage() const { return page_; }
    static int PageCount() { return 7; }
    static std::wstring PageKey(int page);

    bool IsOpen() const;
    bool IsCapturingHotkey() const { return capturingHotkey_; }
    void HandleCaptureKey(UINT vk, bool down);
    void StopHotkeyCapture(bool cancelOnHost);
    void RequestClose();
    void DismissForPlacement();
    void OnPlacementFinished(bool confirmed);
    void SetDark(bool dark);
    void RenderPageForScreenshot(int page, const std::wstring& path);

protected:
    LRESULT OnMessage(UINT message, WPARAM wParam, LPARAM lParam) override;
    void Render() override;

private:
    enum class ButtonStyle
    {
        Primary,
        Secondary,
        Ghost,
        Danger,
    };

    struct HitTarget
    {
        int id = 0;
        Gdiplus::RectF rect;
        bool slider = false;
        float slideX = 0.0f;
        float slideWidth = 1.0f;
        int minValue = 0;
        int maxValue = 100;
        int step = 1;
        std::function<void()> onClick;
        std::function<void(int)> onSlide;
    };

    struct TrailPreviewCache
    {
        uint32_t key = 0;
        int width = 0;
        int height = 0;
        int left = 0;
        int top = 0;
        std::vector<uint8_t> pixels;
    };

    // ---- Construction and chrome ------------------------------------------------
    std::unique_ptr<Gdiplus::Font> MakeFont(float px, bool bold) const;
    int AddClick(const Gdiplus::RectF& rect, std::function<void()> callback);
    int AddSlider(const Gdiplus::RectF& hitRect, float trackX, float trackWidth, int minV, int maxV, int step, std::function<void(int)> onSlide);

    void RenderChrome(Gdiplus::Graphics& graphics);
    void RenderSidebar(Gdiplus::Graphics& graphics);
    void RenderHeader(Gdiplus::Graphics& graphics);
    void RenderFooter(Gdiplus::Graphics& graphics);
    void RenderHighlightPage(Gdiplus::Graphics& graphics);
    void RenderKeysPage(Gdiplus::Graphics& graphics);
    void RenderTrailPage(Gdiplus::Graphics& graphics);
    void RenderClickPage(Gdiplus::Graphics& graphics);
    void RenderTimerPage(Gdiplus::Graphics& graphics);
    void RenderGeneralPage(Gdiplus::Graphics& graphics);
    void RenderAboutPage(Gdiplus::Graphics& graphics);

    // ---- Shared widgets ---------------------------------------------------------
    void Card(Gdiplus::Graphics& graphics, const Gdiplus::RectF& rect, float radius = 14.0f, bool alternate = false);
    void SectionLabel(Gdiplus::Graphics& graphics, float x, float y, const std::wstring& text);
    int ToggleRow(
        Gdiplus::Graphics& graphics,
        const Gdiplus::RectF& row,
        const std::wstring& title,
        const std::wstring& subtitle,
        bool value,
        std::function<void()> onToggle);
    int ToggleSwitch(
        Gdiplus::Graphics& graphics,
        const Gdiplus::RectF& hitRect,
        float switchRight,
        float centerY,
        bool value,
        std::function<void()> onToggle);
    int Chip(
        Gdiplus::Graphics& graphics,
        const Gdiplus::RectF& rect,
        const std::wstring& text,
        bool selected,
        std::function<void()> onClick);
    int Button(
        Gdiplus::Graphics& graphics,
        const Gdiplus::RectF& rect,
        const std::wstring& text,
        ButtonStyle style,
        std::function<void()> onClick,
        bool compact = false);
    int Slider(
        Gdiplus::Graphics& graphics,
        const Gdiplus::RectF& area,
        const std::wstring& label,
        const std::wstring& valueText,
        int value,
        int minV,
        int maxV,
        int step,
        std::function<void(int)> onChange);
    void ColorRow(
        Gdiplus::Graphics& graphics,
        float x,
        float y,
        float width,
        unsigned current,
        bool autoAvailable,
        bool isAuto,
        std::function<void(bool automatic, unsigned rgb)> onPick);
    void DrawSwitch(Gdiplus::Graphics& graphics, float right, float centerY, bool on, bool hover);
    void DrawNavIcon(Gdiplus::Graphics& graphics, int page, float centerX, float centerY, app::Rgba color);
    void DrawWindowIcon(Gdiplus::Graphics& graphics, bool close, app::Rgba color);
    void DrawCursorGlyph(Gdiplus::Graphics& graphics, float x, float y, float scale);
    void DrawBadge(Gdiplus::Graphics& graphics, float x, float y, const std::wstring& text, app::Rgba fill, app::Rgba textColor);
    void DrawHaloPreview(Gdiplus::Graphics& graphics, const Gdiplus::RectF& cardRect);
    void DrawKeysPreview(Gdiplus::Graphics& graphics, const Gdiplus::RectF& cardRect);
    void DrawTrailPreview(Gdiplus::Graphics& graphics, const Gdiplus::RectF& cardRect);
    void DrawTimerPreview(Gdiplus::Graphics& graphics, const Gdiplus::RectF& cardRect);
    bool TrailPreviewBitmap(const Gdiplus::RectF& cardRect, int& left, int& top, int& width, int& height, std::vector<uint8_t>& outPixels);
    // ---- Events -----------------------------------------------------------------
    struct PointF2
    {
        float x = 0.0f;
        float y = 0.0f;
    };

    PointF2 ToLogical(LPARAM lParam) const;
    const HitTarget* FindHit(float x, float y) const;
    bool PointInsidePanel(float x, float y) const;
    void RefreshHoverFromCursor();
    bool EnsureFullSurface();
    void ReleaseFullSurface();
    void ApplySliderX(int x);
    void Commit(SettingsDomain domain);
    void SetStatus(const std::wstring& text, bool error = false);
    void ClearStatus();
    bool ChooseColorDialog(unsigned current, unsigned& result);
    void ImportSoundDialog();
    void OpenConfigFolder();
    void PreviewSound(bool right);
    void CopyRepositoryUrl();
    void OpenUrl(const wchar_t* url);
    void BeginHotkeyCapture();
    void HandleHotkeyButton();
    UINT CurrentHeldModifiers() const;

    HINSTANCE instance_ = nullptr;
    HICON largeIcon_ = nullptr;
    HICON smallIcon_ = nullptr;
    AppSettings* settings_ = nullptr;
    SettingsHost* host_ = nullptr;
    int page_ = 0;
    bool dark_ = false;
    Palette palette_;
    std::wstring fontFamily_;
    float scale_ = 1.0f;
    int fullWidth_ = 0;
    int fullHeight_ = 0;
    bool screenshotMode_ = false;
    KeycapRenderer keycaps_;
    std::vector<HitTarget> hits_;
    int nextHitId_ = 1;
    int hoverId_ = -1;
    HitTarget pressedHit_;
    bool hasPressed_ = false;
    HitTarget activeSlider_;
    bool hasActiveSlider_ = false;
    bool trackingLeave_ = false;
    int hotkeyButtonHitId_ = -1;
    bool capturingHotkey_ = false;
    bool suppressEscKeyDown_ = false;
    uint64_t suppressEscAt_ = 0;
    std::wstring captureHint_;
    std::wstring status_;
    bool statusError_ = false;
    TrailPreviewCache trailCache_;

    static constexpr float kLogicalWidth = 980.0f;
    static constexpr float kLogicalHeight = 670.0f;
    static constexpr float kShadow = 22.0f;
    static constexpr float kSidebar = 208.0f;
    static constexpr float kContentX = 236.0f;
    static constexpr float kContentWidth = 716.0f;
    static constexpr float kRadius = 18.0f;
};
