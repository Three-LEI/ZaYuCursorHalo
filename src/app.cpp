#include "app.h"

#include "core/base.h"
#include "resource.h"

#include <shellapi.h>
#include <windowsx.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cwchar>
#include <mmsystem.h>

#ifndef NIN_SELECT
#define NIN_SELECT (WM_USER + 0)
#endif
#ifndef NIN_KEYSELECT
#define NIN_KEYSELECT (WM_USER + 1)
#endif
#ifndef NIF_SHOWTIP
#define NIF_SHOWTIP 0x00000080
#endif
#ifndef NOTIFYICON_VERSION_4
#define NOTIFYICON_VERSION_4 4
#endif

namespace
{
constexpr wchar_t kCatcherClass[] = L"ZaYuCursorHalo.Catcher";
constexpr UINT kSaveDelayMs = 500;
constexpr uint64_t kHookSilenceThresholdMs = 50;
constexpr uint64_t kFastPollIdleMs = 250;

uint64_t SteadyMs()
{
    using namespace std::chrono;
    return static_cast<uint64_t>(duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count());
}

const UINT kClickLeftIds[] = {
    IDR_CLICK_LEFT,
    IDR_CLICK_SOFT_LEFT,
    IDR_CLICK_CRISP_LEFT,
    IDR_CLICK_WOOD_LEFT,
    IDR_CLICK_SYNTH_LEFT,
};

const UINT kClickRightIds[] = {
    IDR_CLICK_RIGHT,
    IDR_CLICK_SOFT_RIGHT,
    IDR_CLICK_CRISP_RIGHT,
    IDR_CLICK_WOOD_RIGHT,
    IDR_CLICK_SYNTH_RIGHT,
};

struct ForegroundOrderContext
{
    const std::vector<HWND>* overlays = nullptr;
    HWND foreground = nullptr;
    bool seenForeground = false;
    bool foregroundAbove = false;
};

// Menus, tooltips, IME candidates and the Start/Alt-Tab flyouts are allowed to
// stay above our effects. Without this, a frequent topmost guard would fight
// interactive shell UI and make it harder to use.
bool IsTransientShellPopup(HWND hwnd)
{
    wchar_t className[128] = {};
    if (GetClassNameW(hwnd, className, _countof(className)) == 0)
        return false;
    if (wcscmp(className, L"#32768") == 0)
        return true;
    static const wchar_t* kTransientClasses[] = {
        L"tooltips_class32",
        L"IME",
        L"MSCTFIME UI",
        L"SoPY_Status",
        L"SoPY_UI",
        L"SoPY_Hint",
        L"Sogou_TSF_UI",
        L"TaskSwitcherWnd",
        L"MultitaskingViewFrame",
        L"DV2ControlHost",
        L"Windows.UI.Core.CoreWindow",
        L"Xaml_WindowedPopupClass",
        L"NotifyIconOverflowWindow",
        L"TaskListThumbnailWnd",
    };
    for (const wchar_t* name : kTransientClasses)
    {
        if (_wcsicmp(className, name) == 0)
            return true;
    }
    return false;
}

// EnumWindows walks top-level windows from front to back. If the foreground
// window appears before one of our overlay windows, that overlay is actually
// covered even though WS_EX_TOPMOST may still be set on both.
BOOL CALLBACK ForegroundOrderProc(HWND hwnd, LPARAM lParam)
{
    ForegroundOrderContext* context = reinterpret_cast<ForegroundOrderContext*>(lParam);
    if (!context || !context->overlays || context->foregroundAbove)
        return FALSE;
    if (hwnd == context->foreground)
    {
        context->seenForeground = true;
        return TRUE;
    }
    if (context->seenForeground &&
        std::find(context->overlays->begin(), context->overlays->end(), hwnd) != context->overlays->end())
    {
        context->foregroundAbove = true;
        return FALSE;
    }
    return TRUE;
}
} // namespace

App::~App()
{
    Shutdown();
}

