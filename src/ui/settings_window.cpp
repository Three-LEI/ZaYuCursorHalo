#include "ui/settings_window.h"

#include "core/base.h"
#include "resource.h"

#include <commdlg.h>
#include <shellapi.h>
#include <windowsx.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <cwchar>

namespace
{
constexpr wchar_t kSettingsClass[] = L"ZaYuCursorHalo.Settings";
constexpr float kNavX = 14.0f;
constexpr float kNavWidth = 180.0f;
constexpr float kNavTop = 100.0f;
constexpr float kNavHeight = 44.0f;
constexpr float kNavGap = 5.0f;
constexpr float kFooterLineY = 632.0f;
constexpr float kHeaderDragHeight = 92.0f;

const wchar_t* kPageTitles[] = {
    L"鼠标高亮",
    L"按键显示",
    L"鼠标拖尾",
    L"点击反馈",
    L"计时器",
    L"通用",
    L"关于",
};

const wchar_t* kPageSubtitles[] = {
    L"跟随光标的醒目光环，样式、大小与颜色都在这里",
    L"键帽外观、显示位置、延迟与堆叠，一个页面完成",
    L"跟随鼠标的柔和轨迹，长度、平滑度与发光",
    L"点击波纹与音效分开控制，互不干扰",
    L"正计时与倒计时浮窗，支持分段和拖动",
    L"开机启动、全局快捷键、主题与配置管理",
    L"版本信息、开源仓库与第三方组件",
};

app::Rgba A(app::Rgba color, float alpha)
{
    color.a = static_cast<uint8_t>(std::lround((std::max)(0.0f, (std::min)(1.0f, alpha)) * 255.0f));
    return color;
}

app::Rgba WithScale(app::Rgba color, float factor)
{
    return A(color, color.a / 255.0f * factor);
}

float ClampF(float value, float lo, float hi)
{
    return (std::max)(lo, (std::min)(hi, value));
}

int ClampI(int value, int lo, int hi)
{
    return (std::max)(lo, (std::min)(hi, value));
}

uint32_t HashCombine(uint32_t seed, uint32_t value)
{
    seed ^= value + 0x9E3779B9u + (seed << 6) + (seed >> 2);
    return seed;
}
} // namespace

SettingsWindow::~SettingsWindow()
{
    Shutdown();
}

std::wstring SettingsWindow::PageKey(int page)
{
    static const wchar_t* keys[] = {
        L"highlight", L"keys", L"trail", L"click", L"timer", L"general", L"about",
    };
    return (page >= 0 && page < PageCount()) ? keys[page] : L"page";
}

void SettingsWindow::Shutdown()
{
    if (capturingHotkey_)
        StopHotkeyCapture(true);
    keycaps_.Release();
    LayeredWindow::Destroy();
    if (largeIcon_)
    {
        DestroyIcon(largeIcon_);
        largeIcon_ = nullptr;
    }
    if (smallIcon_)
    {
        DestroyIcon(smallIcon_);
        smallIcon_ = nullptr;
    }
    hits_.clear();
    hoverId_ = -1;
    hasPressed_ = false;
    hasActiveSlider_ = false;
    trailCache_.pixels.clear();
}

bool SettingsWindow::Initialize(HINSTANCE instance, AppSettings* settings, SettingsHost* host, bool screenshotMode)
{
    Shutdown();
    instance_ = instance;
    settings_ = settings;
    host_ = host;
    screenshotMode_ = screenshotMode;
    dark_ = false;
    palette_ = MakePalette(dark_);
    page_ = 0;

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
    keycaps_.Initialize();

    const float dpiScale = app::SystemScale();
    if (screenshotMode_)
    {
        scale_ = 1.0f;
    }
    else
    {
        float fit = 1.0f;
        MONITORINFO info = {};
        info.cbSize = sizeof(info);
        HMONITOR monitor = MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTONEAREST);
        if (monitor && GetMonitorInfoW(monitor, &info))
        {
            const float workWidth = static_cast<float>(info.rcWork.right - info.rcWork.left);
            const float workHeight = static_cast<float>(info.rcWork.bottom - info.rcWork.top);
            // Maximum absolute pixels-per-DIP scale that still lets the whole
            // window fit on the work area. Do not clamp this to 1.0: on a large
            // screen at 125%/150% DPI the UI should keep its true DPI scale.
            fit = (std::min)(
                workWidth / (kLogicalWidth + 2.0f * kShadow),
                workHeight / (kLogicalHeight + 2.0f * kShadow));
        }
        fit = (std::max)(0.55f, fit);
        scale_ = (std::min)(dpiScale, fit);
    }

    fullWidth_ = static_cast<int>(std::ceil((kLogicalWidth + 2.0f * kShadow) * scale_));
    fullHeight_ = static_cast<int>(std::ceil((kLogicalHeight + 2.0f * kShadow) * scale_));
    // The settings window is created hidden at startup. Keep a tiny surface
    // until it is actually opened instead of holding a 4-5 MB layered bitmap
    // for the entire session.
    if (!LayeredWindow::Create(instance_, kSettingsClass, WS_EX_APPWINDOW, 1, 1, L"ZaYuCursorHalo 设置"))
        return false;

    const int bigIcon = GetSystemMetrics(SM_CXICON);
    const int smallIcon = GetSystemMetrics(SM_CXSMICON);
    largeIcon_ = static_cast<HICON>(LoadImageW(instance_, MAKEINTRESOURCEW(IDI_APP), IMAGE_ICON, bigIcon, bigIcon, LR_DEFAULTCOLOR));
    smallIcon_ = static_cast<HICON>(LoadImageW(instance_, MAKEINTRESOURCEW(IDI_APP), IMAGE_ICON, smallIcon, smallIcon, LR_DEFAULTCOLOR));
    if (largeIcon_)
        SendMessageW(hwnd_, WM_SETICON, ICON_BIG, reinterpret_cast<LPARAM>(largeIcon_));
    if (smallIcon_)
        SendMessageW(hwnd_, WM_SETICON, ICON_SMALL, reinterpret_cast<LPARAM>(smallIcon_));
    return true;
}

