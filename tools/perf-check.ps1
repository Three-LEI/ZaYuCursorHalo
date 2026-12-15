param(
    [string]$Exe = "dist\ZaYuCursorHalo.exe",
    [int]$DurationSeconds = 3,
    [int]$IdleCpuMs = 2000,
    [ValidateSet("hook", "setcursor")]
    [string]$InputMode = "hook"
)

# Measures halo tracking lag, idle CPU, moving CPU and resident memory in a
# clean halo-only configuration. The current user's config.ini and HKCU Run
# values are temporarily replaced and restored in the finally block.

$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
if (-not [System.IO.Path]::IsPathRooted($Exe)) {
    $Exe = Join-Path $root $Exe
}
$Exe = (Resolve-Path -LiteralPath $Exe).Path
$app = $null
$second = $null

function Stop-TestProcesses {
    foreach ($started in @($second, $app)) {
        if ($null -ne $started) {
            try {
                if (-not $started.HasExited) {
                    Stop-Process -Id $started.Id -Force -ErrorAction SilentlyContinue
                }
            } catch {
            }
        }
    }
    # Also clean up any stale copy of the same executable (e.g. a previous
    # interrupted run with a renamed test build).
    Get-Process -ErrorAction SilentlyContinue | ForEach-Object {
        try {
            if ($_.Path -eq $Exe) {
                Stop-Process -Id $_.Id -Force -ErrorAction SilentlyContinue
            }
        } catch {
        }
    }
}

function Get-PrivateWorkingSetMb([int]$ProcessId) {
    try {
        $row = Get-CimInstance Win32_PerfRawData_PerfProc_Process -Filter "IDProcess=$ProcessId" -ErrorAction Stop
        if ($null -ne $row) {
            return [math]::Round($row.WorkingSetPrivate / 1MB, 1)
        }
    } catch {
    }
    return 0
}

Add-Type -TypeDefinition @'
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Runtime.InteropServices;

public static class ZPerf
{
    [DllImport("user32.dll")] public static extern bool SetProcessDPIAware();
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] public static extern IntPtr FindWindow(string className, string title);
    [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr hWnd);
    [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr hWnd, out RECT rect);
    [DllImport("user32.dll")] public static extern bool GetCursorPos(out POINT point);
    [DllImport("user32.dll")] public static extern bool SetCursorPos(int x, int y);
    [DllImport("user32.dll")] public static extern int GetSystemMetrics(int index);
    [DllImport("user32.dll")] public static extern void mouse_event(uint flags, int dx, int dy, uint data, UIntPtr extraInfo);
    [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr hWnd, uint msg, IntPtr wParam, IntPtr lParam);
    [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr hWnd, out uint pid);
    [DllImport("winmm.dll")] public static extern uint timeBeginPeriod(uint period);
    [DllImport("winmm.dll")] public static extern uint timeEndPeriod(uint period);

    [StructLayout(LayoutKind.Sequential)]
    public struct RECT { public int Left, Top, Right, Bottom; }
    [StructLayout(LayoutKind.Sequential)]
    public struct POINT { public int X, Y; }

    public static double CpuMilliseconds(int pid, int milliseconds)
    {
        Process process = Process.GetProcessById(pid);
        TimeSpan start = process.TotalProcessorTime;
        System.Threading.Thread.Sleep(milliseconds);
        process.Refresh();
        return (process.TotalProcessorTime - start).TotalMilliseconds;
    }

    public static string Motion(IntPtr halo, IntPtr main, int seconds, string inputMode)
    {
        uint pid;
        GetWindowThreadProcessId(main, out pid);
        Process process = Process.GetProcessById((int)pid);
        int sw = GetSystemMetrics(0);
        int sh = GetSystemMetrics(1);
        int centerX = sw / 2;
        int centerY = sh / 2 - 140;
        bool hookless = string.Equals(inputMode, "setcursor", StringComparison.OrdinalIgnoreCase);
        // Warm up at the start point so the first frame does not include a
        // one-time cursor jump from wherever the pointer happened to be.
        SetCursorPos(centerX, centerY);
        System.Threading.Thread.Sleep(220);
        timeBeginPeriod(1);
        Stopwatch phaseWatch = Stopwatch.StartNew();
        // SetCursorPos deliberately bypasses WH_MOUSE_LL (like an elevated
        // foreground window does). Prime the app so its adaptive polling
        // fallback is active before sampling steady-state tracking.
        if (hookless)
        {
            while (phaseWatch.ElapsedMilliseconds < 300)
            {
                double pt = phaseWatch.Elapsed.TotalSeconds;
                SetCursorPos(
                    centerX + (int)Math.Round(260.0 * Math.Sin(2.0 * Math.PI * pt * 1.4)),
                    centerY + (int)Math.Round(40.0 * Math.Sin(2.0 * Math.PI * pt * 0.7)));
                System.Threading.Thread.Sleep(3);
            }
        }
        TimeSpan cpuStart = process.TotalProcessorTime;
        List<double> lags = new List<double>();
        Stopwatch sampleWatch = Stopwatch.StartNew();
        while (sampleWatch.Elapsed.TotalSeconds < seconds)
        {
            double t = phaseWatch.Elapsed.TotalSeconds;
            int targetX = centerX + (int)Math.Round(260.0 * Math.Sin(2.0 * Math.PI * t * 1.4));
            int targetY = centerY + (int)Math.Round(40.0 * Math.Sin(2.0 * Math.PI * t * 0.7));
            int nx = (int)Math.Round(targetX * 65535.0 / (sw - 1));
            int ny = (int)Math.Round(targetY * 65535.0 / (sh - 1));
            if (hookless)
                SetCursorPos(targetX, targetY);
            else
                mouse_event(0x8001, nx & 0xFFFF, ny & 0xFFFF, 0, UIntPtr.Zero);
            System.Threading.Thread.Sleep(3);
            POINT cursor;
            GetCursorPos(out cursor);
            RECT rect;
            GetWindowRect(halo, out rect);
            double hx = (rect.Left + rect.Right) / 2.0;
            double hy = (rect.Top + rect.Bottom) / 2.0;
            double dx = hx - cursor.X;
            double dy = hy - cursor.Y;
            lags.Add(Math.Sqrt(dx * dx + dy * dy));
        }
        sampleWatch.Stop();
        TimeSpan cpuEnd = process.TotalProcessorTime;
        timeEndPeriod(1);
        process.Refresh();
        lags.Sort();
        double sum = 0.0;
        foreach (double lag in lags) sum += lag;
        double avg = sum / Math.Max(1, lags.Count);
        double p95 = lags[(int)Math.Min(lags.Count - 1, Math.Floor(lags.Count * 0.95))];
        double max = lags[lags.Count - 1];
        return string.Format(
            "samples={0} avg_lag_px={1:F1} p95_lag_px={2:F1} max_lag_px={3:F1} moving_cpu_ms={4:F0} working_set_mb={5:F1} private_mb={6:F1}",
            lags.Count, avg, p95, max, (cpuEnd - cpuStart).TotalMilliseconds,
            process.WorkingSet64 / 1048576.0, process.PrivateMemorySize64 / 1048576.0);
    }
}
'@