int App::Run(HINSTANCE instance, bool openSettings, bool openTrayPanel, bool quiet)
{
    instance_ = instance;
    quiet_ = quiet;
    if (!Initialize(openSettings, openTrayPanel, quiet))
    {
        Shutdown();
        return 1;
    }

    MSG message = {};
    int exitCode = 0;
    for (;;)
    {
        const BOOL result = GetMessageW(&message, nullptr, 0, 0);
        if (result == 0)
            break;
        if (result == -1)
        {
            exitCode = 1;
            break;
        }
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
    Shutdown();
    return exitCode;
}

void App::ShowFatal(const wchar_t* message) const
{
    if (quiet_)
        return;
    MessageBoxW(nullptr, message, app::kAppName, MB_OK | MB_ICONERROR);
}

void App::ShowWarning(const wchar_t* message) const
{
    if (quiet_)
        return;
    HWND owner = settingsWindow_.IsOpen() ? settingsWindow_.hwnd() : nullptr;
    MessageBoxW(owner, message, app::kAppName, MB_OK | MB_ICONWARNING);
}

bool App::Initialize(bool openSettings, bool openTrayPanel, bool quiet)
{
    quiet_ = quiet;
    Gdiplus::GdiplusStartupInput gdiplusInput;
    if (Gdiplus::GdiplusStartup(&gdiplusToken_, &gdiplusInput, nullptr) != Gdiplus::Ok)
    {
        ShowFatal(L"无法初始化 GDI+，程序无法继续。");
        return false;
    }
    gdiplusStarted_ = true;

    configPath_ = app::GetConfigPath();
    settings_ = LoadSettings(configPath_);
    settings_.timerCountdownMinutes = ClampCountdownMinutes(settings_.timerCountdownMinutes);
    dark_ = ResolveDarkTheme(settings_.theme);

    WNDCLASSEXW mainClass = {};
    mainClass.cbSize = sizeof(mainClass);
    mainClass.lpfnWndProc = &App::MainProc;
    mainClass.hInstance = instance_;
    mainClass.lpszClassName = app::kMainClass;
    mainClass.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    if (!RegisterClassExW(&mainClass) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS)
    {
        ShowFatal(L"无法注册主窗口类。");
        return false;
    }
    mainClassRegistered_ = true;

    WNDCLASSEXW catcherClass = {};
    catcherClass.cbSize = sizeof(catcherClass);
    catcherClass.lpfnWndProc = &App::CatcherProc;
    catcherClass.hInstance = instance_;
    catcherClass.lpszClassName = kCatcherClass;
    catcherClass.hCursor = LoadCursorW(nullptr, IDC_CROSS);
    if (!RegisterClassExW(&catcherClass) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS)
    {
        ShowFatal(L"无法注册定位窗口类。");
        return false;
    }
    catcherClassRegistered_ = true;

    hwnd_ = CreateWindowExW(
        0,
        app::kMainClass,
        app::kAppName,
        WS_OVERLAPPED,
        0,
        0,
        0,
        0,
        nullptr,
        nullptr,
        instance_,
        this);
    if (!hwnd_)
    {
        ShowFatal(L"无法创建主窗口。");
        return false;
    }
    taskbarCreatedMessage_ = RegisterWindowMessageW(L"TaskbarCreated");

    const int smallCx = GetSystemMetrics(SM_CXSMICON);
    const int smallCy = GetSystemMetrics(SM_CYSMICON);
    trayActive_ = static_cast<HICON>(LoadImageW(instance_, MAKEINTRESOURCEW(IDI_TRAY_ACTIVE), IMAGE_ICON, smallCx, smallCy, LR_DEFAULTCOLOR));
    trayPaused_ = static_cast<HICON>(LoadImageW(instance_, MAKEINTRESOURCEW(IDI_TRAY_PAUSED), IMAGE_ICON, smallCx, smallCy, LR_DEFAULTCOLOR));
    if (!trayActive_ || !trayPaused_)
    {
        ShowFatal(L"无法加载托盘图标。");
        return false;
    }
    AddTrayIcon();

    if (!settingsWindow_.Initialize(instance_, &settings_, this, false))
    {
        ShowFatal(L"无法创建设置窗口。");
        return false;
    }
    settingsWindow_.SetDark(dark_);
    if (!trayPanel_.Create(instance_, &settings_, this))
    {
        ShowFatal(L"无法创建托盘面板。");
        return false;
    }
    trayPanel_.SetDark(dark_);

    const bool haloOk = halo_.Create(instance_);
    const bool keysOk = keys_.Create(instance_);
    const bool trailOk = trail_.Create(instance_);
    const bool rippleOk = ripples_.Create(instance_);
    const bool timerOk = timer_.Create(instance_, this);
    if (!haloOk || !keysOk || !trailOk || !rippleOk || !timerOk)
    {
        ShowFatal(L"无法创建叠加层窗口。");
        return false;
    }
    if (!sound_.Start(instance_))
        ShowWarning(L"点击音效初始化失败，其他功能不受影响。");

    if (!ApplyAutoStart(settings_.startWithWindows))
        ShowWarning(L"无法同步开机启动设置，请检查当前用户注册表权限。");

    ApplyAll();

    if (TryRegisterHotkey(settings_.hotkey))
    {
        hotkeyRegistered_ = true;
    }
    else
    {
        ShowWarning(L"无法注册当前全局快捷键，可能已被其他程序占用。可以到“通用”页重新录制。");
    }

    if (!hooks_.Start(hwnd_))
    {
        if (!hooks_.KeyboardInstalled() && !hooks_.MouseInstalled())
            ShowWarning(L"无法安装输入钩子；按键显示、鼠标拖尾唤醒可能无法工作。");
        else if (!hooks_.KeyboardInstalled())
            ShowWarning(L"无法安装键盘钩子；按键显示与快捷键录制不可用。");
        else
            ShowWarning(L"无法安装鼠标钩子；鼠标效果可能反应迟缓。");
    }

    if (settings_.firstRun && !openSettings && !openTrayPanel)
        PostMessageW(hwnd_, app::kMsgFirstRun, 0, 0);

    if (openSettings)
        ShowSettingsWindow();
    else if (openTrayPanel)
        OpenTrayPanel(false);

    SetTimer(hwnd_, app::kTimerTopmost, app::kTopmostIntervalMs, nullptr);
    EnsureOverlaysOnTop();
    EnsurePollTimer();
    return true;
}

void App::Shutdown()
{
    if (shutdown_)
        return;
    shutdown_ = true;
    if (hwnd_)
    {
        KillTimer(hwnd_, app::kTimerFrame);
        KillTimer(hwnd_, app::kTimerPoll);
        KillTimer(hwnd_, app::kTimerSave);
        KillTimer(hwnd_, app::kTimerTopmost);
    }
    frameTimer_ = false;
    pollTimer_ = false;
    saveTimer_ = false;
    if (fastPollActive_)
    {
        timeEndPeriod(1);
        fastPollActive_ = false;
    }

    if (placementActive_)
    {
        placementFinishing_ = true;
        DestroyPlacementCatcher();
        keys_.EndPlacement();
        placementActive_ = false;
        placementFinishing_ = false;
    }
    SaveNow(true);

    hotkeyCaptureActive_ = false;
    if (hotkeyRegistered_ && hwnd_)
        UnregisterHotKey(hwnd_, kHotkeyId);
    hotkeyRegistered_ = false;

    settingsWindow_.Shutdown();
    trayPanel_.Shutdown();
    timer_.Destroy();
    keys_.Destroy();
    trail_.Destroy();
    halo_.Destroy();
    ripples_.Destroy();
    sound_.Stop();
    hooks_.Stop();
    RemoveTrayIcon();

    if (trayActive_)
    {
        DestroyIcon(trayActive_);
        trayActive_ = nullptr;
    }
    if (trayPaused_)
    {
        DestroyIcon(trayPaused_);
        trayPaused_ = nullptr;
    }

    exitRequested_ = true;
    if (hwnd_)
    {
        DestroyWindow(hwnd_);
        hwnd_ = nullptr;
    }
    if (catcherClassRegistered_ && instance_)
    {
        UnregisterClassW(kCatcherClass, instance_);
        catcherClassRegistered_ = false;
    }
    if (mainClassRegistered_ && instance_)
    {
        UnregisterClassW(app::kMainClass, instance_);
        mainClassRegistered_ = false;
    }
    if (gdiplusStarted_)
    {
        Gdiplus::GdiplusShutdown(gdiplusToken_);
        gdiplusToken_ = 0;
        gdiplusStarted_ = false;
    }
}

// ---------------------------------------------------------------------------
// Window messages
// ---------------------------------------------------------------------------

LRESULT CALLBACK App::MainProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam)
{
    App* self = reinterpret_cast<App*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (message == WM_NCCREATE)
    {
        const CREATESTRUCTW* create = reinterpret_cast<const CREATESTRUCTW*>(lParam);
        self = static_cast<App*>(create->lpCreateParams);
        if (self)
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        return TRUE;
    }
    if (!self)
        return DefWindowProcW(hwnd, message, wParam, lParam);
    return self->HandleMainMessage(message, wParam, lParam);
}