bool SettingsWindow::EnsureFullSurface()
{
    if (!hwnd_ || fullWidth_ <= 0 || fullHeight_ <= 0)
        return false;
    return EnsureSurface(fullWidth_, fullHeight_);
}

void SettingsWindow::ReleaseFullSurface()
{
    // Only safe/relevant while hidden; the next ShowSettings re-ensures.
    if (IsWindowVisible(hwnd_))
        return;
    surface_.Release();
    trailCache_.pixels.clear();
    trailCache_.key = 0;
    hits_.clear();
    hotkeyButtonHitId_ = -1;
}

std::unique_ptr<Gdiplus::Font> SettingsWindow::MakeFont(float px, bool bold) const
{
    return std::make_unique<Gdiplus::Font>(
        fontFamily_.c_str(),
        px,
        bold ? Gdiplus::FontStyleBold : Gdiplus::FontStyleRegular,
        Gdiplus::UnitPixel);
}

void SettingsWindow::SetDark(bool dark)
{
    dark_ = dark;
    palette_ = MakePalette(dark_);
    if (IsCreated() && settings_ && IsWindowVisible(hwnd_))
        Refresh();
}

bool SettingsWindow::IsOpen() const
{
    return hwnd_ && IsWindowVisible(hwnd_) && !IsIconic(hwnd_);
}

void SettingsWindow::SelectPage(int page)
{
    page_ = ClampI(page, 0, PageCount() - 1);
    ClearStatus();
    if (IsCreated() && IsWindowVisible(hwnd_))
        Refresh();
}

void SettingsWindow::ShowSettings()
{
    if (!hwnd_ || !settings_)
        return;
    palette_ = MakePalette(dark_);
    if (!EnsureFullSurface())
        return;
    if (IsWindowVisible(hwnd_))
    {
        if (IsIconic(hwnd_))
            ShowWindow(hwnd_, SW_RESTORE);
        SetForegroundWindow(hwnd_);
        SetFocus(hwnd_);
        Render();
        PresentContent();
        visible_ = true;
        return;
    }
    Render();
    RECT work = {};
    MONITORINFO info = {};
    info.cbSize = sizeof(info);
    POINT cursor = {};
    GetCursorPos(&cursor);
    HMONITOR monitor = MonitorFromPoint(cursor, MONITOR_DEFAULTTONEAREST);
    if (monitor && GetMonitorInfoW(monitor, &info))
        work = info.rcWork;
    else
        SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
    const int x = work.left + ((work.right - work.left) - surface_.width()) / 2;
    const int y = work.top + ((work.bottom - work.top) - surface_.height()) / 2;
    PresentAt((std::max)(static_cast<int>(work.left), x), (std::max)(static_cast<int>(work.top), y));
    ShowActivate();
    SetFocus(hwnd_);
    hoverId_ = -1;
    trackingLeave_ = false;
}

void SettingsWindow::Refresh()
{
    if (!hwnd_ || !settings_ || !IsWindowVisible(hwnd_))
        return;
    if (!EnsureFullSurface())
        return;
    Render();
    PresentContent();
}

void SettingsWindow::RequestClose()
{
    if (capturingHotkey_)
        StopHotkeyCapture(true);
    if (host_)
        host_->OnSettingsWindowClosed();
    Hide();
    ReleaseFullSurface();
    hoverId_ = -1;
    hasPressed_ = false;
    hasActiveSlider_ = false;
    if (trackingLeave_)
        trackingLeave_ = false;
}

void SettingsWindow::DismissForPlacement()
{
    if (capturingHotkey_)
        StopHotkeyCapture(true);
    Hide();
    ReleaseFullSurface();
    hoverId_ = -1;
    hasPressed_ = false;
    hasActiveSlider_ = false;
}

