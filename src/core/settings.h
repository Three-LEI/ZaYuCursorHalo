#pragma once

#include "core/keys.h"

#include <windows.h>

#include <string>

enum class HaloStyle
{
    Ring,
    Double,
    Crosshair,
    Dot,
};

enum class KeySkin
{
    Classic,
    Minimal,
    Mechanical,
    Win98,
};

enum class KeyPosition
{
    Bottom,
    Top,
    FollowCursor,
    Custom,
};

enum class ClickSoundPreset
{
    Default,
    Soft,
    Crisp,
    Wood,
    Synth,
    Custom,
};

enum class TimerMode
{
    CountUp,
    CountDown,
};

enum class ThemeMode
{
    System,
    Light,
    Dark,
};

enum class SettingsDomain
{
    Master,
    Highlight,
    Keys,
    Trail,
    Click,
    Timer,
    Theme,
    AutoStart,
    All,
};

struct AppSettings
{
    bool enabled = true;
    bool startWithWindows = false;
    HotkeyBinding hotkey = DefaultHotkey();
    ThemeMode theme = ThemeMode::System;
    bool showKeys = true;
    bool firstRun = true;

    int radiusDip = 36;
    int opacityPercent = 95;
    unsigned accentRgb = 0x5B8DFF;
    HaloStyle haloStyle = HaloStyle::Ring;

    KeySkin keySkin = KeySkin::Classic;
    KeyPosition keyPosition = KeyPosition::Bottom;
    int keyDelayMs = 650;
    bool showLetterKeys = false;
    int keyScalePercent = 100;
    int keyOpacityPercent = 100;
    bool keyStack = false;
    int keyStackDelayMs = 650;
    bool keyTextAuto = true;
    unsigned keyTextRgb = 0xFFFFFF;
    bool keyStyleAuto = true;
    unsigned keyStyleRgb = 0xFFFFFF;
    int keyCustomX = 0;
    int keyCustomY = 0;
    bool keyCustomSet = false;

    bool clickRippleEnabled = false;
    bool clickSoundEnabled = false;
    int clickVolumePercent = 100;
    unsigned clickLeftRgb = 0x5B8DFF;
    unsigned clickRightRgb = 0xFF6B6B;
    ClickSoundPreset clickSoundPreset = ClickSoundPreset::Default;
    std::wstring clickSoundFile;

    bool timerEnabled = true;
    bool timerAutoStart = false;
    bool timerShowHours = true;
    bool timerResetOnStop = false;
    TimerMode timerMode = TimerMode::CountUp;
    int timerCountdownMinutes = 5;
    int timerX = 0;
    int timerY = 0;
    bool timerHasPosition = false;

    bool trailEnabled = false;
    int trailLengthPercent = 100;
    int trailLifetimeMs = 320;
    int trailSmoothness = 70;
    int trailWidthPercent = 100;
    int trailOpacityPercent = 100;
    int trailGlowPercent = 60;
    bool trailColorAuto = true;
    unsigned trailColorRgb = 0x5B8DFF;
};

AppSettings DefaultSettings();
AppSettings LoadSettings(const std::wstring& path);
bool SaveSettings(const std::wstring& path, const AppSettings& settings);

HaloStyle ParseHaloStyle(const std::wstring& text);
std::wstring FormatHaloStyle(HaloStyle style);
KeySkin ParseKeySkin(const std::wstring& text);
std::wstring FormatKeySkin(KeySkin skin);
KeyPosition ParseKeyPosition(const std::wstring& text);
std::wstring FormatKeyPosition(KeyPosition position);
ClickSoundPreset ParseClickSoundPreset(const std::wstring& text);
std::wstring FormatClickSoundPreset(ClickSoundPreset preset);
TimerMode ParseTimerMode(const std::wstring& text);
std::wstring FormatTimerMode(TimerMode mode);
ThemeMode ParseThemeMode(const std::wstring& text);
std::wstring FormatThemeMode(ThemeMode mode);

int ClampKeyDelay(int value);
int ClampCountdownMinutes(int value);

bool ApplyAutoStart(bool enabled);
bool AutoStartEntryExists();