LRESULT CALLBACK App::CatcherProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam)
{
    App* self = reinterpret_cast<App*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    switch (message)
    {
    case WM_NCCREATE:
    {
        const CREATESTRUCTW* create = reinterpret_cast<const CREATESTRUCTW*>(lParam);
        self = static_cast<App*>(create->lpCreateParams);
        if (self)
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        return TRUE;
    }
    case WM_NCHITTEST:
        return HTCLIENT;
    case WM_MOUSEACTIVATE:
        return MA_NOACTIVATE;
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT:
    {
        PAINTSTRUCT paint = {};
        BeginPaint(hwnd, &paint);
        EndPaint(hwnd, &paint);
        return 0;
    }
    case WM_LBUTTONUP:
        if (self && self->placementActive_ && !self->placementFinishing_)
        {
            POINT point = {};
            GetCursorPos(&point);
            self->FinishPlacement(true, point);
        }
        return 0;
    case WM_RBUTTONUP:
        if (self && self->placementActive_ && !self->placementFinishing_)
            self->FinishPlacement(false, POINT{});
        return 0;
    default:
        return DefWindowProcW(hwnd, message, wParam, lParam);
    }
}

LRESULT App::HandleMainMessage(UINT message, WPARAM wParam, LPARAM lParam)
{
    if (taskbarCreatedMessage_ != 0 && message == taskbarCreatedMessage_)
    {
        trayAdded_ = false;
        AddTrayIcon();
        return 0;
    }

    switch (message)
    {
    case app::kMsgTray:
        OnTrayCallback(wParam, lParam);
        return 0;
    case app::kMsgKey:
    {
        const uint64_t now = app::NowMs();
        const UINT vk = static_cast<UINT>(wParam);
        const bool down = lParam != 0;
        if (placementActive_)
        {
            if (down && vk == VK_ESCAPE)
                FinishPlacement(false, POINT{});
            return 0;
        }
        if (settingsWindow_.IsCapturingHotkey())
            settingsWindow_.HandleCaptureKey(vk, down);
        keys_.OnKey(vk, down, now);
        if (keys_.NeedsFrame(now))
            KickFrames(70);
        EnsurePollTimer();
        return 0;
    }
    case app::kMsgMouseActivity:
        OnMouseActivity();
        return 0;
    case app::kMsgMouseClick:
        OnMouseClickMessage(wParam, lParam);
        return 0;
    case app::kMsgShowSettings:
        ShowSettingsWindow();
        return 0;
    case app::kMsgFirstRun:
        if (settings_.firstRun && !settingsWindow_.IsOpen())
        {
            if (OpenTrayPanel(true))
            {
                settings_.firstRun = false;
                QueueSave();
            }
        }
        return 0;
    case WM_HOTKEY:
        if (wParam == kHotkeyId)
        {
            ToggleMaster();
            return 0;
        }
        break;
    case WM_TIMER:
        if (wParam == app::kTimerFrame)
        {
            OnFrame();
            return 0;
        }
        if (wParam == app::kTimerPoll)
        {
            OnPoll();
            return 0;
        }
        if (wParam == app::kTimerSave)
        {
            KillTimer(hwnd_, app::kTimerSave);
            saveTimer_ = false;
            SaveNow(false);
            return 0;
        }
        if (wParam == app::kTimerTopmost)
        {
            EnsureOverlaysOnTop();
            return 0;
        }
        break;
    case WM_DISPLAYCHANGE:
        halo_.Invalidate();
        UpdateHaloNow();
        KickFrames(120);
        return 0;
    case WM_SETTINGCHANGE:
        if (settings_.theme == ThemeMode::System && lParam)
        {
            const wchar_t* area = reinterpret_cast<const wchar_t*>(lParam);
            if (area && _wcsicmp(area, L"ImmersiveColorSet") == 0)
            {
                const bool dark = ResolveDarkTheme(ThemeMode::System);
                if (dark != dark_)
                {
                    dark_ = dark;
                    settingsWindow_.SetDark(dark_);
                    trayPanel_.SetDark(dark_);
                    timer_.ApplySettings(settings_, dark_);
                    KickFrames(80);
                }
            }
        }
        return 0;
    case WM_QUERYENDSESSION:
        return TRUE;
    case WM_ENDSESSION:
        if (wParam)
            RequestExit();
        return 0;
    case WM_CLOSE:
        RequestExit();
        return 0;
    case WM_DESTROY:
        if (!exitRequested_)
            PostQuitMessage(0);
        return 0;
    default:
        break;
    }
    return DefWindowProcW(hwnd_, message, wParam, lParam);
}

