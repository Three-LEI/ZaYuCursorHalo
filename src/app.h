#pragma once

#include "core/input_hooks.h"
#include "core/settings.h"
#include "core/sound.h"
#include "effects/click_ripples.h"
#include "effects/halo_overlay.h"
#include "effects/key_overlay.h"
#include "effects/timer_widget.h"
#include "effects/trail_overlay.h"
#include "gfx/draw.h"
#include "ui/settings_window.h"
#include "ui/tray_panel.h"

#include <shellapi.h>

#include <string>
#include <vector>

class App final : public SettingsHost, public TrayHost, public TimerHost
{
public:
    App() = default;
    ~App() override;

    int Run(HINSTANCE instance, bool openSettings, bool openTrayPanel, bool quiet);

private:
    bool Initialize(bool openSettings, bool openTrayPanel, bool quiet);
    void Shutdown();
    void RequestExit();
    void ShowFatal(const wchar_t* message) const;
    void ShowWarning(const wchar_t* message) const;

    static LRESULT CALLBACK MainProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam);
    static LRESULT CALLBACK CatcherProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam);
    LRESULT HandleMainMessage(UINT message, WPARAM wParam, LPARAM lParam);

    // SettingsHost
    void OnSettingsChanged(SettingsDomain domain) override;
    bool BeginHotkeyCapture() override;
    void CancelHotkeyCapture() override;
    bool CommitHotkey(const HotkeyBinding& binding, std::wstring& error) override;
    void RequestCustomKeyPlacement() override;
    void PreviewClickSound(bool right) override;
    bool ImportClickSoundFile(const std::wstring& source, std::wstring& error) override;
    void ResetAllSettings() override;
    void ResetTimer() override;
    void ToggleTimerRunning() override;
    void OnSettingsWindowClosed() override;
    void OnSettingsWindowMinimized() override;

    // TrayHost
    void OnTrayToggleMaster() override;
    void OnTraySetShowKeys(bool enabled) override;
    void OnTraySetTimer(bool enabled) override;
    void OnTraySetTrail(bool enabled) override;
    void OnTraySetRipple(bool enabled) override;
    void OnTraySetSound(bool enabled) override;
    void OnTrayOpenSettings() override;
    void OnTrayExit() override;
    void OnTrayClosed() override;

    // TimerHost
    void OnTimerModeChanged(TimerMode mode, int countdownMinutes) override;
    void OnTimerPositionChanged(int x, int y) override;
    void OnTimerOpenSettingsRequested() override;

    void ApplyAll();
    void ApplyMaster();
    void ApplyHighlight();
    void UpdateHaloNow();
    void CollectVisibleOverlays(std::vector<HWND>& windows) const;
    void EnsureOverlaysOnTop();
    void ApplyKeys();
    void ApplyTrail();
    void ApplyTimer();
    void ApplyTheme();
    void ToggleMaster();
    void SetTrayTipSuppressed(bool suppressed);
    void UpdateTrayIcon();
    std::wstring TrayTooltip() const;
    void AddTrayIcon();
    void RemoveTrayIcon();
    bool TryRegisterHotkey(const HotkeyBinding& binding);
    void PlayClickSound(bool right);
    bool OpenTrayPanel(bool firstRunHint);
    void ShowSettingsWindow(int page = -1);
    void BeginPlacementFromRequest();
    bool CreatePlacementCatcher();
    void DestroyPlacementCatcher();
    void FinishPlacement(bool confirmed, POINT point);
    bool IsCatcher(HWND hwnd) const { return hwnd && hwnd == catcherHwnd_; }

    void QueueSave();
    void SaveNow(bool force);
    void KickFrames(uint64_t milliseconds);
    void EnsureFrameTimer();
    void EnsurePollTimer();
    void SetFastPoll(bool fast);
    void OnFrame();
    void OnPoll();
    void OnMouseActivity();
    void OnMouseClickMessage(WPARAM wParam, LPARAM lParam);
    void OnTrayCallback(WPARAM wParam, LPARAM lParam);

    HINSTANCE instance_ = nullptr;
    HWND hwnd_ = nullptr;
    HWND catcherHwnd_ = nullptr;
    bool mainClassRegistered_ = false;
    bool catcherClassRegistered_ = false;
    bool quiet_ = false;
    bool exitRequested_ = false;
    bool shutdown_ = false;

    AppSettings settings_;
    bool dark_ = false;
    std::wstring configPath_;
    bool settingsDirty_ = false;
    bool saveWarningShown_ = false;
    bool frameTimer_ = false;
    bool pollTimer_ = false;
    bool saveTimer_ = false;
    // Adaptive polling fallback for UIPI-blocked low-level mouse hooks.
    bool fastPollActive_ = false;
    uint64_t lastHookMouseMs_ = 0;
    uint64_t lastPollMoveMs_ = 0;
    uint64_t frameUntil_ = 0;
    bool hasPollCursor_ = false;
    POINT lastPollCursor_ = {};

    HICON trayActive_ = nullptr;
    HICON trayPaused_ = nullptr;
    NOTIFYICONDATAW trayData_ = {};
    bool trayAdded_ = false;
    bool trayVersion4_ = false;
    bool trayTipSuppressed_ = false;
    UINT taskbarCreatedMessage_ = 0;

    bool hotkeyRegistered_ = false;
    bool hotkeyCaptureActive_ = false;
    bool hotkeyWasRegistered_ = false;
    HotkeyBinding hotkeyBeforeCapture_;
    static constexpr int kHotkeyId = 1;
    static constexpr UINT kTrayIconId = 1;

    bool placementActive_ = false;
    bool placementFinishing_ = false;

    ULONG_PTR gdiplusToken_ = 0;
    bool gdiplusStarted_ = false;

    SettingsWindow settingsWindow_;
    TrayPanel trayPanel_;
    HaloOverlay halo_;
    KeyOverlay keys_;
    TrailOverlay trail_;
    ClickRipples ripples_;
    TimerWidget timer_;
    app::SoundPlayer sound_;
    InputHooks hooks_;
};
