param(
    [string]$Exe = "dist\ZaYuCursorHalo.exe"
)

# Interactive integration smoke test for the rewritten application.
# It temporarily replaces the current user's config.ini and HKCU Run entries,
# then restores both in the finally block. It requires an interactive desktop
# (it injects real keyboard/mouse input).

$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
if (-not [System.IO.Path]::IsPathRooted($Exe)) {
    $Exe = Join-Path $root $Exe
}
$Exe = (Resolve-Path -LiteralPath $Exe).Path

Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;

public static class SmokeNative
{
    [DllImport("user32.dll")] public static extern bool SetProcessDPIAware();
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] public static extern IntPtr FindWindow(string className, string title);
    [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr hWnd);
    [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr hWnd, out RECT rect);
    [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr hWnd, uint msg, IntPtr wParam, IntPtr lParam);
    [DllImport("user32.dll")] public static extern void keybd_event(byte vk, byte scan, uint flags, UIntPtr extraInfo);
    [DllImport("user32.dll")] public static extern void mouse_event(uint flags, int dx, int dy, uint data, UIntPtr extraInfo);
    [DllImport("user32.dll")] public static extern bool SetCursorPos(int x, int y);
    [DllImport("user32.dll")] public static extern bool GetCursorPos(out POINT point);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] public static extern IntPtr CreateWindowEx(uint exStyle, string className, string windowName, uint style, int x, int y, int width, int height, IntPtr parent, IntPtr menu, IntPtr instance, IntPtr param);
    [DllImport("user32.dll")] public static extern bool DestroyWindow(IntPtr hWnd);
    [DllImport("user32.dll")] public static extern bool SetWindowPos(IntPtr hWnd, IntPtr insertAfter, int x, int y, int cx, int cy, uint flags);
    [DllImport("user32.dll")] public static extern IntPtr GetTopWindow(IntPtr hWnd);
    [DllImport("user32.dll")] public static extern IntPtr GetWindow(IntPtr hWnd, uint cmd);
    [DllImport("user32.dll")] public static extern IntPtr GetForegroundWindow();

    [StructLayout(LayoutKind.Sequential)]
    public struct RECT { public int Left, Top, Right, Bottom; }
    [StructLayout(LayoutKind.Sequential)]
    public struct POINT { public int X, Y; }

    public static void KeyDown(byte vk) { keybd_event(vk, 0, 0, UIntPtr.Zero); }
    public static void KeyUp(byte vk) { keybd_event(vk, 0, 2, UIntPtr.Zero); }
    public static int WindowWidth(IntPtr hWnd) { RECT r; GetWindowRect(hWnd, out r); return r.Right - r.Left; }
    public static int WindowHeight(IntPtr hWnd) { RECT r; GetWindowRect(hWnd, out r); return r.Bottom - r.Top; }
    public static bool IsAbove(IntPtr a, IntPtr b)
    {
        for (IntPtr h = GetTopWindow(IntPtr.Zero); h != IntPtr.Zero; h = GetWindow(h, 2))
        {
            if (h == a) return true;
            if (h == b) return false;
        }
        return false;
    }
    public static IntPtr CreateTopmostTestWindow(string className, string title)
    {
        IntPtr hwnd = CreateWindowEx(
            0x00000008u | 0x00000080u,
            className,
            title,
            0x90000000u,
            120,
            120,
            360,
            160,
            IntPtr.Zero,
            IntPtr.Zero,
            IntPtr.Zero,
            IntPtr.Zero);
        if (hwnd != IntPtr.Zero)
        {
            SetWindowPos(hwnd, new IntPtr(-1), 0, 0, 0, 0, 0x0001u | 0x0002u | 0x0010u);
        }
        return hwnd;
    }
    public static void Click(int x, int y)
    {
        SetCursorPos(x, y);
        System.Threading.Thread.Sleep(70);
        mouse_event(0x0002, 0, 0, 0, UIntPtr.Zero);
        System.Threading.Thread.Sleep(50);
        mouse_event(0x0004, 0, 0, 0, UIntPtr.Zero);
    }
}
'@

[SmokeNative]::SetProcessDPIAware() | Out-Null

function Assert-True([bool]$Condition, [string]$Message) {
    if (-not $Condition) {
        throw "Assertion failed: $Message"
    }
    Write-Host "  ok  $Message"
}

function Wait-For([scriptblock]$Condition, [int]$TimeoutMs = 2500, [int]$StepMs = 50) {
    $deadline = [DateTime]::UtcNow.AddMilliseconds($TimeoutMs)
    do {
        if (& $Condition) { return $true }
        Start-Sleep -Milliseconds $StepMs
    } while ([DateTime]::UtcNow -lt $deadline)
    return $false
}