void App::RequestExit()
{
    if (exitRequested_)
        return;
    exitRequested_ = true;
    PostQuitMessage(0);
}

// ---------------------------------------------------------------------------
// Application state and live updates
// ---------------------------------------------------------------------------

void App::ApplyAll()
{
    dark_ = ResolveDarkTheme(settings_.theme);
    settingsWindow_.SetDark(dark_);
    trayPanel_.SetDark(dark_);
    timer_.ApplySettings(settings_, dark_);
    if (settings_.timerEnabled && settings_.timerAutoStart)
        timer_.Start();
    halo_.Invalidate();
    UpdateHaloNow();
    keys_.Configure(settings_);
    keys_.SetEnabled(settings_.showKeys);
    trail_.Configure(settings_);
    UpdateTrayIcon();
    EnsurePollTimer();
}

void App::ApplyMaster()
{
    halo_.Invalidate();
    UpdateHaloNow();
    UpdateTrayIcon();
    if (trayPanel_.IsShown())
        trayPanel_.Refresh();
    KickFrames(80);
    EnsurePollTimer();
}

void App::ApplyHighlight()
{
    halo_.Invalidate();
    keys_.Configure(settings_);
    trail_.Configure(settings_);
    timer_.ApplySettings(settings_, dark_);
    UpdateHaloNow();
    UpdateTrayIcon();
    if (trayPanel_.IsShown())
        trayPanel_.Refresh();
    KickFrames(80);
    EnsurePollTimer();
}

void App::UpdateHaloNow()
{
    // The custom key-placement screen deliberately hides the halo while it is
    // active; don't let a poll or settings update bring it back underneath.
    if (!hwnd_ || placementActive_)
        return;
    POINT cursor = {};
    if (GetCursorPos(&cursor))
        halo_.Update(settings_, cursor);
}

void App::CollectVisibleOverlays(std::vector<HWND>& windows) const
{
    // Order from bottom to top when a re-assert is needed: placement catcher,
    // key ghost, trail, ripples, timer, halo, then interactive tray panel.
    if (placementActive_ && catcherHwnd_ && IsWindowVisible(catcherHwnd_))
        windows.push_back(catcherHwnd_);
    if (keys_.IsVisible() && keys_.hwnd())
        windows.push_back(keys_.hwnd());
    if (trail_.IsVisible() && trail_.hwnd())
        windows.push_back(trail_.hwnd());
    ripples_.AppendVisibleWindows(windows);
    if (timer_.IsVisible() && timer_.hwnd())
        windows.push_back(timer_.hwnd());
    if (halo_.IsVisible() && halo_.hwnd())
        windows.push_back(halo_.hwnd());
    if (trayPanel_.IsShown() && trayPanel_.hwnd())
        windows.push_back(trayPanel_.hwnd());
}

void App::EnsureOverlaysOnTop()
{
    if (!hwnd_)
        return;
    std::vector<HWND> overlays;
    CollectVisibleOverlays(overlays);
    if (overlays.empty())
        return;

    // WS_EX_TOPMOST only marks membership in the topmost band. An ordinary
    // foreground window cannot sit above a topmost overlay, so only a
    // topmost foreground window (e.g. a fullscreen browser or the WPS
    // new-document popup) needs an actual z-order comparison.
    HWND foreground = GetForegroundWindow();
    if (!foreground || !IsWindowVisible(foreground))
        return;
    DWORD foregroundProcess = 0;
    GetWindowThreadProcessId(foreground, &foregroundProcess);
    if (foregroundProcess == GetCurrentProcessId())
        return;
    if (IsTransientShellPopup(foreground))
        return;
    if ((GetWindowLongPtrW(foreground, GWL_EXSTYLE) & WS_EX_TOPMOST) == 0)
        return;

    ForegroundOrderContext context;
    context.overlays = &overlays;
    context.foreground = foreground;
    EnumWindows(&ForegroundOrderProc, reinterpret_cast<LPARAM>(&context));
    if (!context.foregroundAbove)
        return;

    // Re-assert actual stacking order only when the foreground topmost window
    // is truly above one of our overlays. Menus, tooltips, IME windows and
    // shell flyouts are skipped above, so we do not fight interactive UI.
    for (HWND window : overlays)
    {
        SetWindowPos(
            window,
            HWND_TOPMOST,
            0,
            0,
            0,
            0,
            SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOOWNERZORDER | SWP_NOSENDCHANGING);
    }
}

void App::ApplyKeys()
{
    keys_.Configure(settings_);
    keys_.SetEnabled(settings_.showKeys);
    if (keys_.NeedsFrame(app::NowMs()))
        KickFrames(80);
    EnsurePollTimer();
}

void App::ApplyTrail()
{
    trail_.Configure(settings_);
    if (settings_.trailEnabled)
        KickFrames(80);
    EnsurePollTimer();
}

void App::ApplyTimer()
{
    timer_.ApplySettings(settings_, dark_);
}

void App::ApplyTheme()
{
    dark_ = ResolveDarkTheme(settings_.theme);
    settingsWindow_.SetDark(dark_);
    trayPanel_.SetDark(dark_);
    timer_.ApplySettings(settings_, dark_);
    if (trayPanel_.IsShown())
        trayPanel_.Refresh();
    KickFrames(60);
}

