#include "ui/tray_panel.h"

#include "core/base.h"

#include <windowsx.h>

#include <algorithm>
#include <cmath>

namespace
{
constexpr wchar_t kTrayClass[] = L"ZaYuCursorHalo.TrayPanel";
constexpr float kRadius = 16.0f;

app::Rgba A(app::Rgba color, float alpha)
{
    color.a = static_cast<uint8_t>(std::lround((std::max)(0.0f, (std::min)(1.0f, alpha)) * 255.0f));
    return color;
}

} // namespace

TrayPanel::~TrayPanel()
{
    Shutdown();
}

bool TrayPanel::Create(HINSTANCE instance, AppSettings* settings, TrayHost* host)
{
    Shutdown();
    instance_ = instance;
    settings_ = settings;
    host_ = host;
    palette_ = MakePalette(dark_);
    const wchar_t* candidates[] = {L"Microsoft YaHei UI", L"Microsoft YaHei", L"SimSun", L"Segoe UI", L"Tahoma"};
    for (const wchar_t* candidate : candidates)
    {
        Gdiplus::FontFamily family(candidate);
        if (family.GetLastStatus() == Gdiplus::Ok)
        {
            fontFamily_ = candidate;
            break;
        }
    }
    if (fontFamily_.empty())
        fontFamily_ = L"Segoe UI";
    return LayeredWindow::Create(
        instance_,
        kTrayClass,
        WS_EX_TOOLWINDOW | WS_EX_TOPMOST,
        32,
        32,
        L"ZaYuCursorHalo");
}

void TrayPanel::Shutdown()
{
    LayeredWindow::Destroy();
    hits_.clear();
    hoverId_ = -1;
    hasPressed_ = false;
    trackingLeave_ = false;
}

void TrayPanel::SetDark(bool dark)
{
    dark_ = dark;
    palette_ = MakePalette(dark_);
    if (IsShown())
        Refresh();
}

bool TrayPanel::IsShown() const
{
    return hwnd_ && IsWindowVisible(hwnd_);
}

bool TrayPanel::ShowAt(const RECT& iconRect, bool firstRunHint)
{
    if (!hwnd_ || !settings_)
        return false;
    scale_ = app::SystemScale();
    firstRunHint_ = firstRunHint;
    logicalHeight_ = firstRunHint_ ? static_cast<int>(kHintHeight) : static_cast<int>(kBaseHeight);

    RECT anchor = iconRect;
    if (anchor.right <= anchor.left || anchor.bottom <= anchor.top)
    {
        POINT cursor = {};
        GetCursorPos(&cursor);
        anchor = {cursor.x - 16, cursor.y - 16, cursor.x + 16, cursor.y + 16};
    }
    const POINT iconCenter = {(anchor.left + anchor.right) / 2, (anchor.top + anchor.bottom) / 2};
    MONITORINFO info = {};
    info.cbSize = sizeof(info);
    HMONITOR monitor = MonitorFromPoint(iconCenter, MONITOR_DEFAULTTONEAREST);
    if (!monitor || !GetMonitorInfoW(monitor, &info))
        return false;
    const RECT& work = info.rcWork;
    const int shadow = static_cast<int>(std::lround(kShadow * scale_));
    const int panelW = static_cast<int>(std::lround(kLogicalWidth * scale_));
    const int panelH = static_cast<int>(std::lround(static_cast<float>(logicalHeight_) * scale_));
    const int width = panelW + shadow * 2;
    const int height = panelH + shadow * 2;
    if (!EnsureSurface(width, height))
        return false;

    const int gap = static_cast<int>(std::lround(8.0f * scale_));
    int panelX = iconCenter.x - panelW / 2;
    int panelY = 0;
    const bool taskbarAtBottom = iconCenter.y >= work.bottom;
    const bool taskbarAtTop = iconCenter.y < work.top;
    const bool taskbarAtRight = iconCenter.x >= work.right;
    const bool taskbarAtLeft = iconCenter.x < work.left;
    if (taskbarAtTop)
    {
        panelY = work.top + gap;
    }
    else if (taskbarAtLeft)
    {
        panelX = work.left + gap;
        panelY = iconCenter.y - panelH / 2;
    }
    else if (taskbarAtRight)
    {
        panelX = work.right - gap - panelW;
        panelY = iconCenter.y - panelH / 2;
    }
    else
    {
        // Standard bottom taskbar (or fallback when the icon rect is odd).
        (void)taskbarAtBottom;
        panelY = work.bottom - gap - panelH;
    }
    const int minX = static_cast<int>(work.left) + gap;
    const int maxX = static_cast<int>(work.right) - gap - panelW;
    const int minY = static_cast<int>(work.top) + gap;
    const int maxY = static_cast<int>(work.bottom) - gap - panelH;
    panelX = maxX >= minX ? (std::max)(minX, (std::min)(maxX, panelX)) : static_cast<int>(work.left);
    panelY = maxY >= minY ? (std::max)(minY, (std::min)(maxY, panelY)) : static_cast<int>(work.top);

    Render();
    PresentAt(panelX - shadow, panelY - shadow);
    ShowActivate();
    SetForegroundWindow(hwnd_);
    trackingLeave_ = false;
    hoverId_ = -1;
    return true;
}