void SettingsWindow::OnPlacementFinished(bool confirmed)
{
    page_ = 1;
    SetStatus(confirmed ? L"自定义按键位置已保存。" : L"已取消自定义按键位置。", !confirmed);
    ShowSettings();
}

void SettingsWindow::RenderPageForScreenshot(int page, const std::wstring& path)
{
    page_ = std::max(0, std::min(PageCount() - 1, page));
    hoverId_ = -1;
    hasPressed_ = false;
    hasActiveSlider_ = false;
    if (!EnsureFullSurface())
        return;
    Render();
    SavePng(path);
}

void SettingsWindow::SetStatus(const std::wstring& text, bool error)
{
    status_ = text;
    statusError_ = error;
}

void SettingsWindow::ClearStatus()
{
    status_.clear();
    statusError_ = false;
}

void SettingsWindow::Commit(SettingsDomain domain)
{
    if (host_)
        host_->OnSettingsChanged(domain);
}

// ---------------------------------------------------------------------------
// Hit testing and mouse handling
// ---------------------------------------------------------------------------

int SettingsWindow::AddClick(const Gdiplus::RectF& rect, std::function<void()> callback)
{
    HitTarget hit;
    hit.id = nextHitId_++;
    hit.rect = rect;
    hit.onClick = std::move(callback);
    hits_.push_back(std::move(hit));
    return hits_.back().id;
}

int SettingsWindow::AddSlider(
    const Gdiplus::RectF& hitRect,
    float trackX,
    float trackWidth,
    int minV,
    int maxV,
    int step,
    std::function<void(int)> onSlide)
{
    HitTarget hit;
    hit.id = nextHitId_++;
    hit.rect = hitRect;
    hit.slider = true;
    hit.slideX = trackX;
    hit.slideWidth = (std::max)(1.0f, trackWidth);
    hit.minValue = minV;
    hit.maxValue = maxV;
    hit.step = (std::max)(1, step);
    hit.onSlide = std::move(onSlide);
    hits_.push_back(std::move(hit));
    return hits_.back().id;
}

SettingsWindow::PointF2 SettingsWindow::ToLogical(LPARAM lParam) const
{
    const float x = static_cast<float>(GET_X_LPARAM(lParam));
    const float y = static_cast<float>(GET_Y_LPARAM(lParam));
    return PointF2{x / scale_ - kShadow, y / scale_ - kShadow};
}

const SettingsWindow::HitTarget* SettingsWindow::FindHit(float x, float y) const
{
    for (auto it = hits_.rbegin(); it != hits_.rend(); ++it)
    {
        if (x >= it->rect.X && x <= it->rect.GetRight() && y >= it->rect.Y && y <= it->rect.GetBottom())
            return &*it;
    }
    return nullptr;
}

bool SettingsWindow::PointInsidePanel(float x, float y) const
{
    if (x < 0.0f || y < 0.0f || x > kLogicalWidth || y > kLogicalHeight)
        return false;
    const float r = kRadius;
    const float cx = (x < r) ? r : (x > kLogicalWidth - r ? kLogicalWidth - r : x);
    const float cy = (y < r) ? r : (y > kLogicalHeight - r ? kLogicalHeight - r : y);
    const float dx = x - cx;
    const float dy = y - cy;
    return dx * dx + dy * dy <= r * r + 0.01f || (x >= r && x <= kLogicalWidth - r) || (y >= r && y <= kLogicalHeight - r);
}

void SettingsWindow::RefreshHoverFromCursor()
{
    if (!visible_ || screenshotMode_)
    {
        hoverId_ = -1;
        return;
    }
    POINT cursor = {};
    if (!GetCursorPos(&cursor))
    {
        hoverId_ = -1;
        return;
    }
    ScreenToClient(hwnd_, &cursor);
    const float x = static_cast<float>(cursor.x) / scale_ - kShadow;
    const float y = static_cast<float>(cursor.y) / scale_ - kShadow;
    const HitTarget* hit = FindHit(x, y);
    hoverId_ = hit ? hit->id : -1;
}

void SettingsWindow::ApplySliderX(int x)
{
    if (!hasActiveSlider_)
        return;
    const float t = ClampF((static_cast<float>(x) - activeSlider_.slideX) / activeSlider_.slideWidth, 0.0f, 1.0f);
    int value = activeSlider_.minValue + static_cast<int>(std::lround(t * static_cast<float>(activeSlider_.maxValue - activeSlider_.minValue)));
    const int step = (std::max)(1, activeSlider_.step);
    value = activeSlider_.minValue + static_cast<int>(std::lround(static_cast<double>(value - activeSlider_.minValue) / step)) * step;
    value = ClampI(value, activeSlider_.minValue, activeSlider_.maxValue);
    if (activeSlider_.onSlide)
        activeSlider_.onSlide(value);
    if (capturingHotkey_)
        StopHotkeyCapture(true);
    Refresh();
}