function Find-Window([string]$ClassName) {
    return [SmokeNative]::FindWindow($ClassName, $null)
}

function Wait-WindowVisible([string]$ClassName, [bool]$Visible, [int]$TimeoutMs = 3000) {
    $deadline = [DateTime]::UtcNow.AddMilliseconds($TimeoutMs)
    do {
        $handle = Find-Window $ClassName
        if ($handle -ne [IntPtr]::Zero -and ([SmokeNative]::IsWindowVisible($handle)) -eq $Visible) {
            return $handle
        }
        Start-Sleep -Milliseconds 50
    } while ([DateTime]::UtcNow -lt $deadline)
    return [IntPtr]::Zero
}

function Focus-Settings([IntPtr]$Settings) {
    $rect = New-Object SmokeNative+RECT
    [SmokeNative]::GetWindowRect($Settings, [ref]$rect) | Out-Null
    $scale = ($rect.Right - $rect.Left) / 1024.0
    # Blank area below the Highlight page controls: activates the window without
    # clicking any control.
    $x = [int]($rect.Left + (22 + 520) * $scale)
    $y = [int]($rect.Top + (22 + 600) * $scale)
    [SmokeNative]::Click($x, $y)
    Start-Sleep -Milliseconds 180
}

$configDir = Join-Path $env:APPDATA "ZaYuCursorHalo"
$configPath = Join-Path $configDir "config.ini"
$runKey = "HKCU:\Software\Microsoft\Windows\CurrentVersion\Run"
$runNames = @("ZaYuCursorHalo", "CursorHalo")
$backup = @{
    ConfigExists = Test-Path -LiteralPath $configPath
    ConfigBytes = $null
    Run = @{}
}
if ($backup.ConfigExists) {
    $backup.ConfigBytes = [System.IO.File]::ReadAllBytes($configPath)
}
foreach ($name in $runNames) {
    $value = $null
    try {
        $value = (Get-ItemProperty -LiteralPath $runKey -Name $name -ErrorAction Stop).$name
    } catch {
        $value = $null
    }
    $backup.Run[$name] = $value
}

$failure = $null
$app = $null