void TrayPanel::HidePanel()
{
    if (!hwnd_)
        return;
    const bool wasVisible = IsShown();
    if (GetCapture() == hwnd_)
        ReleaseCapture();
    LayeredWindow::Hide();
    // The panel is opened rarely and its layered bitmap is relatively large.
    // Keep only the hidden window between openings.
    surface_.Release();
    hits_.clear();
    hoverId_ = -1;
    hasPressed_ = false;
    trackingLeave_ = false;
    if (wasVisible && host_)
        host_->OnTrayClosed();
}

void TrayPanel::Refresh()
{
    if (!hwnd_ || !settings_ || !IsShown())
        return;
    palette_ = MakePalette(dark_);
    Render();
    PresentContent();
}

int TrayPanel::AddClick(const Gdiplus::RectF& rect, std::function<void()> onClick)
{
    Hit hit;
    hit.id = nextHitId_++;
    hit.rect = rect;
    hit.onClick = std::move(onClick);
    hits_.push_back(std::move(hit));
    return hits_.back().id;
}

const TrayPanel::Hit* TrayPanel::FindHit(float x, float y) const
{
    for (auto it = hits_.rbegin(); it != hits_.rend(); ++it)
    {
        if (x >= it->rect.X && x <= it->rect.GetRight() && y >= it->rect.Y && y <= it->rect.GetBottom())
            return &*it;
    }
    return nullptr;
}

TrayPanel::PointF2 TrayPanel::ToLogical(LPARAM lParam) const
{
    const float x = static_cast<float>(GET_X_LPARAM(lParam));
    const float y = static_cast<float>(GET_Y_LPARAM(lParam));
    return PointF2{x / scale_ - kShadow, y / scale_ - kShadow};
}

bool TrayPanel::InsidePanel(float x, float y) const
{
    if (x < 0.0f || y < 0.0f || x > kLogicalWidth || y > static_cast<float>(logicalHeight_))
        return false;
    const float r = kRadius;
    const float cx = (x < r) ? r : (x > kLogicalWidth - r ? kLogicalWidth - r : x);
    const float cy = (y < r) ? r : (y > static_cast<float>(logicalHeight_) - r ? static_cast<float>(logicalHeight_) - r : y);
    const float dx = x - cx;
    const float dy = y - cy;
    return dx * dx + dy * dy <= r * r + 0.01f || (x >= r && x <= kLogicalWidth - r) || (y >= r && y <= static_cast<float>(logicalHeight_) - r);
}