LRESULT SettingsWindow::OnMessage(UINT message, WPARAM wParam, LPARAM lParam)
{
    switch (message)
    {
    case WM_NCHITTEST:
    {
        POINT pt = {GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
        ScreenToClient(hwnd_, &pt);
        const float x = static_cast<float>(pt.x) / scale_ - kShadow;
        const float y = static_cast<float>(pt.y) / scale_ - kShadow;
        if (!PointInsidePanel(x, y))
            return HTTRANSPARENT;
        if (FindHit(x, y))
            return HTCLIENT;
        if (y < kHeaderDragHeight)
            return HTCAPTION;
        return HTCLIENT;
    }
    case WM_MOUSEACTIVATE:
        return MA_ACTIVATE;
    case WM_SETCURSOR:
        if (LOWORD(lParam) == HTCLIENT)
        {
            const bool hand = hoverId_ >= 0 || hasPressed_ || hasActiveSlider_;
            SetCursor(LoadCursorW(nullptr, hand ? IDC_HAND : IDC_ARROW));
            return TRUE;
        }
        break;
    case WM_LBUTTONDOWN:
    {
        const PointF2 p = ToLogical(lParam);
        const HitTarget* hit = FindHit(p.x, p.y);
        if (capturingHotkey_ && (!hit || hit->id != hotkeyButtonHitId_))
            StopHotkeyCapture(true);
        if (!hit)
        {
            if (IsCreated())
                Refresh();
            return 0;
        }
        hoverId_ = hit->id;
        if (hit->slider)
        {
            activeSlider_ = *hit;
            hasActiveSlider_ = true;
            hasPressed_ = false;
            SetCapture(hwnd_);
            ApplySliderX(static_cast<int>(std::lround(p.x)));
        }
        else
        {
            pressedHit_ = *hit;
            hasPressed_ = true;
            hasActiveSlider_ = false;
            SetCapture(hwnd_);
            Refresh();
        }
        return 0;
    }
    case WM_MOUSEMOVE:
    {
        const PointF2 p = ToLogical(lParam);
        if (hasActiveSlider_)
        {
            ApplySliderX(static_cast<int>(std::lround(p.x)));
            return 0;
        }
        const HitTarget* hit = FindHit(p.x, p.y);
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
        if (!hasPressed_ && !hasActiveSlider_ && hoverId_ != -1)
        {
            hoverId_ = -1;
            Refresh();
        }
        return 0;
    case WM_LBUTTONUP:
    {
        if (hasActiveSlider_)
        {
            hasActiveSlider_ = false;
            if (GetCapture() == hwnd_)
                ReleaseCapture();
            return 0;
        }
        if (!hasPressed_)
            return 0;
        const PointF2 p = ToLogical(lParam);
        HitTarget hit = pressedHit_;
        hasPressed_ = false;
        pressedHit_ = HitTarget();
        if (GetCapture() == hwnd_)
            ReleaseCapture();
        const bool inside = p.x >= hit.rect.X && p.x <= hit.rect.GetRight() &&
            p.y >= hit.rect.Y && p.y <= hit.rect.GetBottom();
        if (inside && hit.onClick)
        {
            hoverId_ = -1;
            auto callback = std::move(hit.onClick);
            callback();
            if (IsCreated())
                Refresh();
        }
        else
        {
            Refresh();
        }
        return 0;
    }
    case WM_CAPTURECHANGED:
        if (hasActiveSlider_ || hasPressed_)
        {
            hasActiveSlider_ = false;
            hasPressed_ = false;
            Refresh();
        }
        return 0;
    case WM_KEYDOWN:
        if (wParam == VK_ESCAPE)
        {
            if (suppressEscKeyDown_ && app::NowMs() - suppressEscAt_ < 250)
            {
                suppressEscKeyDown_ = false;
                return 0;
            }
            if (capturingHotkey_)
            {
                StopHotkeyCapture(true);
                SetStatus(L"已取消录制。");
                Refresh();
            }
            else
            {
                RequestClose();
            }
            return 0;
        }
        return 0;
    case WM_ACTIVATE:
        if (LOWORD(wParam) == WA_INACTIVE)
        {
            if (capturingHotkey_)
            {
                StopHotkeyCapture(true);
                SetStatus(L"窗口失去焦点，已取消录制。");
                Refresh();
            }
            if (GetCapture() == hwnd_)
                ReleaseCapture();
            hasPressed_ = false;
            hasActiveSlider_ = false;
            hoverId_ = -1;
        }
        else if (LOWORD(wParam) == WA_ACTIVE && trackingLeave_ == false)
        {
            RefreshHoverFromCursor();
        }
        return 0;
    case WM_SIZE:
        if (wParam == SIZE_MINIMIZED)
        {
            if (capturingHotkey_)
            {
                StopHotkeyCapture(true);
                SetStatus(L"窗口最小化，已取消录制。");
            }
            if (host_)
                host_->OnSettingsWindowMinimized();
        }
        return 0;
    case WM_CLOSE:
        RequestClose();
        return 0;
    case WM_SYSCOMMAND:
        if ((wParam & 0xFFF0) == SC_MAXIMIZE)
            return 0;
        break;
    default:
        break;
    }
    return LayeredWindow::OnMessage(message, wParam, lParam);
}

// ---------------------------------------------------------------------------
// Hotkey capture
// ---------------------------------------------------------------------------

UINT SettingsWindow::CurrentHeldModifiers() const
{
    UINT modifiers = 0;
    if ((GetAsyncKeyState(VK_LCONTROL) & 0x8000) || (GetAsyncKeyState(VK_RCONTROL) & 0x8000))
        modifiers |= MOD_CONTROL;
    if ((GetAsyncKeyState(VK_LSHIFT) & 0x8000) || (GetAsyncKeyState(VK_RSHIFT) & 0x8000))
        modifiers |= MOD_SHIFT;
    if ((GetAsyncKeyState(VK_LMENU) & 0x8000) || (GetAsyncKeyState(VK_RMENU) & 0x8000))
        modifiers |= MOD_ALT;
    if ((GetAsyncKeyState(VK_LWIN) & 0x8000) || (GetAsyncKeyState(VK_RWIN) & 0x8000))
        modifiers |= MOD_WIN;
    return modifiers;
}

void SettingsWindow::BeginHotkeyCapture()
{
    if (capturingHotkey_)
        return;
    if (!host_ || !host_->BeginHotkeyCapture())
    {
        SetStatus(L"暂时无法开始录制快捷键，请稍后重试。", true);
        Refresh();
        return;
    }
    capturingHotkey_ = true;
    suppressEscKeyDown_ = false;
    captureHint_ = L"请同时按住 Ctrl / Alt / Shift / Win，再按一个字母、数字或功能键；Esc 取消。";
    ClearStatus();
    Refresh();
}

void SettingsWindow::StopHotkeyCapture(bool cancelOnHost)
{
    if (!capturingHotkey_)
        return;
    capturingHotkey_ = false;
    captureHint_.clear();
    if (cancelOnHost && host_)
        host_->CancelHotkeyCapture();
}

void SettingsWindow::HandleHotkeyButton()
{
    if (capturingHotkey_)
    {
        StopHotkeyCapture(true);
        SetStatus(L"已取消录制。");
    }
    else
    {
        BeginHotkeyCapture();
    }
}

void SettingsWindow::HandleCaptureKey(UINT vk, bool down)
{
    if (!capturingHotkey_ || !down)
        return;
    if (vk == VK_ESCAPE)
    {
        suppressEscKeyDown_ = true;
        suppressEscAt_ = app::NowMs();
        StopHotkeyCapture(true);
        SetStatus(L"已取消录制。");
        Refresh();
        return;
    }
    if (IsModifierVk(vk))
        return;
    if (!IsSupportedHotkeyKey(vk))
    {
        captureHint_ = L"不支持该按键，请改用字母、数字、F1–F11、方向键或功能键。";
        Refresh();
        return;
    }
    const UINT modifiers = CurrentHeldModifiers();
    if (modifiers == 0)
    {
        captureHint_ = L"需要同时按住至少一个修饰键（Ctrl / Alt / Shift / Win）。";
        Refresh();
        return;
    }
    HotkeyBinding binding{modifiers, vk};
    std::wstring error;
    const bool ok = host_ && host_->CommitHotkey(binding, error);
    capturingHotkey_ = false;
    captureHint_.clear();
    if (ok)
        SetStatus(L"全局快捷键已更新为 " + FormatHotkey(binding) + L"。");
    else
        SetStatus(error.empty() ? L"无法注册该快捷键，请换一个组合。" : error, true);
    Refresh();
}

// ---------------------------------------------------------------------------
// Dialogs and links
// ---------------------------------------------------------------------------

bool SettingsWindow::ChooseColorDialog(unsigned current, unsigned& result)
{
    static COLORREF customColors[16] = {};
    CHOOSECOLORW dialog = {};
    dialog.lStructSize = sizeof(dialog);
    dialog.hwndOwner = hwnd_;
    dialog.rgbResult = RGB((current >> 16) & 0xFF, (current >> 8) & 0xFF, current & 0xFF);
    dialog.lpCustColors = customColors;
    dialog.Flags = CC_FULLOPEN | CC_RGBINIT | CC_ANYCOLOR;
    if (ChooseColorW(&dialog))
    {
        const COLORREF color = dialog.rgbResult;
        result = (static_cast<unsigned>(GetRValue(color)) << 16) |
            (static_cast<unsigned>(GetGValue(color)) << 8) |
            static_cast<unsigned>(GetBValue(color));
        return true;
    }
    return false;
}

void SettingsWindow::ImportSoundDialog()
{
    wchar_t file[1024] = {};
    OPENFILENAMEW dialog = {};
    dialog.lStructSize = sizeof(dialog);
    dialog.hwndOwner = hwnd_;
    dialog.lpstrFilter = L"音频文件 (*.wav;*.mp3)\0*.wav;*.mp3\0WAV 文件 (*.wav)\0*.wav\0MP3 文件 (*.mp3)\0*.mp3\0\0";
    dialog.lpstrFile = file;
    dialog.nMaxFile = _countof(file);
    dialog.lpstrTitle = L"选择点击音效";
    dialog.Flags = OFN_EXPLORER | OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_HIDEREADONLY;
    if (!GetOpenFileNameW(&dialog) || !host_ || !settings_)
        return;
    std::wstring error;
    if (host_->ImportClickSoundFile(file, error))
        SetStatus(L"已导入自定义音效：" + app::FileNameOf(settings_->clickSoundFile));
    else
        SetStatus(error.empty() ? L"无法导入该音频文件。" : error, true);
}

void SettingsWindow::OpenConfigFolder()
{
    const std::wstring directory = app::GetConfigDirectory();
    app::EnsureDirectory(directory);
    if (reinterpret_cast<INT_PTR>(ShellExecuteW(hwnd_, L"open", directory.c_str(), nullptr, nullptr, SW_SHOWNORMAL)) <= 32)
        SetStatus(L"无法打开配置文件夹。", true);
}

void SettingsWindow::PreviewSound(bool right)
{
    if (host_)
        host_->PreviewClickSound(right);
}

void SettingsWindow::OpenUrl(const wchar_t* url)
{
    ShellExecuteW(hwnd_, L"open", url, nullptr, nullptr, SW_SHOWNORMAL);
}

void SettingsWindow::CopyRepositoryUrl()
{
    const std::wstring text = app::kRepositoryUrl;
    bool ok = false;
    if (OpenClipboard(hwnd_))
    {
        if (EmptyClipboard())
        {
            const size_t bytes = (text.size() + 1) * sizeof(wchar_t);
            HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE, bytes);
            if (memory)
            {
                void* target = GlobalLock(memory);
                if (target)
                {
                    std::memcpy(target, text.c_str(), bytes);
                    GlobalUnlock(memory);
                    if (SetClipboardData(CF_UNICODETEXT, memory))
                        ok = true;
                    else
                        GlobalFree(memory);
                }
                else
                {
                    GlobalFree(memory);
                }
            }
        }
        CloseClipboard();
    }
    SetStatus(ok ? L"仓库地址已复制到剪贴板。" : L"无法写入剪贴板，请稍后重试。", !ok);
}

// ---------------------------------------------------------------------------
// Main rendering
// ---------------------------------------------------------------------------

void SettingsWindow::Render()
{
    if (!settings_ || !surface_.Valid())
        return;
    hits_.clear();
    nextHitId_ = 1;
    hotkeyButtonHitId_ = -1;
    palette_ = MakePalette(dark_);

    Gdiplus::Graphics graphics(surface_.bitmap());
    graphics.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
    graphics.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
    graphics.SetTextRenderingHint(Gdiplus::TextRenderingHintClearTypeGridFit);
    graphics.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
    graphics.Clear(Gdiplus::Color(0, 0, 0, 0));
    graphics.ScaleTransform(scale_, scale_);

    const Gdiplus::RectF panel(kShadow, kShadow, kLogicalWidth, kLogicalHeight);
    draw::SoftShadow(graphics, panel, kRadius, 15.0f, 4.0f, dark_ ? 150 : 70, 10);

    graphics.TranslateTransform(kShadow, kShadow);
    {
        Gdiplus::GraphicsPath panelPath;
        draw::AddRoundRect(panelPath, Gdiplus::RectF(0.0f, 0.0f, kLogicalWidth, kLogicalHeight), kRadius);
        Gdiplus::Region region(&panelPath);
        const Gdiplus::GraphicsState state = graphics.Save();
        graphics.SetClip(&region, Gdiplus::CombineModeReplace);

        draw::FillRoundRect(
            graphics,
            Gdiplus::RectF(0.0f, 0.0f, kLogicalWidth, kLogicalHeight),
            kRadius,
            palette_.window);
        // Sidebar background clipped to the rounded panel.
        draw::FillRoundRect(graphics, Gdiplus::RectF(0.0f, 0.0f, kSidebar + kRadius, kLogicalHeight), 0.0f, palette_.sidebar);
        draw::DrawLine(graphics, kSidebar, 0.0f, kSidebar, kLogicalHeight, WithScale(palette_.border, 0.85f), 1.0f);

        RenderSidebar(graphics);
        RenderHeader(graphics);
        switch (page_)
        {
        case 0: RenderHighlightPage(graphics); break;
        case 1: RenderKeysPage(graphics); break;
        case 2: RenderTrailPage(graphics); break;
        case 3: RenderClickPage(graphics); break;
        case 4: RenderTimerPage(graphics); break;
        case 5: RenderGeneralPage(graphics); break;
        default: RenderAboutPage(graphics); break;
        }
        RenderFooter(graphics);
        graphics.Restore(state);
    }
    draw::StrokeRoundRect(
        graphics,
        Gdiplus::RectF(0.0f, 0.0f, kLogicalWidth, kLogicalHeight),
        kRadius,
        WithScale(palette_.border, 1.0f),
        1.0f);

    if (!visible_ || screenshotMode_)
    {
        hoverId_ = -1;
        hasPressed_ = false;
        hasActiveSlider_ = false;
    }
}

// ---------------------------------------------------------------------------
// Chrome: sidebar, header, footer
// ---------------------------------------------------------------------------

void SettingsWindow::RenderSidebar(Gdiplus::Graphics& graphics)
{
    const app::Rgba accent = AccentColor(*settings_);
    const app::Rgba accentInk = ContrastText(accent);

    // Brand mark.
    const float logoX = 34.0f;
    const float logoY = 42.0f;
    draw::FillCircle(graphics, logoX, logoY, 15.0f, A(accent, 0.16f));
    draw::StrokeCircle(graphics, logoX, logoY, 9.5f, accent, 2.2f);
    draw::FillCircle(graphics, logoX, logoY, 3.2f, accent);

    auto brandFont = MakeFont(15.0f, true);
    auto smallFont = MakeFont(10.5f, false);
    draw::Text(graphics, L"ZaYuCursorHalo", *brandFont, Gdiplus::RectF(56.0f, 26.0f, 140.0f, 24.0f), palette_.text);
    draw::Text(graphics, L"Win7 桌面增强", *smallFont, Gdiplus::RectF(57.0f, 49.0f, 130.0f, 18.0f), palette_.muted);

    for (int i = 0; i < PageCount(); ++i)
    {
        const float y = kNavTop + static_cast<float>(i) * (kNavHeight + kNavGap);
        const Gdiplus::RectF rect(kNavX, y, kNavWidth, kNavHeight);
        const int id = AddClick(rect, [this, i]() {
            if (capturingHotkey_)
                StopHotkeyCapture(true);
            page_ = i;
            ClearStatus();
            hoverId_ = -1;
        });
        const bool selected = page_ == i;
        const bool hover = hoverId_ == id;
        if (selected)
        {
            draw::FillRoundRect(graphics, rect, 12.0f, accent);
            draw::SoftShadow(graphics, Gdiplus::RectF(rect.X + 2.0f, rect.Y + 3.0f, rect.Width - 4.0f, rect.Height - 2.0f), 12.0f, 4.0f, 2.0f, 26, 4);
            draw::FillRoundRect(graphics, rect, 12.0f, accent);
        }
        else if (hover)
        {
            draw::FillRoundRect(graphics, rect, 12.0f, palette_.hover);
        }
        const app::Rgba foreground = selected ? accentInk : (hover ? palette_.text : palette_.muted);
        DrawNavIcon(graphics, i, rect.X + 26.0f, rect.Y + rect.Height * 0.5f, foreground);
        auto navFont = MakeFont(13.2f, selected);
        draw::Text(graphics, kPageTitles[i], *navFont, Gdiplus::RectF(rect.X + 46.0f, rect.Y, rect.Width - 54.0f, rect.Height), foreground);
    }

    auto tinyFont = MakeFont(10.3f, false);
    draw::Text(graphics, L"版本 1.0.0 · Win7 SP1 x86", *tinyFont, Gdiplus::RectF(22.0f, 606.0f, 170.0f, 18.0f), palette_.subtle);
    draw::Text(graphics, app::kCredit, *tinyFont, Gdiplus::RectF(22.0f, 628.0f, 170.0f, 18.0f), palette_.subtle);
}

void SettingsWindow::RenderHeader(Gdiplus::Graphics& graphics)
{
    auto titleFont = MakeFont(25.0f, true);
    auto subtitleFont = MakeFont(12.0f, false);
    draw::Text(graphics, kPageTitles[page_], *titleFont, Gdiplus::RectF(kContentX, 18.0f, 500.0f, 38.0f), palette_.text);
    draw::Text(graphics, kPageSubtitles[page_], *subtitleFont, Gdiplus::RectF(kContentX, 58.0f, 520.0f, 22.0f), palette_.muted);

    // Status indicator: read only, intentionally not clickable.
    const bool running = settings_->enabled;
    const app::Rgba dotColor = running ? palette_.success : palette_.muted;
    const Gdiplus::RectF pill(744.0f, 23.0f, 128.0f, 30.0f);
    draw::FillRoundRect(graphics, pill, 15.0f, running ? WithScale(palette_.success, 0.12f) : palette_.control);
    draw::FillCircle(graphics, pill.X + 17.0f, pill.Y + pill.Height * 0.5f, 3.5f, dotColor);
    auto statusFont = MakeFont(11.0f, false);
    draw::Text(graphics, running ? L"高亮运行中" : L"高亮已暂停", *statusFont,
        Gdiplus::RectF(pill.X + 28.0f, pill.Y, pill.Width - 34.0f, pill.Height),
        running ? palette_.text : palette_.muted);

    const Gdiplus::RectF minRect(900.0f, 23.0f, 30.0f, 30.0f);
    const Gdiplus::RectF closeRect(936.0f, 23.0f, 30.0f, 30.0f);
    const int minId = AddClick(minRect, [this]() {
        ShowWindow(hwnd_, SW_MINIMIZE);
    });
    const int closeId = AddClick(closeRect, [this]() {
        RequestClose();
    });
    if (hoverId_ == minId)
        draw::FillRoundRect(graphics, minRect, 9.0f, palette_.hover);
    DrawWindowIcon(graphics, false, hoverId_ == minId ? palette_.text : palette_.muted);
    if (hoverId_ == closeId)
        draw::FillRoundRect(graphics, closeRect, 9.0f, palette_.dangerSoft);
    DrawWindowIcon(graphics, true, hoverId_ == closeId ? palette_.danger : palette_.muted);
}

void SettingsWindow::RenderFooter(Gdiplus::Graphics& graphics)
{
    draw::DrawLine(graphics, kContentX, kFooterLineY, kContentX + kContentWidth, kFooterLineY, palette_.divider, 1.0f);
    std::wstring text;
    app::Rgba color = palette_.muted;
    if (capturingHotkey_)
    {
        text = captureHint_.empty() ? L"请按下新的快捷键组合；按 Esc 取消。" : captureHint_;
        color = AccentInk(AccentColor(*settings_), palette_, dark_);
    }
    else if (!status_.empty())
    {
        text = status_;
        color = statusError_ ? palette_.danger : (dark_ ? palette_.text : app::Mix(palette_.muted, palette_.text, 0.5f));
    }
    else
    {
        text = L"更改即时生效并自动保存";
    }
    auto footerFont = MakeFont(10.8f, false);
    draw::Text(graphics, text, *footerFont, Gdiplus::RectF(kContentX, 641.0f, kContentWidth, 20.0f), color);
}

void SettingsWindow::DrawWindowIcon(Gdiplus::Graphics& graphics, bool close, app::Rgba color)
{
    const float cx = close ? 951.0f : 915.0f;
    const float cy = 38.0f;
    const float arm = 5.0f;
    Gdiplus::Pen pen(draw::ToGp(color), 1.6f);
    pen.SetStartCap(Gdiplus::LineCapRound);
    pen.SetEndCap(Gdiplus::LineCapRound);
    if (close)
    {
        graphics.DrawLine(&pen, cx - arm, cy - arm, cx + arm, cy + arm);
        graphics.DrawLine(&pen, cx + arm, cy - arm, cx - arm, cy + arm);
    }
    else
    {
        graphics.DrawLine(&pen, cx - arm, cy + 1.0f, cx + arm, cy + 1.0f);
    }
}

void SettingsWindow::DrawBadge(Gdiplus::Graphics& graphics, float x, float y, const std::wstring& text, app::Rgba fill, app::Rgba textColor)
{
    auto font = MakeFont(10.0f, false);
    const Gdiplus::SizeF size = draw::MeasureText(graphics, text, *font);
    const Gdiplus::RectF rect(x, y, size.Width + 20.0f, 24.0f);
    draw::FillRoundRect(graphics, rect, 12.0f, fill);
    draw::Text(graphics, text, *font, rect, textColor, draw::TextAlign::Center);
}

void SettingsWindow::DrawCursorGlyph(Gdiplus::Graphics& graphics, float x, float y, float scale)
{
    Gdiplus::PointF points[7] = {
        Gdiplus::PointF(x, y),
        Gdiplus::PointF(x + 1.5f * scale, y + 20.0f * scale),
        Gdiplus::PointF(x + 6.0f * scale, y + 15.0f * scale),
        Gdiplus::PointF(x + 10.0f * scale, y + 23.0f * scale),
        Gdiplus::PointF(x + 13.2f * scale, y + 21.4f * scale),
        Gdiplus::PointF(x + 9.2f * scale, y + 13.6f * scale),
        Gdiplus::PointF(x + 15.8f * scale, y + 13.4f * scale),
    };
    Gdiplus::SolidBrush fill(draw::ToGp(app::Rgb(0xFFFFFF)));
    Gdiplus::Pen outline(draw::ToGp(app::Rgb(0x1B2233)), 1.3f * scale);
    outline.SetLineJoin(Gdiplus::LineJoinRound);
    graphics.FillPolygon(&fill, points, 7);
    graphics.DrawPolygon(&outline, points, 7);
}