[ZPerf]::SetProcessDPIAware() | Out-Null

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
try {
    Stop-TestProcesses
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
show_keys=0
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
enabled=0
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
    $app = Start-Process -FilePath $Exe -ArgumentList "--quiet" -PassThru
    Start-Sleep -Milliseconds 1800
    if ($app.HasExited) { throw "application exited during startup" }
    $main = [ZPerf]::FindWindow("ZaYuCursorHalo.Main", $null)
    $halo = [ZPerf]::FindWindow("ZaYuCursorHalo.Halo", $null)
    $settings = [ZPerf]::FindWindow("ZaYuCursorHalo.Settings", $null)
    if ($halo -eq [IntPtr]::Zero -or -not [ZPerf]::IsWindowVisible($halo)) { throw "halo is not visible" }

    $process = Get-Process -Id $app.Id
    "input_mode=$InputMode"
    $idleCpu = [ZPerf]::CpuMilliseconds($app.Id, $IdleCpuMs)
    $process.Refresh()
    "idle_cpu_ms=$([math]::Round($idleCpu, 1)) (over ${IdleCpuMs}ms)"
    "idle_working_set_mb=$([math]::Round($process.WorkingSet64 / 1MB, 1))"
    "idle_private_mb=$([math]::Round($process.PrivateMemorySize64 / 1MB, 1))"
    "idle_private_ws_mb=$(Get-PrivateWorkingSetMb $app.Id)"
    "motion=" + [ZPerf]::Motion($halo, $main, $DurationSeconds, $InputMode)
    "motion_private_ws_mb=$(Get-PrivateWorkingSetMb $app.Id)"
    # Let the adaptive fallback park (hook mode: immediate; hookless mode:
    # after its short idle grace) and confirm idle CPU returns to baseline.
    Start-Sleep -Milliseconds 700
    $postMotionIdleCpu = [ZPerf]::CpuMilliseconds($app.Id, $IdleCpuMs)
    "post_motion_idle_cpu_ms=$([math]::Round($postMotionIdleCpu, 1)) (over ${IdleCpuMs}ms)"

    # Open settings, then close it; hidden large surfaces should be released
    # or kept lazily depending on the build being measured.
    $second = Start-Process -FilePath $Exe -ArgumentList "--settings", "--quiet" -PassThru
    Start-Sleep -Milliseconds 1200
    $process.Refresh()
    "settings_open_working_set_mb=$([math]::Round($process.WorkingSet64 / 1MB, 1))"
    "settings_open_private_mb=$([math]::Round($process.PrivateMemorySize64 / 1MB, 1))"
    "settings_open_private_ws_mb=$(Get-PrivateWorkingSetMb $app.Id)"
    [ZPerf]::PostMessage($settings, 0x0010, [IntPtr]::Zero, [IntPtr]::Zero) | Out-Null
    Start-Sleep -Milliseconds 900
    $process.Refresh()
    "settings_closed_working_set_mb=$([math]::Round($process.WorkingSet64 / 1MB, 1))"
    "settings_closed_private_mb=$([math]::Round($process.PrivateMemorySize64 / 1MB, 1))"
    "settings_closed_private_ws_mb=$(Get-PrivateWorkingSetMb $app.Id)"
} catch {
    $failure = $_
} finally {
    Stop-TestProcesses
    Start-Sleep -Milliseconds 300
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
    Write-Error $failure
    exit 1
}