void TrayPanel::DrawSwitch(Gdiplus::Graphics& graphics, float right, float centerY, bool on, bool hover)
{
    const float width = 38.0f;
    const float height = 22.0f;
    const Gdiplus::RectF track(right - width, centerY - height * 0.5f, width, height);
    const app::Rgba accent = AccentColor(*settings_);
    if (hover)
        draw::FillRoundRect(graphics, Gdiplus::RectF(track.X - 3.0f, track.Y - 3.0f, width + 6.0f, height + 6.0f), 14.0f, A(accent, 0.14f));
    draw::FillRoundRect(graphics, track, height * 0.5f, on ? accent : palette_.switchOff);
    const float knobX = on ? track.GetRight() - 11.0f : track.X + 11.0f;
    draw::FillCircle(graphics, knobX, centerY + 0.8f, 8.8f, A(app::Rgb(0x000000), 0.16f));
    draw::FillCircle(graphics, knobX, centerY, 8.2f, app::Rgb(0xFFFFFF));
}

void TrayPanel::DrawLogo(Gdiplus::Graphics& graphics, float cx, float cy, float radius)
{
    const app::Rgba accent = AccentColor(*settings_);
    draw::FillCircle(graphics, cx, cy, radius, A(accent, 0.16f));
    draw::StrokeCircle(graphics, cx, cy, radius * 0.62f, accent, 2.2f);
    draw::FillCircle(graphics, cx, cy, radius * 0.22f, accent);
}

