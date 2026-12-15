#pragma once

#include "core/base.h"

#include <memory>
#include <vector>

class ClickRipples
{
public:
    ClickRipples();
    ~ClickRipples();

    ClickRipples(const ClickRipples&) = delete;
    ClickRipples& operator=(const ClickRipples&) = delete;

    bool Create(HINSTANCE instance);
    void Destroy();
    void Trigger(int button, POINT point, app::Rgba color);
    void Tick(uint64_t now);
    bool NeedsFrame() const;
    void AppendVisibleWindows(std::vector<HWND>& windows) const;

private:
    class RippleWindow;
    RippleWindow* AddSlot();
    std::vector<std::unique_ptr<RippleWindow>> slots_;
    HINSTANCE instance_ = nullptr;
    int size_ = 0;
    float scale_ = 1.0f;
};
