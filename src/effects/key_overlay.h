#pragma once

#include "core/key_display_core.h"
#include "core/settings.h"
#include "gfx/draw.h"
#include "gfx/keycaps.h"

#include <unordered_map>
#include <vector>

class KeyOverlay : public LayeredWindow
{
public:
    KeyOverlay() = default;
    ~KeyOverlay() override;

    bool Create(HINSTANCE instance);
    void Destroy();
    void Configure(const AppSettings& settings);
    void SetEnabled(bool enabled);
    bool IsEnabled() const { return enabled_; }

    void OnKey(UINT vk, bool down, uint64_t now);
    void Tick(uint64_t now);
    bool Reconcile(uint64_t now);
    bool NeedsFrame(uint64_t now) const;
    bool HasRows() const { return core_.HasRows(); }
    bool HasActiveRows() const { return core_.HasActiveRows(); }
    void RenderNow(uint64_t now);

    bool BeginPlacement();
    void EndPlacement();
    bool IsPlacementActive() const { return placementMode_; }

private:
    struct RowAnimation
    {
        float y = 0.0f;
        uint64_t lastMs = 0;
    };

    void Render() override;
    void RenderPlacement();
    void HideRows();
    static RECT WorkAreaForWindow(HWND foreground);
    static RECT WorkAreaForPoint(POINT point);
    bool AnyAsyncKeyDown(UINT vk);

    HINSTANCE instance_ = nullptr;
    KeyDisplayCore core_;
    KeycapRenderer caps_;
    KeyDisplayConfig coreConfig_;
    KeyStyle style_;
    KeyPosition position_ = KeyPosition::Bottom;
    bool enabled_ = false;
    bool placementMode_ = false;
    float keyScale_ = 1.0f;
    int customX_ = 0;
    int customY_ = 0;
    bool followAnchorValid_ = false;
    POINT followAnchor_ = {};
    std::unordered_map<uint64_t, RowAnimation> animations_;
    bool yAnimating_ = false;
    uint64_t clock_ = 0;
};