void App::OnSettingsChanged(SettingsDomain domain)
{
    switch (domain)
    {
    case SettingsDomain::Master:
        ApplyMaster();
        break;
    case SettingsDomain::Highlight:
        ApplyHighlight();
        break;
    case SettingsDomain::Keys:
        ApplyKeys();
        break;
    case SettingsDomain::Trail:
        ApplyTrail();
        break;
    case SettingsDomain::Click:
        break;
    case SettingsDomain::Timer:
        ApplyTimer();
        break;
    case SettingsDomain::Theme:
        ApplyTheme();
        break;
    case SettingsDomain::AutoStart:
        if (!ApplyAutoStart(settings_.startWithWindows))
        {
            settings_.startWithWindows = !settings_.startWithWindows;
            ShowWarning(L"无法更新开机启动设置，请检查当前用户注册表权限。");
        }
        break;
    case SettingsDomain::All:
    default:
        ApplyAll();
        break;
    }
    QueueSave();
    KickFrames(60);
    EnsurePollTimer();
}

void App::QueueSave()
{
    settingsDirty_ = true;
    if (!hwnd_)
        return;
    if (saveTimer_)
        KillTimer(hwnd_, app::kTimerSave);
    saveTimer_ = SetTimer(hwnd_, app::kTimerSave, kSaveDelayMs, nullptr) != 0;
}

void App::SaveNow(bool force)
{
    if (saveTimer_ && hwnd_)
        KillTimer(hwnd_, app::kTimerSave);
    saveTimer_ = false;
    if ((!settingsDirty_ && !force) || configPath_.empty())
        return;
    if (SaveSettings(configPath_, settings_))
    {
        settingsDirty_ = false;
        saveWarningShown_ = false;
        return;
    }
    if (!saveWarningShown_)
    {
        saveWarningShown_ = true;
        ShowWarning(L"设置暂时无法保存，请检查用户配置目录是否可写。");
    }
}

void App::ToggleMaster()
{
    settings_.enabled = !settings_.enabled;
    ApplyMaster();
    if (settingsWindow_.IsOpen())
        settingsWindow_.Refresh();
    QueueSave();
}

// ---------------------------------------------------------------------------
// SettingsHost
// ---------------------------------------------------------------------------

bool App::BeginHotkeyCapture()
{
    if (hotkeyCaptureActive_)
        return true;
    hotkeyBeforeCapture_ = settings_.hotkey;
    hotkeyWasRegistered_ = hotkeyRegistered_;
    if (hotkeyRegistered_)
    {
        if (!UnregisterHotKey(hwnd_, kHotkeyId))
            return false;
        hotkeyRegistered_ = false;
    }
    hotkeyCaptureActive_ = true;
    return true;
}

void App::CancelHotkeyCapture()
{
    if (!hotkeyCaptureActive_)
        return;
    hotkeyCaptureActive_ = false;
    if (hotkeyWasRegistered_ && TryRegisterHotkey(hotkeyBeforeCapture_))
        hotkeyRegistered_ = true;
    hotkeyWasRegistered_ = false;
}

bool App::CommitHotkey(const HotkeyBinding& binding, std::wstring& error)
{
    if (!hotkeyCaptureActive_)
    {
        error = L"当前没有在录制快捷键。";
        return false;
    }
    if (!IsValidHotkey(binding))
    {
        error = L"请同时按住 Ctrl、Alt、Shift 或 Win，再按一个字母、数字或功能键。";
        CancelHotkeyCapture();
        return false;
    }

    if (!TryRegisterHotkey(binding))
    {
        const DWORD code = GetLastError();
        if (hotkeyWasRegistered_ && TryRegisterHotkey(hotkeyBeforeCapture_))
            hotkeyRegistered_ = true;
        hotkeyCaptureActive_ = false;
        hotkeyWasRegistered_ = false;
        error = code == ERROR_HOTKEY_ALREADY_REGISTERED
            ? L"该组合键已被其他程序占用，请换一个。"
            : L"无法注册该快捷键，请换一个组合。";
        return false;
    }

    hotkeyRegistered_ = true;
    hotkeyCaptureActive_ = false;
    hotkeyWasRegistered_ = false;
    settings_.hotkey = binding;
    UpdateTrayIcon();
    if (trayPanel_.IsShown())
        trayPanel_.Refresh();
    QueueSave();
    return true;
}

bool App::TryRegisterHotkey(const HotkeyBinding& binding)
{
    return RegisterHotKey(
        hwnd_,
        kHotkeyId,
        binding.modifiers | MOD_NOREPEAT,
        binding.vk) != FALSE;
}

void App::RequestCustomKeyPlacement()
{
    BeginPlacementFromRequest();
}

void App::PreviewClickSound(bool right)
{
    PlayClickSound(right);
}

bool App::ImportClickSoundFile(const std::wstring& source, std::wstring& error)
{
    const std::wstring destination = app::GetCustomClickSoundPath();
    if (!app::sound::ImportClickSound(source, destination, error))
        return false;
    settings_.clickSoundFile = destination;
    settings_.clickSoundPreset = ClickSoundPreset::Custom;
    QueueSave();
    return true;
}

void App::ResetAllSettings()
{
    if (hotkeyCaptureActive_)
        hotkeyCaptureActive_ = false;
    if (hotkeyRegistered_ && hwnd_)
    {
        UnregisterHotKey(hwnd_, kHotkeyId);
        hotkeyRegistered_ = false;
    }
    settings_ = DefaultSettings();
    settings_.firstRun = false;
    ApplyAutoStart(false);
    if (TryRegisterHotkey(settings_.hotkey))
        hotkeyRegistered_ = true;
    else
        ShowWarning(L"无法重新注册默认快捷键，可到“通用”页手动更换。");
    if (trayPanel_.IsShown())
        trayPanel_.HidePanel();
    ApplyAll();
    timer_.Reset();
    EnsurePollTimer();
    KickFrames(120);
    QueueSave();
}