LRESULT TrayPanel::OnMessage(UINT message, WPARAM wParam, LPARAM lParam)
{
    switch (message)
    {
    case WM_NCHITTEST:
    {
        POINT pt = {GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
        ScreenToClient(hwnd_, &pt);
        const float x = static_cast<float>(pt.x) / scale_ - kShadow;
        const float y = static_cast<float>(pt.y) / scale_ - kShadow;
        return InsidePanel(x, y) ? HTCLIENT : HTTRANSPARENT;
    }
    case WM_MOUSEACTIVATE:
        return MA_ACTIVATE;
    case WM_ACTIVATE:
        if (LOWORD(wParam) == WA_INACTIVE)
        {
            if (IsShown())
                HidePanel();
            return 0;
        }
        return 0;
    case WM_LBUTTONDOWN:
    {
        const PointF2 p = ToLogical(lParam);
        const Hit* hit = FindHit(p.x, p.y);
        if (!hit)
            return 0;
        pressed_ = *hit;
        hasPressed_ = true;
        hoverId_ = hit->id;
        SetCapture(hwnd_);
        Refresh();
        return 0;
    }
    case WM_MOUSEMOVE:
    {
        const PointF2 p = ToLogical(lParam);
        const Hit* hit = FindHit(p.x, p.y);
        const int newHover = hit ? hit->id : -1;
        if (newHover != hoverId_)
        {
            hoverId_ = newHover;
            Refresh();
        }
        if (!trackingLeave_)
        {
            TRACKMOUSEEVENT track = {};
            track.cbSize = sizeof(track);
            track.dwFlags = TME_LEAVE;
            track.hwndTrack = hwnd_;
            TrackMouseEvent(&track);
            trackingLeave_ = true;
        }
        return 0;
    }
    case WM_MOUSELEAVE:
        trackingLeave_ = false;
        if (!hasPressed_ && hoverId_ != -1)
        {
            hoverId_ = -1;
            Refresh();
        }
        return 0;
    case WM_LBUTTONUP:
    {
        if (!hasPressed_)
            return 0;
        const PointF2 p = ToLogical(lParam);
        Hit hit = pressed_;
        hasPressed_ = false;
        pressed_ = Hit();
        if (GetCapture() == hwnd_)
            ReleaseCapture();
        const bool inside = p.x >= hit.rect.X && p.x <= hit.rect.GetRight() &&
            p.y >= hit.rect.Y && p.y <= hit.rect.GetBottom();
        if (inside && hit.onClick)
        {
            hoverId_ = -1;
            auto callback = std::move(hit.onClick);
            callback();
        }
        return 0;
    }
    case WM_CAPTURECHANGED:
        if (hasPressed_)
        {
            hasPressed_ = false;
            Refresh();
        }
        return 0;
    case WM_KEYDOWN:
        if (wParam == VK_ESCAPE)
        {
            HidePanel();
            return 0;
        }
        return 0;
    case WM_CLOSE:
        HidePanel();
        return 0;
    default:
        break;
    }
    return LayeredWindow::OnMessage(message, wParam, lParam);
}

void TrayPanel::Render()
{
    if (!settings_ || !surface_.Valid())
        return;
    hits_.clear();
    nextHitId_ = 1;
    palette_ = MakePalette(dark_);
    scale_ = app::SystemScale();

    Gdiplus::Graphics graphics(surface_.bitmap());
    graphics.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
    graphics.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
    graphics.SetTextRenderingHint(Gdiplus::TextRenderingHintClearTypeGridFit);
    graphics.Clear(Gdiplus::Color(0, 0, 0, 0));
    graphics.ScaleTransform(scale_, scale_);

    const float height = static_cast<float>(logicalHeight_);
    const Gdiplus::RectF panel(kShadow, kShadow, kLogicalWidth, height);
    draw::SoftShadow(graphics, panel, kRadius, 12.0f, 4.0f, dark_ ? 150 : 72, 9);
    graphics.TranslateTransform(kShadow, kShadow);

    Gdiplus::GraphicsPath panelPath;
    draw::AddRoundRect(panelPath, Gdiplus::RectF(0.0f, 0.0f, kLogicalWidth, height), kRadius);
    const Gdiplus::GraphicsState state = graphics.Save();
    {
        Gdiplus::Region region(&panelPath);
        graphics.SetClip(&region, Gdiplus::CombineModeReplace);
        draw::FillRoundRect(graphics, Gdiplus::RectF(0.0f, 0.0f, kLogicalWidth, height), kRadius, palette_.card);
    }

    const app::Rgba accent = AccentColor(*settings_);
    const app::Rgba accentInk = ContrastText(accent);
    const float w = kLogicalWidth;
    auto titleFont = [this](float px, bool bold) {
        return std::make_unique<Gdiplus::Font>(fontFamily_.c_str(), px, bold ? Gdiplus::FontStyleBold : Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    };
    auto title = titleFont(14.0f, true);
    auto smallTextFont = titleFont(10.2f, false);
    auto rowFont = titleFont(12.3f, false);

    // Header.
    DrawLogo(graphics, 30.0f, 37.0f, 15.0f);
    draw::Text(graphics, L"ZaYuCursorHalo", *title, Gdiplus::RectF(54.0f, 16.0f, 170.0f, 24.0f), palette_.text);
    draw::FillCircle(graphics, 58.0f, 49.0f, 3.3f, settings_->enabled ? palette_.success : palette_.muted);
    draw::Text(graphics, settings_->enabled ? L"高亮运行中" : L"高亮已暂停", *smallTextFont,
        Gdiplus::RectF(67.0f, 38.0f, 120.0f, 20.0f), palette_.muted);
    const std::wstring hotkey = FormatHotkey(settings_->hotkey);
    const Gdiplus::SizeF hotkeySize = draw::MeasureText(graphics, hotkey, *smallTextFont);
    const Gdiplus::RectF hotkeyRect(w - 20.0f - (hotkeySize.Width + 20.0f), 22.0f, hotkeySize.Width + 20.0f, 24.0f);
    draw::FillRoundRect(graphics, hotkeyRect, 12.0f, palette_.control);
    draw::StrokeRoundRect(graphics, hotkeyRect, 12.0f, palette_.border, 1.0f);
    draw::Text(graphics, hotkey, *smallTextFont, hotkeyRect, palette_.muted, draw::TextAlign::Center);

    if (firstRunHint_)
    {
        const Gdiplus::RectF hint(22.0f, 72.0f, w - 44.0f, 30.0f);
        draw::FillRoundRect(graphics, hint, 10.0f, A(accent, 0.12f));
        draw::Text(graphics, L"左键托盘图标切换高亮，右键打开此面板", *smallTextFont, hint, AccentInk(accent, palette_, dark_), draw::TextAlign::Center);
    }

    float y = firstRunHint_ ? 114.0f : 82.0f;
    draw::DrawLine(graphics, 18.0f, y - 6.0f, w - 18.0f, y - 6.0f, palette_.divider, 1.0f);
    y += 4.0f;

    // Master row.
    {
        const Gdiplus::RectF row(14.0f, y, w - 28.0f, 50.0f);
        const int id = AddClick(row, [this]() {
            host_->OnTrayToggleMaster();
            Refresh();
        });
        const bool hover = hoverId_ == id || (hasPressed_ && pressed_.id == id);
        draw::FillRoundRect(graphics, row, 13.0f, A(accent, hover ? 0.20f : 0.12f));
        draw::StrokeRoundRect(graphics, row, 13.0f, A(accent, 0.28f), 1.0f);
        draw::FillCircle(graphics, row.X + 26.0f, row.Y + 25.0f, 13.0f, accent);
        draw::StrokeCircle(graphics, row.X + 26.0f, row.Y + 25.0f, 6.0f, accentInk, 2.0f);
        draw::FillCircle(graphics, row.X + 26.0f, row.Y + 25.0f, 2.2f, accentInk);
        draw::Text(graphics, L"鼠标高亮", *titleFont(12.8f, true), Gdiplus::RectF(row.X + 48.0f, row.Y + 6.0f, 150.0f, 20.0f), palette_.text);
        draw::Text(graphics, settings_->enabled ? L"光环显示中" : L"光环已暂停", *smallTextFont,
            Gdiplus::RectF(row.X + 48.0f, row.Y + 25.0f, 150.0f, 18.0f), palette_.muted);
        DrawSwitch(graphics, row.GetRight() - 12.0f, row.Y + 25.0f, settings_->enabled, hover);
        y += 58.0f;
    }

    // Effect toggles.
    struct RowDef
    {
        const wchar_t* label;
        bool enabled;
        int icon;
        std::function<void(bool)> setter;
    };
    std::vector<RowDef> rows;
    rows.push_back({L"按键显示", settings_->showKeys, 1, [this](bool v) { host_->OnTraySetShowKeys(v); }});
    rows.push_back({L"计时器", settings_->timerEnabled, 2, [this](bool v) { host_->OnTraySetTimer(v); }});
    rows.push_back({L"鼠标拖尾", settings_->trailEnabled, 3, [this](bool v) { host_->OnTraySetTrail(v); }});
    rows.push_back({L"点击波纹", settings_->clickRippleEnabled, 4, [this](bool v) { host_->OnTraySetRipple(v); }});
    rows.push_back({L"点击音效", settings_->clickSoundEnabled, 5, [this](bool v) { host_->OnTraySetSound(v); }});
    for (const RowDef& def : rows)
    {
        const Gdiplus::RectF row(14.0f, y, w - 28.0f, 34.0f);
        const bool current = def.enabled;
        const int id = AddClick(row, [this, def, current]() {
            def.setter(!current);
            Refresh();
        });
        const bool hover = hoverId_ == id || (hasPressed_ && pressed_.id == id);
        if (hover)
            draw::FillRoundRect(graphics, row, 9.0f, palette_.hover);
        const float iconX = row.X + 17.0f;
        const float iconY = row.Y + 17.0f;
        Gdiplus::Pen pen(draw::ToGp(palette_.muted), 1.55f);
        pen.SetStartCap(Gdiplus::LineCapRound);
        pen.SetEndCap(Gdiplus::LineCapRound);
        if (def.icon == 1)
        {
            draw::StrokeRoundRect(graphics, Gdiplus::RectF(iconX - 7.0f, iconY - 4.5f, 14.0f, 9.0f), 2.2f, palette_.muted, 1.5f);
            draw::DrawLine(graphics, iconX - 3.0f, iconY, iconX - 3.0f, iconY, palette_.muted, 1.5f);
            draw::FillCircle(graphics, iconX - 3.5f, iconY, 1.1f, palette_.muted);
            draw::FillCircle(graphics, iconX + 3.5f, iconY, 1.1f, palette_.muted);
        }
        else if (def.icon == 2)
        {
            draw::StrokeCircle(graphics, iconX, iconY + 0.5f, 5.8f, palette_.muted, 1.5f);
            draw::DrawLine(graphics, iconX, iconY - 2.5f, iconX, iconY + 0.8f, palette_.muted, 1.5f);
            draw::DrawLine(graphics, iconX, iconY + 0.8f, iconX + 3.0f, iconY + 2.8f, palette_.muted, 1.5f);
        }
        else if (def.icon == 3)
        {
            Gdiplus::GraphicsPath path;
            path.AddBezier(iconX - 8.0f, iconY + 4.0f, iconX - 3.0f, iconY - 8.0f, iconX + 2.0f, iconY + 8.0f, iconX + 8.0f, iconY - 4.0f);
            graphics.DrawPath(&pen, &path);
        }
        else if (def.icon == 4)
        {
            draw::StrokeCircle(graphics, iconX, iconY, 6.0f, palette_.muted, 1.5f);
            draw::FillCircle(graphics, iconX, iconY, 1.9f, palette_.muted);
        }
        else
        {
            draw::FillCircle(graphics, iconX - 3.0f, iconY + 1.0f, 3.6f, palette_.muted);
            draw::StrokeCircle(graphics, iconX + 2.5f, iconY - 1.0f, 4.8f, palette_.muted, 1.4f);
        }
        draw::Text(graphics, def.label, *rowFont, Gdiplus::RectF(row.X + 36.0f, row.Y, w - 100.0f, 34.0f), palette_.text);
        DrawSwitch(graphics, row.GetRight() - 12.0f, row.Y + 17.0f, current, hover);
        y += 34.0f;
    }

    y += 6.0f;
    draw::DrawLine(graphics, 18.0f, y, w - 18.0f, y, palette_.divider, 1.0f);
    y += 7.0f;

    // Settings row.
    {
        const Gdiplus::RectF row(14.0f, y, w - 28.0f, 36.0f);
        const int id = AddClick(row, [this]() {
            HidePanel();
            host_->OnTrayOpenSettings();
        });
        const bool hover = hoverId_ == id || (hasPressed_ && pressed_.id == id);
        if (hover)
            draw::FillRoundRect(graphics, row, 9.0f, palette_.hover);
        draw::StrokeCircle(graphics, row.X + 18.0f, row.Y + 18.0f, 5.2f, palette_.muted, 1.5f);
        draw::FillCircle(graphics, row.X + 18.0f, row.Y + 18.0f, 1.7f, palette_.muted);
        draw::Text(graphics, L"打开设置", *rowFont, Gdiplus::RectF(row.X + 36.0f, row.Y, w - 100.0f, 36.0f), palette_.text);
        Gdiplus::Pen chevron(draw::ToGp(palette_.subtle), 1.6f);
        chevron.SetStartCap(Gdiplus::LineCapRound);
        chevron.SetEndCap(Gdiplus::LineCapRound);
        graphics.DrawLine(&chevron, row.GetRight() - 22.0f, row.Y + 13.0f, row.GetRight() - 17.0f, row.Y + 18.0f);
        graphics.DrawLine(&chevron, row.GetRight() - 17.0f, row.Y + 18.0f, row.GetRight() - 22.0f, row.Y + 23.0f);
        y += 36.0f;
    }
    // Exit row.
    {
        const Gdiplus::RectF row(14.0f, y, w - 28.0f, 36.0f);
        const int id = AddClick(row, [this]() {
            HidePanel();
            host_->OnTrayExit();
        });
        const bool hover = hoverId_ == id || (hasPressed_ && pressed_.id == id);
        if (hover)
            draw::FillRoundRect(graphics, row, 9.0f, palette_.dangerSoft);
        draw::FillCircle(graphics, row.X + 18.0f, row.Y + 18.0f, 4.6f, hover ? palette_.danger : palette_.muted);
        draw::Text(graphics, L"退出 ZaYuCursorHalo", *rowFont, Gdiplus::RectF(row.X + 36.0f, row.Y, w - 100.0f, 36.0f),
            hover ? palette_.danger : palette_.muted);
    }

    graphics.Restore(state);
    draw::StrokeRoundRect(graphics, Gdiplus::RectF(0.0f, 0.0f, kLogicalWidth, height), kRadius, palette_.border, 1.0f);
    if (!IsShown())
    {
        hoverId_ = -1;
        hasPressed_ = false;
    }
}
