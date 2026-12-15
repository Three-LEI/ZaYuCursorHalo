#pragma once

#include "core/settings.h"
#include "gfx/draw.h"

#include <functional>
#include <vector>

class TrayHost
{
public:
    virtual ~TrayHost() = default;
    virtual void OnTrayToggleMaster() = 0;
    virtual void OnTraySetShowKeys(bool enabled) = 0;
    virtual void OnTraySetTimer(bool enabled) = 0;
    virtual void OnTraySetTrail(bool enabled) = 0;
    virtual void OnTraySetRipple(bool enabled) = 0;
    virtual void OnTraySetSound(bool enabled) = 0;
    virtual void OnTrayOpenSettings() = 0;
    virtual void OnTrayExit() = 0;
    virtual void OnTrayClosed() = 0;
};

class TrayPanel : public LayeredWindow
{
public:
    TrayPanel() = default;
    ~TrayPanel() override;

    bool Create(HINSTANCE instance, AppSettings* settings, TrayHost* host);
    void Shutdown();
    bool ShowAt(const RECT& iconRect, bool firstRunHint);
    void HidePanel();
    void Refresh();
    void SetDark(bool dark);
    bool IsShown() const;

protected:
    LRESULT OnMessage(UINT message, WPARAM wParam, LPARAM lParam) override;
    void Render() override;

private:
    struct Hit
    {
        int id = 0;
        Gdiplus::RectF rect;
        std::function<void()> onClick;
    };

    struct PointF2
    {
        float x = 0.0f;
        float y = 0.0f;
    };

    int AddClick(const Gdiplus::RectF& rect, std::function<void()> onClick);
    const Hit* FindHit(float x, float y) const;
    PointF2 ToLogical(LPARAM lParam) const;
    bool InsidePanel(float x, float y) const;
    void DrawSwitch(Gdiplus::Graphics& graphics, float right, float centerY, bool on, bool hover);
    void DrawLogo(Gdiplus::Graphics& graphics, float cx, float cy, float radius);

    HINSTANCE instance_ = nullptr;
    AppSettings* settings_ = nullptr;
    TrayHost* host_ = nullptr;
    bool dark_ = false;
    bool firstRunHint_ = false;
    float scale_ = 1.0f;
    std::wstring fontFamily_;
    int logicalHeight_ = 422;
    Palette palette_;
    std::vector<Hit> hits_;
    int nextHitId_ = 1;
    int hoverId_ = -1;
    Hit pressed_;
    bool hasPressed_ = false;
    bool trackingLeave_ = false;

    static constexpr float kLogicalWidth = 300.0f;
    static constexpr float kShadow = 16.0f;
    static constexpr float kBaseHeight = 422.0f;
    static constexpr float kHintHeight = 456.0f;
};