void App::ResetTimer()
{
    timer_.Reset();
}

void App::ToggleTimerRunning()
{
    timer_.Toggle();
}

void App::OnSettingsWindowClosed()
{
    if (hotkeyCaptureActive_)
        CancelHotkeyCapture();
    SaveNow(false);
}

void App::OnSettingsWindowMinimized()
{
    QueueSave();
}

// ---------------------------------------------------------------------------
// TrayHost
// ---------------------------------------------------------------------------

void App::OnTrayToggleMaster()
{
    ToggleMaster();
}

void App::OnTraySetShowKeys(bool enabled)
{
    settings_.showKeys = enabled;
    ApplyKeys();
    if (settingsWindow_.IsOpen())
        settingsWindow_.Refresh();
    QueueSave();
}

void App::OnTraySetTimer(bool enabled)
{
    settings_.timerEnabled = enabled;
    ApplyTimer();
    if (settingsWindow_.IsOpen())
        settingsWindow_.Refresh();
    QueueSave();
}

void App::OnTraySetTrail(bool enabled)
{
    settings_.trailEnabled = enabled;
    ApplyTrail();
    if (settingsWindow_.IsOpen())
        settingsWindow_.Refresh();
    QueueSave();
}

void App::OnTraySetRipple(bool enabled)
{
    settings_.clickRippleEnabled = enabled;
    if (settingsWindow_.IsOpen())
        settingsWindow_.Refresh();
    QueueSave();
}

void App::OnTraySetSound(bool enabled)
{
    settings_.clickSoundEnabled = enabled;
    if (settingsWindow_.IsOpen())
        settingsWindow_.Refresh();
    QueueSave();
}

void App::OnTrayOpenSettings()
{
    ShowSettingsWindow();
}

void App::OnTrayExit()
{
    RequestExit();
}

void App::OnTrayClosed()
{
    trayTipSuppressed_ = false;
    SetTrayTipSuppressed(false);
}

// ---------------------------------------------------------------------------
// TimerHost
// ---------------------------------------------------------------------------

void App::OnTimerModeChanged(TimerMode mode, int countdownMinutes)
{
    settings_.timerMode = mode;
    settings_.timerCountdownMinutes = ClampCountdownMinutes(countdownMinutes);
    if (settingsWindow_.IsOpen())
        settingsWindow_.Refresh();
    if (trayPanel_.IsShown())
        trayPanel_.Refresh();
    QueueSave();
}

void App::OnTimerPositionChanged(int x, int y)
{
    settings_.timerX = x;
    settings_.timerY = y;
    settings_.timerHasPosition = true;
    QueueSave();
}

void App::OnTimerOpenSettingsRequested()
{
    ShowSettingsWindow(4);
}

// ---------------------------------------------------------------------------
// Tray icon
// ---------------------------------------------------------------------------

std::wstring App::TrayTooltip() const
{
    return app::Format(
        L"%s · %s · %s",
        app::kAppName,
        settings_.enabled ? L"高亮已开启" : L"高亮已暂停",
        FormatHotkey(settings_.hotkey).c_str());
}

void App::AddTrayIcon()
{
    if (!hwnd_)
        return;
    trayData_ = {};
    trayData_.cbSize = sizeof(trayData_);
    trayData_.hWnd = hwnd_;
    trayData_.uID = kTrayIconId;
    trayData_.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP | NIF_SHOWTIP;
    trayData_.uCallbackMessage = app::kMsgTray;
    trayData_.hIcon = settings_.enabled ? trayActive_ : trayPaused_;
    const std::wstring tip = trayTipSuppressed_ ? std::wstring() : TrayTooltip();
    wcsncpy_s(trayData_.szTip, tip.c_str(), _TRUNCATE);
    if (!trayAdded_)
    {
        if (Shell_NotifyIconW(NIM_ADD, &trayData_))
        {
            trayAdded_ = true;
            NOTIFYICONDATAW version = trayData_;
            version.uVersion = NOTIFYICON_VERSION_4;
            trayVersion4_ = Shell_NotifyIconW(NIM_SETVERSION, &version) != FALSE;
        }
    }
    else
    {
        Shell_NotifyIconW(NIM_MODIFY, &trayData_);
    }
}

void App::UpdateTrayIcon()
{
    if (!trayAdded_)
        return;
    trayData_.uFlags = NIF_ICON | NIF_TIP | (trayVersion4_ ? NIF_SHOWTIP : 0);
    trayData_.hIcon = settings_.enabled ? trayActive_ : trayPaused_;
    const std::wstring tip = trayTipSuppressed_ ? std::wstring() : TrayTooltip();
    wcsncpy_s(trayData_.szTip, tip.c_str(), _TRUNCATE);
    Shell_NotifyIconW(NIM_MODIFY, &trayData_);
}

void App::SetTrayTipSuppressed(bool suppressed)
{
    trayTipSuppressed_ = suppressed;
    if (!trayAdded_)
        return;
    NOTIFYICONDATAW data = trayData_;
    data.uFlags = NIF_TIP | (trayVersion4_ ? NIF_SHOWTIP : 0);
    const std::wstring tip = suppressed ? std::wstring() : TrayTooltip();
    wcsncpy_s(data.szTip, tip.c_str(), _TRUNCATE);
    Shell_NotifyIconW(NIM_MODIFY, &data);
}

void App::RemoveTrayIcon()
{
    if (trayAdded_)
    {
        Shell_NotifyIconW(NIM_DELETE, &trayData_);
        trayAdded_ = false;
    }
}

