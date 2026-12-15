#pragma once

#include "core/settings.h"
#include "gfx/draw.h"

#include <deque>

class TrailOverlay : public LayeredWindow
{
public:
    TrailOverlay() = default;
    ~TrailOverlay() override;

    bool Create(HINSTANCE instance);
    void Destroy();
    void Configure(const AppSettings& settings);
    void Update(uint64_t now, POINT cursor);
    bool NeedsFrame(uint64_t now) const;

private:
    struct Sample
    {
        POINT point = {};
        uint64_t time = 0;
    };

    void Render() override;
    void Reset();
    uint64_t LifetimeMs() const;

    bool enabled_ = false;
    bool hasCursor_ = false;
    POINT lastCursor_ = {};
    uint64_t lastMoveAt_ = 0;
    std::deque<Sample> samples_;
    float scale_ = 1.0f;
    int lengthPercent_ = 100;
    int lifetimeMs_ = 320;
    int smoothness_ = 70;
    int widthPercent_ = 100;
    int opacityPercent_ = 100;
    int glowPercent_ = 60;
    bool colorAuto_ = true;
    unsigned colorRgb_ = 0x5B8DFF;
    unsigned accentRgb_ = 0x5B8DFF;
};