try {
    Get-Process ZaYuCursorHalo -ErrorAction SilentlyContinue | Stop-Process -Force
    Start-Sleep -Milliseconds 400
    if (-not (Test-Path -LiteralPath $configDir)) {
        New-Item -ItemType Directory -Path $configDir -Force | Out-Null
    }

    $testConfig = @'
[general]
enabled=1
start_with_windows=0
hotkey=Ctrl+Alt+H
theme=light
show_keys=1
first_run=0

[highlight]
radius=40
opacity=95
color=5B8DFF
style=ring

[keys]
skin=minimal
position=bottom
delay_ms=650
show_letter_keys=0
stack=0
stack_delay_ms=650
scale_percent=100
opacity_percent=100
style_color=auto
text_color=auto
custom_x=0
custom_y=0
custom_set=0

[effects]
click_ripple=0
click_sound=0
left_color=5B8DFF
right_color=FF6B6B
volume=100
sound_preset=default
sound_file=

[timer]
enabled=0
auto_start=0
show_hours=1
reset_on_stop=0
mode=up
countdown_minutes=5
x=0
y=0
has_position=0

[trail]
enabled=1
length_percent=100
lifetime_ms=320
smoothness=70
width_percent=100
opacity_percent=100
glow_percent=60
color_auto=1
color=5B8DFF
'@
    [System.IO.File]::WriteAllText($configPath, $testConfig, (New-Object System.Text.UTF8Encoding($true)))

    Write-Host "Starting $Exe"
    $app = Start-Process -FilePath $Exe -ArgumentList "--quiet" -PassThru
    Start-Sleep -Milliseconds 1200
    Assert-True (-not $app.HasExited) "application stays alive after startup"

    $halo = Wait-WindowVisible "ZaYuCursorHalo.Halo" $true 3000
    Assert-True ($halo -ne [IntPtr]::Zero) "halo overlay is visible at startup"
    $keys = Find-Window "ZaYuCursorHalo.Keys"
    $trail = Find-Window "ZaYuCursorHalo.Trail"
    Assert-True ($keys -ne [IntPtr]::Zero) "key overlay window exists"
    Assert-True ($trail -ne [IntPtr]::Zero) "trail overlay window exists"

    # Topmost guard: a foreign topmost window (like an app panel) must not stay
    # above the halo once it is the foreground window. Clicking the test window
    # activates it like a real application popup.
    $topCover = [SmokeNative]::CreateTopmostTestWindow("STATIC", "ZaYuSmokeTopmostCover")
    Assert-True ($topCover -ne [IntPtr]::Zero -and [SmokeNative]::IsWindowVisible($topCover)) "topmost test window created"
    [SmokeNative]::Click(300, 200)
    Start-Sleep -Milliseconds 150
    Assert-True ([SmokeNative]::GetForegroundWindow() -eq $topCover) "topmost test window became the foreground window"
    $topmostRaised = Wait-For { [SmokeNative]::IsAbove($halo, $topCover) } 1200 50
    Assert-True $topmostRaised "halo is re-raised above a foreground topmost window"
    [SmokeNative]::DestroyWindow($topCover) | Out-Null
    Start-Sleep -Milliseconds 150

    # A second launch must simply bring the existing settings window forward.
    $second = Start-Process -FilePath $Exe -ArgumentList "--settings", "--quiet" -PassThru
    $settings = Wait-WindowVisible "ZaYuCursorHalo.Settings" $true 3000
    Assert-True ($settings -ne [IntPtr]::Zero) "second instance opens the single-instance settings window"
    $second.WaitForExit(2000) | Out-Null
    Assert-True $second.HasExited "second instance exits after signaling the first instance"
    Focus-Settings $settings

    # Global hotkey toggles the halo.
    $haloBefore = [SmokeNative]::IsWindowVisible($halo)
    [SmokeNative]::KeyDown(0xA2); [SmokeNative]::KeyDown(0xA4); [SmokeNative]::KeyDown(0x48)
    Start-Sleep -Milliseconds 80
    [SmokeNative]::KeyUp(0x48); [SmokeNative]::KeyUp(0xA4); [SmokeNative]::KeyUp(0xA2)
    Start-Sleep -Milliseconds 350
    Assert-True (([SmokeNative]::IsWindowVisible($halo)) -ne $haloBefore) "Ctrl+Alt+H toggles the halo"
    [SmokeNative]::KeyDown(0xA2); [SmokeNative]::KeyDown(0xA4); [SmokeNative]::KeyDown(0x48)
    Start-Sleep -Milliseconds 80
    [SmokeNative]::KeyUp(0x48); [SmokeNative]::KeyUp(0xA4); [SmokeNative]::KeyUp(0xA2)
    Start-Sleep -Milliseconds 350
    Assert-True (([SmokeNative]::IsWindowVisible($halo)) -eq $haloBefore) "Ctrl+Alt+H toggles the halo back"
    Start-Sleep -Milliseconds 1000

    # Regression: hold Ctrl, tap C, release C, keep holding Ctrl. The chord
    # snapshot must stay Ctrl+C for its delay and then fade without ever
    # turning into a single Ctrl row.
    Focus-Settings $settings
    Assert-True (-not [SmokeNative]::IsWindowVisible($keys)) "key overlay starts hidden"
    [SmokeNative]::KeyDown(0xA2)
    Start-Sleep -Milliseconds 240
    $ctrlWidth = [SmokeNative]::WindowWidth($keys)
    Assert-True ([SmokeNative]::IsWindowVisible($keys)) "holding Ctrl shows the Ctrl keycap"
    [SmokeNative]::KeyDown(0x43)
    Start-Sleep -Milliseconds 180
    $chordWidth = [SmokeNative]::WindowWidth($keys)
    Assert-True ([SmokeNative]::IsWindowVisible($keys)) "Ctrl+C is visible while C is held"
    Assert-True ($chordWidth -gt $ctrlWidth + 10) "Ctrl+C is wider than Ctrl alone ($chordWidth > $ctrlWidth)"
    [SmokeNative]::KeyUp(0x43)
    Start-Sleep -Milliseconds 180
    $afterReleaseWidth = [SmokeNative]::WindowWidth($keys)
    Assert-True ([SmokeNative]::IsWindowVisible($keys)) "Ctrl+C stays visible during its linger delay"
    Assert-True ($afterReleaseWidth -eq $chordWidth) "releasing C does not shrink the snapshot to Ctrl ($afterReleaseWidth vs $chordWidth)"
    Start-Sleep -Milliseconds 950
    Assert-True (-not [SmokeNative]::IsWindowVisible($keys)) "Ctrl+C fades out normally while Ctrl is still held"
    [SmokeNative]::KeyUp(0xA2)
    Start-Sleep -Milliseconds 250
    Assert-True (-not [SmokeNative]::IsWindowVisible($keys)) "releasing the leftover Ctrl does not rebuild a Ctrl row"

    # A fresh modifier gesture must take over a fading chord promptly instead
    # of being swallowed for the whole linger window.
    [SmokeNative]::KeyDown(0xA2)
    [SmokeNative]::KeyDown(0x43)
    Start-Sleep -Milliseconds 180
    [SmokeNative]::KeyUp(0x43)
    [SmokeNative]::KeyUp(0xA2)
    Start-Sleep -Milliseconds 80
    Assert-True ([SmokeNative]::IsWindowVisible($keys)) "Ctrl+C is lingering just before the fresh Shift press"
    [SmokeNative]::KeyDown(0xA0)
    Start-Sleep -Milliseconds 220
    $freshShiftWidth = [SmokeNative]::WindowWidth($keys)
    $freshShiftVisible = [SmokeNative]::IsWindowVisible($keys)
    [SmokeNative]::KeyUp(0xA0)
    Assert-True $freshShiftVisible "fresh Shift is shown immediately"
    Assert-True ($freshShiftWidth -lt $chordWidth - 10) "fresh Shift replaced the fading Ctrl+C promptly ($freshShiftWidth vs $chordWidth)"
    Start-Sleep -Milliseconds 950
    Assert-True (-not [SmokeNative]::IsWindowVisible($keys)) "fresh Shift row fades out cleanly"

    # A fresh modifier must not erase a chord whose trigger key is still held.
    [SmokeNative]::KeyDown(0xA2)
    [SmokeNative]::KeyDown(0x43)
    Start-Sleep -Milliseconds 200
    $protectedWidth = [SmokeNative]::WindowWidth($keys)
    $protectedBeforeVisible = [SmokeNative]::IsWindowVisible($keys)
    [SmokeNative]::KeyUp(0xA2)
    Start-Sleep -Milliseconds 100
    [SmokeNative]::KeyDown(0xA0)
    Start-Sleep -Milliseconds 200
    $protectedAfter = [SmokeNative]::WindowWidth($keys)
    $protectedAfterVisible = [SmokeNative]::IsWindowVisible($keys)
    [SmokeNative]::KeyUp(0xA0)
    [SmokeNative]::KeyUp(0x43)
    Assert-True $protectedBeforeVisible "active Ctrl+C chord is visible before the protection check"
    Assert-True ($protectedAfterVisible -and $protectedAfter -eq $protectedWidth) "fresh Shift does not erase an active chord whose trigger C is still held"
    Start-Sleep -Milliseconds 950
    Assert-True (-not [SmokeNative]::IsWindowVisible($keys)) "active chord fades after its trigger is released"

    # Close settings and check the trail overlay becomes visible while moving
    # and fades out after movement stops.
    [SmokeNative]::PostMessage($settings, 0x0010, [IntPtr]::Zero, [IntPtr]::Zero) | Out-Null
    Start-Sleep -Milliseconds 400
    Assert-True (-not [SmokeNative]::IsWindowVisible($settings)) "settings window closes on WM_CLOSE"
    $start = New-Object SmokeNative+POINT
    [SmokeNative]::GetCursorPos([ref]$start) | Out-Null
    [SmokeNative]::SetCursorPos(600, 500) | Out-Null
    $trailSeen = $false
    for ($i = 0; $i -lt 28; $i++) {
        [SmokeNative]::mouse_event(0x0001, 8, 0, 0, [UIntPtr]::Zero)
        Start-Sleep -Milliseconds 16
        if ([SmokeNative]::IsWindowVisible($trail)) { $trailSeen = $true }
    }
    if ([SmokeNative]::IsWindowVisible($trail)) { $trailSeen = $true }
    Assert-True $trailSeen "trail overlay is visible while the mouse moves"
    Start-Sleep -Milliseconds 750
    Assert-True (-not [SmokeNative]::IsWindowVisible($trail)) "trail overlay fades out after movement stops"

    Write-Host ""
    Write-Host "Interactive smoke test PASS"
} catch {
    $failure = $_
} finally {
    Get-Process ZaYuCursorHalo -ErrorAction SilentlyContinue | Stop-Process -Force
    Start-Sleep -Milliseconds 250
    if ($backup.ConfigExists) {
        [System.IO.File]::WriteAllBytes($configPath, $backup.ConfigBytes)
    } elseif (Test-Path -LiteralPath $configPath) {
        Remove-Item -LiteralPath $configPath -Force
    }
    if (-not (Test-Path -LiteralPath $runKey)) {
        New-Item -Path $runKey -Force | Out-Null
    }
    foreach ($name in $runNames) {
        $value = $backup.Run[$name]
        if ($null -ne $value -and "$value" -ne "") {
            Set-ItemProperty -LiteralPath $runKey -Name $name -Value $value
        } else {
            Remove-ItemProperty -LiteralPath $runKey -Name $name -ErrorAction SilentlyContinue
        }
    }
}

if ($null -ne $failure) {
    Write-Host ""
    Write-Error $failure
    exit 1
}
exit 0