void App::OnTrayCallback(WPARAM wParam, LPARAM lParam)
{
    (void)wParam;
    const UINT event = trayVersion4_ ? LOWORD(lParam) : static_cast<UINT>(lParam);
    if (event == NIN_SELECT || event == NIN_KEYSELECT || event == WM_LBUTTONUP)
    {
        if (trayPanel_.IsShown())
            trayPanel_.HidePanel();
        ToggleMaster();
        return;
    }
    const bool rightClick = trayVersion4_
        ? (event == WM_CONTEXTMENU)
        : (event == WM_CONTEXTMENU || event == WM_RBUTTONUP);
    if (rightClick)
    {
        if (trayPanel_.IsShown())
            trayPanel_.HidePanel();
        else
            OpenTrayPanel(false);
    }
}

bool App::OpenTrayPanel(bool firstRunHint)
{
    if (!hwnd_)
        return false;
    if (trayPanel_.IsShown())
        trayPanel_.HidePanel();
    RECT iconRect = {};
    NOTIFYICONIDENTIFIER identifier = {};
    identifier.cbSize = sizeof(identifier);
    identifier.hWnd = hwnd_;
    identifier.uID = kTrayIconId;
    if (FAILED(Shell_NotifyIconGetRect(&identifier, &iconRect)))
    {
        POINT cursor = {};
        GetCursorPos(&cursor);
        iconRect = {cursor.x - 16, cursor.y - 16, cursor.x + 16, cursor.y + 16};
    }
    trayPanel_.SetDark(dark_);
    if (!trayPanel_.ShowAt(iconRect, firstRunHint))
        return false;
    SetTrayTipSuppressed(true);
    return true;
}

void App::ShowSettingsWindow(int page)
{
    if (placementActive_)
        return;
    if (trayPanel_.IsShown())
        trayPanel_.HidePanel();
    if (page >= 0)
        settingsWindow_.SelectPage(page);
    settingsWindow_.ShowSettings();
}

// ---------------------------------------------------------------------------
// Click feedback
// ---------------------------------------------------------------------------

void App::PlayClickSound(bool right)
{
    const int volume = (std::max)(0, (std::min)(100, settings_.clickVolumePercent));
    if (volume <= 0)
        return;
    ClickSoundPreset preset = settings_.clickSoundPreset;
    if (preset == ClickSoundPreset::Custom)
    {
        if (!settings_.clickSoundFile.empty() && app::FileExists(settings_.clickSoundFile))
        {
            sound_.PlayFile(settings_.clickSoundFile, volume);
            return;
        }
        preset = ClickSoundPreset::Default;
    }
    int index = 0;
    switch (preset)
    {
    case ClickSoundPreset::Soft: index = 1; break;
    case ClickSoundPreset::Crisp: index = 2; break;
    case ClickSoundPreset::Wood: index = 3; break;
    case ClickSoundPreset::Synth: index = 4; break;
    default: index = 0; break;
    }
    sound_.PlayResource(right ? kClickRightIds[index] : kClickLeftIds[index], volume);
}

void App::OnMouseClickMessage(WPARAM wParam, LPARAM lParam)
{
    if (placementActive_)
        return;
    const int button = static_cast<int>(wParam);
    const POINT point = {GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
    const bool right = button == WM_RBUTTONDOWN;
    if (settings_.clickSoundEnabled)
        PlayClickSound(right);
    if (settings_.clickRippleEnabled)
    {
        unsigned rgb = settings_.clickLeftRgb;
        if (button == WM_RBUTTONDOWN)
            rgb = settings_.clickRightRgb;
        else if (button == WM_MBUTTONDOWN)
            rgb = 0x58D6A8;
        ripples_.Trigger(button, point, app::Rgb(rgb));
        KickFrames(80);
    }
}

// ---------------------------------------------------------------------------
// Timeline, polling and input
// ---------------------------------------------------------------------------

void App::KickFrames(uint64_t milliseconds)
{
    const uint64_t target = app::NowMs() + milliseconds;
    if (target > frameUntil_)
        frameUntil_ = target;
    EnsureFrameTimer();
}

void App::EnsureFrameTimer()
{
    if (!frameTimer_ && hwnd_)
    {
        SetTimer(hwnd_, app::kTimerFrame, app::kFrameIntervalMs, nullptr);
        frameTimer_ = true;
    }
}

void App::EnsurePollTimer()
{
    const bool need = settings_.enabled || settings_.trailEnabled || keys_.HasRows() || placementActive_;
    if (need && !pollTimer_ && hwnd_)
    {
        SetTimer(hwnd_, app::kTimerPoll,
            fastPollActive_ ? app::kPollIntervalFastMs : app::kPollIntervalMs, nullptr);
        pollTimer_ = true;
    }
    else if (!need && pollTimer_ && hwnd_)
    {
        KillTimer(hwnd_, app::kTimerPoll);
        pollTimer_ = false;
        hasPollCursor_ = false;
        if (fastPollActive_)
        {
            timeEndPeriod(1);
            fastPollActive_ = false;
        }
    }
}

void App::SetFastPoll(bool fast)
{
    if (fastPollActive_ == fast)
        return;
    fastPollActive_ = fast;
    if (fast)
        timeBeginPeriod(1);
    else
        timeEndPeriod(1);
    if (pollTimer_ && hwnd_)
    {
        SetTimer(hwnd_, app::kTimerPoll,
            fast ? app::kPollIntervalFastMs : app::kPollIntervalMs, nullptr);
    }
}

void App::OnFrame()
{
    if (!hwnd_)
        return;
    const uint64_t now = app::NowMs();
    if (placementActive_)
    {
        keys_.Tick(now);
    }
    else
    {
        POINT cursor = {};
        if (GetCursorPos(&cursor))
            trail_.Update(now, cursor);
        keys_.Tick(now);
        ripples_.Tick(now);
    }

    bool need = placementActive_ || keys_.NeedsFrame(now) || trail_.NeedsFrame(now) ||
        ripples_.NeedsFrame() || now < frameUntil_;
    if (!need && frameTimer_)
    {
        KillTimer(hwnd_, app::kTimerFrame);
        frameTimer_ = false;
    }
    EnsurePollTimer();
}

void App::OnPoll()
{
    if (!hwnd_)
        return;
    const uint64_t now = app::NowMs();
    const uint64_t steadyNow = SteadyMs();
    const bool hadPollBaseline = hasPollCursor_;
    bool moved = false;
    POINT cursor = {};
    if (GetCursorPos(&cursor))
    {
        moved = !hadPollBaseline || cursor.x != lastPollCursor_.x || cursor.y != lastPollCursor_.y;
        if (moved)
        {
            hasPollCursor_ = true;
            lastPollCursor_ = cursor;
            if (hadPollBaseline)
                lastPollMoveMs_ = steadyNow;
            if (!placementActive_ && settings_.enabled)
                halo_.Update(settings_, cursor);
            if (placementActive_ || settings_.trailEnabled || ripples_.NeedsFrame())
                KickFrames(160);
        }
    }

    // Low-level mouse hooks are blocked by UIPI while an elevated window
    // (for example Task Manager) has focus. The 32 ms fallback poll alone
    // would update the halo at ~30 fps, which looks like dropped frames.
    // Detect hook silence while the cursor is moving and temporarily switch
    // to a high-resolution 6 ms poll; return to the cheap cadence when the
    // hook comes back or the pointer has been idle for a moment.
    if (!fastPollActive_)
    {
        if (hadPollBaseline && moved && !placementActive_ && settings_.enabled &&
            steadyNow - lastHookMouseMs_ >= kHookSilenceThresholdMs)
        {
            SetFastPoll(true);
        }
    }
    else if (!settings_.enabled || placementActive_ ||
        steadyNow - lastPollMoveMs_ >= kFastPollIdleMs)
    {
        SetFastPoll(false);
    }

    if (placementActive_)
    {
        KickFrames(100);
    }
    else if (keys_.HasRows())
    {
        if (keys_.Reconcile(now))
        {
            if (keys_.NeedsFrame(now))
                KickFrames(60);
        }
    }
    EnsurePollTimer();
}

void App::OnMouseActivity()
{
    lastHookMouseMs_ = SteadyMs();
    if (fastPollActive_)
        SetFastPoll(false);
    if (placementActive_)
    {
        KickFrames(160);
        return;
    }
    if (settings_.enabled)
    {
        POINT cursor = {};
        if (GetCursorPos(&cursor))
            halo_.Update(settings_, cursor);
    }
    if (settings_.trailEnabled || ripples_.NeedsFrame())
        KickFrames(160);
}

// ---------------------------------------------------------------------------
// Custom placement
// ---------------------------------------------------------------------------

bool App::CreatePlacementCatcher()
{
    DestroyPlacementCatcher();
    const int x = GetSystemMetrics(SM_XVIRTUALSCREEN);
    const int y = GetSystemMetrics(SM_YVIRTUALSCREEN);
    const int width = GetSystemMetrics(SM_CXVIRTUALSCREEN);
    const int height = GetSystemMetrics(SM_CYVIRTUALSCREEN);
    if (width <= 0 || height <= 0)
        return false;
    catcherHwnd_ = CreateWindowExW(
        WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_NOACTIVATE,
        kCatcherClass,
        L"",
        WS_POPUP,
        x,
        y,
        width,
        height,
        nullptr,
        nullptr,
        instance_,
        this);
    if (!catcherHwnd_)
        return false;
    SetLayeredWindowAttributes(catcherHwnd_, 0, 1, LWA_ALPHA);
    ShowWindow(catcherHwnd_, SW_SHOWNOACTIVATE);
    SetWindowPos(catcherHwnd_, HWND_TOPMOST, x, y, width, height, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    return true;
}

void App::DestroyPlacementCatcher()
{
    if (catcherHwnd_)
    {
        ShowWindow(catcherHwnd_, SW_HIDE);
        DestroyWindow(catcherHwnd_);
        catcherHwnd_ = nullptr;
    }
}

void App::BeginPlacementFromRequest()
{
    if (placementActive_ || !hwnd_)
        return;
    placementActive_ = true;
    placementFinishing_ = false;
    settingsWindow_.DismissForPlacement();
    halo_.Hide();
    trail_.Hide();
    if (!keys_.BeginPlacement() || !CreatePlacementCatcher())
    {
        keys_.EndPlacement();
        DestroyPlacementCatcher();
        placementActive_ = false;
        UpdateHaloNow();
        settingsWindow_.OnPlacementFinished(false);
        return;
    }
    KickFrames(200);
    EnsureFrameTimer();
}

void App::FinishPlacement(bool confirmed, POINT point)
{
    if (!placementActive_ || placementFinishing_)
        return;
    placementFinishing_ = true;
    DestroyPlacementCatcher();
    keys_.EndPlacement();
    if (confirmed)
    {
        settings_.keyPosition = KeyPosition::Custom;
        settings_.keyCustomX = point.x;
        settings_.keyCustomY = point.y;
        settings_.keyCustomSet = true;
        ApplyKeys();
        QueueSave();
    }
    placementActive_ = false;
    placementFinishing_ = false;
    UpdateHaloNow();
    settingsWindow_.OnPlacementFinished(confirmed);
    EnsurePollTimer();
    KickFrames(120);
}
