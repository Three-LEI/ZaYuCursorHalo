#include "core/base.h"
#include "core/key_display_core.h"
#include "core/keys.h"
#include "core/settings.h"
#include "core/trail_raster.h"
#include "gfx/draw.h"

#include <windows.h>

#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace
{
int g_passed = 0;
int g_failed = 0;

std::wstring Join(const std::vector<std::wstring>& labels)
{
    std::wstring result;
    for (size_t i = 0; i < labels.size(); ++i)
    {
        if (i)
            result += L"+";
        result += labels[i];
    }
    return result;
}

void Check(bool condition, const char* test, const char* detail)
{
    if (condition)
    {
        ++g_passed;
        return;
    }
    ++g_failed;
    std::printf("  FAIL [%s] %s\n", test, detail);
}

std::wstring LatestLabels(const KeyDisplayCore& core)
{
    if (core.Rows().empty())
        return std::wstring();
    return Join(core.Rows().back().labels);
}

void TestCtrlChordRegression()
{
    const char* name = "Ctrl+letter release must not fall back to Ctrl";
    KeyDisplayConfig config;
    config.delayMs = 650;
    KeyDisplayCore core;
    core.Configure(config);
    const uint64_t t = 10000;
    Check(core.KeyDown(VK_LCONTROL, t), name, "Ctrl down should create a modifier-only row");
    Check(LatestLabels(core) == L"Ctrl", name, "Ctrl row label");
    Check(core.KeyDown('C', t + 100), name, "C down should upgrade the row");
    Check(core.Rows().size() == 1, name, "Ctrl+C must stay in a single row");
    Check(LatestLabels(core) == L"Ctrl+C", name, "Ctrl+C labels");
    Check(!core.KeyDown('C', t + 120), name, "auto-repeat must be ignored");
    Check(core.KeyUp('C', t + 300), name, "C up should start linger");
    Check(!core.Rows().back().active, name, "row should be lingering after trigger release");
    Check(core.Rows().back().expireAt == t + 300 + 650, name, "expire time must use the configured delay");

    bool ghostSeen = false;
    for (uint64_t now = t + 320; now < t + 300 + 650 + 180; now += 13)
    {
        core.Tick(now);
        if (!core.Rows().empty() && LatestLabels(core) == L"Ctrl")
            ghostSeen = true;
        if (!core.Rows().empty() && LatestLabels(core) != L"Ctrl+C")
            ghostSeen = true;
    }
    Check(!ghostSeen, name, "lingering chord must never be replaced by a single Ctrl ghost");
    Check(core.Rows().size() == 1 && LatestLabels(core) == L"Ctrl+C", name, "Ctrl+C remains visible during delay and fade");
    Check(core.Tick(t + 300 + 650 + 181), name, "row should be removed after fade");
    Check(core.Rows().empty(), name, "no Ctrl ghost after chord fade while Ctrl is still held");
    Check(!core.Tick(t + 300 + 650 + 500), name, "no further display changes after fade");
    Check(core.Rows().empty(), name, "still empty while Ctrl remains held");
    Check(!core.KeyUp(VK_LCONTROL, t + 300 + 650 + 600), name, "releasing leftover Ctrl must not rebuild a row");
    Check(core.Rows().empty(), name, "still empty after Ctrl release");
}

void TestCtrlReleaseOrderAndNewChord()
{
    const char* name = "modifier release ordering";
    KeyDisplayConfig config;
    config.delayMs = 600;
    KeyDisplayCore core;
    core.Configure(config);
    const uint64_t t = 20000;

    // Release Ctrl before the letter; the chord stays while the letter is held.
    core.KeyDown(VK_LCONTROL, t);
    core.KeyDown('C', t + 10);
    core.KeyUp(VK_LCONTROL, t + 20);
    Check(LatestLabels(core) == L"Ctrl+C" && core.Rows().back().active, name, "chord remains active while C is held");
    core.KeyUp('C', t + 400);
    uint64_t fadeAt = t + 400 + 600 + 180;
    core.Tick(fadeAt - 1);
    Check(LatestLabels(core) == L"Ctrl+C", name, "chord stays during fade");
    core.Tick(fadeAt + 1);
    Check(core.Rows().empty(), name, "no ghost after chord fade");

    // A fresh trigger while the previous chord lingers replaces it in non-stack mode.
    core.KeyDown(VK_LCONTROL, t + 5000);
    core.KeyDown('C', t + 5010);
    core.KeyUp('C', t + 5020);
    core.KeyDown('D', t + 5100);
    Check(core.Rows().size() == 1 && LatestLabels(core) == L"Ctrl+D", name, "new chord replaces lingering chord");
    Check(core.Rows().back().active && core.Rows().back().trigger == 'D', name, "new chord should be active");
    core.KeyUp('D', t + 5200);
    core.Tick(t + 5200 + 600 + 181);
    Check(core.Rows().empty(), name, "no ghost after second chord");
    core.KeyUp(VK_LCONTROL, t + 6000);
    core.KeyDown(VK_LCONTROL, t + 6001);
    Check(LatestLabels(core) == L"Ctrl", name, "a fresh Ctrl press shows Ctrl again");
}

void TestStackMode()
{
    const char* name = "stack mode";
    KeyDisplayConfig config;
    config.stack = true;
    config.delayMs = 650;
    config.stackDelayMs = 650;
    KeyDisplayCore core;
    core.Configure(config);
    const uint64_t t = 30000;
    core.KeyDown(VK_LCONTROL, t);
    core.KeyDown('C', t + 10);
    core.KeyUp('C', t + 20);
    Check(core.Rows().size() == 1 && !core.Rows()[0].active, name, "first chord lingering");
    core.KeyDown('V', t + 100);
    Check(core.Rows().size() == 2, name, "second chord adds a row");
    Check(core.Rows()[1].labels == std::vector<std::wstring>({L"Ctrl", L"V"}), name, "second row labels");
    Check(core.Rows()[1].active, name, "second row active");
    core.KeyUp('V', t + 150);
    core.Tick(t + 860);
    Check(core.Rows().size() == 1 && LatestLabels(core) == L"Ctrl+V", name, "oldest row expires first");
    core.Tick(t + 990);
    Check(core.Rows().empty(), name, "all rows expire and no Ctrl ghost is added");
    core.KeyUp(VK_LCONTROL, t + 1100);
    core.KeyDown(VK_LCONTROL, t + 1200);
    Check(LatestLabels(core) == L"Ctrl", name, "fresh Ctrl after all rows still works");
}

void TestModifierLabelsAndFiltering()
{
    const char* name = "modifier-only row and letter filtering";
    KeyDisplayCore core;
    KeyDisplayConfig config;
    core.Configure(config);
    const uint64_t t = 40000;
    core.KeyDown(VK_LCONTROL, t);
    Check(LatestLabels(core) == L"Ctrl", name, "Ctrl");
    core.KeyDown(VK_LSHIFT, t + 10);
    Check(LatestLabels(core) == L"Ctrl+Shift", name, "Ctrl+Shift update");
    core.KeyUp(VK_LSHIFT, t + 20);
    Check(LatestLabels(core) == L"Ctrl", name, "Shift release keeps Ctrl");
    core.KeyUp(VK_LCONTROL, t + 30);
    core.Tick(t + 1000);
    Check(core.Rows().empty(), name, "modifier-only row fades");
    Check(!core.KeyDown('A', t + 1100), name, "plain letters hidden by default");
    Check(core.Rows().empty(), name, "filtered letter creates no row");
    core.KeyUp('A', t + 1150);
    config.showLetterKeys = true;
    core.Configure(config);
    Check(core.KeyDown('A', t + 1200), name, "plain letters shown when enabled");
    Check(LatestLabels(core) == L"A", name, "plain letter label");
    Check(core.KeyDown(VK_F1, t + 1210), name, "second plain key replaces non-stack row");
    Check(core.Rows().size() == 1 && LatestLabels(core) == L"F1", name, "F1 row");
    core.KeyUp('A', t + 1220);
    core.KeyUp(VK_F1, t + 1230);
    core.Tick(t + 1230 + 650 + 181);
    Check(core.Rows().empty(), name, "plain letter rows fade");
}

void TestImeAndReconcile()
{
    const char* name = "IME and synthetic key-up recovery";
    KeyDisplayConfig config;
    KeyDisplayCore core;
    core.Configure(config);
    const uint64_t t = 50000;
    core.KeyDown(VK_LCONTROL, t);
    core.KeyDown('C', t + 10);
    Check(core.ImeEnd(t + 20), name, "IME ends active chord");
    Check(!core.Rows().back().active, name, "IME starts normal linger");
    core.Tick(t + 20 + 650 + 181);
    Check(core.Rows().empty(), name, "no modifier ghost after IME while Ctrl is held");
    core.KeyUp(VK_LCONTROL, t + 2000);
    core.KeyUp('C', t + 2001);

    core.KeyDown(VK_LCONTROL, t + 3000);
    core.KeyDown('V', t + 3010);
    const bool changed = core.Reconcile(
        [](UINT vk) { return vk == VK_LCONTROL; },
        t + 3100);
    Check(changed, name, "reconcile detects missed key-up");
    Check(!core.Rows().back().active, name, "reconciled chord lingers normally");
    core.Tick(t + 3100 + 650 + 181);
    Check(core.Rows().empty(), name, "reconciled chord does not leave Ctrl ghost");
    core.KeyUp(VK_LCONTROL, t + 5000);
}

void TestFreshModifierGestures()
{
    const char* name = "fresh modifier gestures during linger";

    // Non-stack: tapping Ctrl again during the first row's fade must replace
    // it immediately. Waiting for the old row's whole linger would make a new
    // gesture look ignored for up to ~800 ms.
    {
        KeyDisplayConfig config;
        config.delayMs = 600;
        KeyDisplayCore core;
        core.Configure(config);
        const uint64_t t = 60000;
        Check(core.KeyDown(VK_LCONTROL, t), name, "Ctrl down");
        Check(core.KeyUp(VK_LCONTROL, t + 30), name, "Ctrl up starts fade");
        Check(core.KeyDown(VK_LCONTROL, t + 100), name, "fresh Ctrl replaces fading Ctrl row immediately");
        Check(core.Rows().size() == 1 && core.Rows().back().active &&
            LatestLabels(core) == L"Ctrl", name, "single active fresh Ctrl row");
        Check(core.Rows().back().bornAt == t + 100, name, "fresh Ctrl row time");
        Check(!core.Tick(t + 150), name, "tick must not duplicate an active modifier-only row");
        Check(core.Rows().size() == 1, name, "still a single Ctrl row");
        core.KeyUp(VK_LCONTROL, t + 200);
        core.Tick(t + 200 + 600 + 181);
        Check(core.Rows().empty(), name, "re-tap row fades cleanly");
    }

    // Stack: the re-tap is a new gesture and appears immediately as a second row.
    {
        KeyDisplayConfig config;
        config.stack = true;
        config.stackDelayMs = 600;
        KeyDisplayCore core;
        core.Configure(config);
        const uint64_t t = 61000;
        Check(core.KeyDown(VK_LCONTROL, t), name, "stack Ctrl down");
        core.KeyUp(VK_LCONTROL, t + 30);
        Check(core.KeyDown(VK_LCONTROL, t + 100), name, "stack re-tap adds a row immediately");
        Check(core.Rows().size() == 2 && core.Rows().back().active &&
            core.Rows().back().trigger == 0, name, "stack re-tap row active");
        Check(!core.Tick(t + 150), name, "stack tick does not duplicate modifier-only row");
        Check(core.Rows().size() == 2, name, "stack still has two rows");
        core.KeyUp(VK_LCONTROL, t + 200);
        core.Tick(t + 1000);
        Check(core.Rows().empty(), name, "stack rows expire without ghosts");
    }

    // Non-stack: a fresh Shift pressed while an already-released chord lingers
    // immediately replaces it (Keyviz issue #400 semantics: release the
    // modifier and press it again after the keystroke).
    {
        KeyDisplayConfig config;
        config.delayMs = 600;
        KeyDisplayCore core;
        core.Configure(config);
        const uint64_t t = 62000;
        core.KeyDown(VK_LCONTROL, t);
        core.KeyDown('C', t + 10);
        core.KeyUp('C', t + 20);
        core.KeyUp(VK_LCONTROL, t + 30);
        Check(core.KeyDown(VK_LSHIFT, t + 100), name, "fresh Shift replaces a lingering chord immediately");
        Check(core.Rows().size() == 1 && core.Rows().back().active &&
            LatestLabels(core) == L"Shift", name, "fresh Shift row active");
        core.KeyUp(VK_LSHIFT, t + 200);
        core.Tick(t + 200 + 600 + 181);
        Check(core.Rows().empty(), name, "fresh Shift row fades cleanly");
    }

    // Ctrl from the chord is still physically down: the fresh Shift must stay
    // hidden while Ctrl is down. As soon as Ctrl is released, suppression for
    // the chord ends, and the next tick may replace the fading chord.
    {
        KeyDisplayConfig config;
        config.delayMs = 600;
        KeyDisplayCore core;
        core.Configure(config);
        const uint64_t t = 63000;
        core.KeyDown(VK_LCONTROL, t);
        core.KeyDown('C', t + 10);
        core.KeyUp('C', t + 20);
        Check(!core.KeyDown(VK_LSHIFT, t + 100), name, "Shift is suppressed while chord Ctrl is down");
        Check(core.Rows().size() == 1 && LatestLabels(core) == L"Ctrl+C",
            name, "chord stays intact while Shift is held");
        core.KeyUp(VK_LCONTROL, t + 200);
        Check(core.Rows().size() == 1, name, "chord still lingers after Ctrl release");
        Check(core.Tick(t + 250), name, "Shift appears as soon as chord Ctrl is released");
        Check(core.Rows().size() == 1 && core.Rows().back().active &&
            LatestLabels(core) == L"Shift", name, "Shift row after shared suppression ends");
        core.KeyUp(VK_LSHIFT, t + 300);
        core.Tick(t + 300 + 600 + 181);
        Check(core.Rows().empty(), name, "late Shift row fades cleanly");
    }

    // A fresh modifier must not erase a chord whose trigger key is still
    // physically held. After that trigger is released, the fresh modifier can
    // replace the now-fading chord on the next tick.
    {
        KeyDisplayConfig config;
        config.delayMs = 600;
        KeyDisplayCore core;
        core.Configure(config);
        const uint64_t t = 64000;
        core.KeyDown(VK_LCONTROL, t);
        core.KeyDown('C', t + 10);
        core.KeyUp(VK_LCONTROL, t + 20);
        Check(core.Rows().size() == 1 && core.Rows().back().active &&
            core.Rows().back().trigger == 'C', name, "chord active while C is held");
        Check(!core.KeyDown(VK_LSHIFT, t + 100), name, "fresh Shift waits while chord trigger C is held");
        Check(core.Rows().size() == 1 && core.Rows().back().active &&
            LatestLabels(core) == L"Ctrl+C", name, "active chord is preserved");
        core.KeyUp('C', t + 200);
        Check(!core.Rows().back().active, name, "C release starts the chord linger");
        Check(core.Tick(t + 250), name, "Shift replaces the now-fading chord");
        Check(core.Rows().size() == 1 && core.Rows().back().active &&
            LatestLabels(core) == L"Shift", name, "Shift row after trigger release");
        core.KeyUp(VK_LSHIFT, t + 300);
        core.Tick(t + 300 + 600 + 181);
        Check(core.Rows().empty(), name, "replacement Shift row fades cleanly");
    }
}

void TestKeysAndHotkeys()
{
    const char* name = "key labels and hotkey parsing";
    Check(LabelForVk(VK_LCONTROL) == L"Ctrl", name, "Ctrl label");
    Check(LabelForVk(VK_LWIN) == L"Win", name, "Win label");
    Check(LabelForVk(VK_F1) == L"F1", name, "F1 label");
    Check(LabelForVk(VK_F12) == L"F12", name, "F12 label");
    HotkeyBinding binding;
    Check(ParseHotkey(L"Ctrl+Alt+H", binding) && binding.vk == 'H' &&
        binding.modifiers == (MOD_CONTROL | MOD_ALT), name, "parse default");
    Check(ParseHotkey(L"Shift+Ctrl+F5", binding) && binding.vk == VK_F5 &&
        binding.modifiers == (MOD_SHIFT | MOD_CONTROL), name, "parse F5 hotkey");
    Check(!ParseHotkey(L"Ctrl+Alt+F12", binding), name, "F12 is not a supported hotkey");
    Check(!ParseHotkey(L"H", binding), name, "hotkey without modifier is rejected");
    Check(FormatHotkey(DefaultHotkey()) == L"Ctrl+Alt+H", name, "format default");
}

void TestSettingsRoundTrip()
{
    const char* name = "settings round-trip and legacy INI";
    wchar_t tempDirectory[MAX_PATH] = {};
    GetTempPathW(MAX_PATH, tempDirectory);
    const std::wstring modern = std::wstring(tempDirectory) + L"zayu-test-modern.ini";
    const std::wstring legacy = std::wstring(tempDirectory) + L"zayu-test-legacy.ini";
    DeleteFileW(modern.c_str());
    DeleteFileW(legacy.c_str());

    AppSettings settings = DefaultSettings();
    settings.enabled = false;
    settings.radiusDip = 55;
    settings.opacityPercent = 77;
    settings.accentRgb = 0x123456;
    settings.haloStyle = HaloStyle::Crosshair;
    settings.hotkey = HotkeyBinding{MOD_CONTROL | MOD_SHIFT, 'K'};
    settings.theme = ThemeMode::Dark;
    settings.showKeys = false;
    settings.keySkin = KeySkin::Minimal;
    settings.keyPosition = KeyPosition::Top;
    settings.keyDelayMs = 900;
    settings.showLetterKeys = true;
    settings.keyScalePercent = 130;
    settings.keyOpacityPercent = 70;
    settings.keyStack = true;
    settings.keyStackDelayMs = 1200;
    settings.keyTextAuto = false;
    settings.keyTextRgb = 0xABCDEF;
    settings.keyStyleAuto = false;
    settings.keyStyleRgb = 0x112233;
    settings.keyCustomX = 321;
    settings.keyCustomY = 654;
    settings.keyCustomSet = true;
    settings.trailEnabled = true;
    settings.trailLengthPercent = 140;
    settings.trailLifetimeMs = 640;
    settings.trailSmoothness = 35;
    settings.trailWidthPercent = 120;
    settings.trailOpacityPercent = 80;
    settings.trailGlowPercent = 45;
    settings.trailColorAuto = false;
    settings.trailColorRgb = 0x445566;
    settings.clickSoundPreset = ClickSoundPreset::Wood;
    settings.clickVolumePercent = 42;
    settings.timerMode = TimerMode::CountDown;
    settings.timerCountdownMinutes = 25;
    settings.clickSoundFile = L"C:\\Users\\Test\\音效.wav";
    Check(SaveSettings(modern, settings), name, "save modern INI");
    const AppSettings loaded = LoadSettings(modern);
    Check(loaded.enabled == settings.enabled, name, "enabled");
    Check(loaded.radiusDip == 55 && loaded.opacityPercent == 77 && loaded.accentRgb == 0x123456, name, "highlight values");
    Check(loaded.haloStyle == HaloStyle::Crosshair, name, "halo style");
    Check(loaded.hotkey.vk == 'K' && loaded.hotkey.modifiers == (MOD_CONTROL | MOD_SHIFT), name, "hotkey");
    Check(loaded.theme == ThemeMode::Dark && loaded.showKeys == false, name, "general values");
    Check(loaded.keySkin == KeySkin::Minimal && loaded.keyPosition == KeyPosition::Top, name, "key enums");
    Check(loaded.keyDelayMs == 900 && loaded.keyStack && loaded.keyStackDelayMs == 1200, name, "key timing");
    Check(!loaded.keyTextAuto && loaded.keyTextRgb == 0xABCDEF, name, "key text color");
    Check(!loaded.keyStyleAuto && loaded.keyStyleRgb == 0x112233, name, "key style color");
    Check(loaded.trailEnabled && loaded.trailLengthPercent == 140 && loaded.trailLifetimeMs == 640, name, "trail values");
    Check(!loaded.trailColorAuto && loaded.trailColorRgb == 0x445566, name, "trail color");
    Check(loaded.clickSoundFile == L"C:\\Users\\Test\\音效.wav", name, "UTF-8 path round trip");
    Check(loaded.clickSoundPreset == ClickSoundPreset::Wood && loaded.clickVolumePercent == 42, name, "click sound");
    Check(loaded.timerMode == TimerMode::CountDown && loaded.timerCountdownMinutes == 25, name, "timer");

    const std::wstring legacyText =
        L"; old config\r\n"
        L"[general]\r\nenabled=0\r\nhotkey=Ctrl+Shift+Q\r\ntheme=dark\r\nshow_keys=0\r\nfirst_run=0\r\n"
        L"[highlight]\r\nradius=99\r\nopacity=10\r\ncolor=0x0a0b0c\r\nstyle=dot\r\n"
        L"[keys]\r\nskin=neon\r\nposition=custom\r\ndelay_ms=9999\r\nshow_letter_keys=1\r\nstack=1\r\n"
        L"stack_delay_ms=5000\r\nscale_percent=200\r\nopacity_percent=5\r\nstyle_color=112233\r\ntext_color=auto\r\n"
        L"custom_x=123\r\ncustom_y=456\r\ncustom_set=1\r\n"
        L"[trail]\r\nenabled=1\r\nlength_percent=10\r\nlifetime_ms=50\r\nsmoothness=500\r\n"
        L"width_percent=999\r\nopacity_percent=1\r\nglow_percent=400\r\ncolor_auto=0\r\ncolor=445566\r\n";
    std::vector<uint8_t> legacyBytes;
    legacyBytes.push_back(0xFF);
    legacyBytes.push_back(0xFE);
    for (wchar_t ch : legacyText)
    {
        legacyBytes.push_back(static_cast<uint8_t>(ch & 0xFF));
        legacyBytes.push_back(static_cast<uint8_t>((ch >> 8) & 0xFF));
    }
    Check(app::WriteFileBytes(legacy, legacyBytes.data(), legacyBytes.size()), name, "write legacy UTF-16 INI");
    const AppSettings old = LoadSettings(legacy);
    Check(old.enabled == false && old.showKeys == false, name, "legacy booleans");
    Check(old.hotkey.vk == 'Q' && old.hotkey.modifiers == (MOD_CONTROL | MOD_SHIFT), name, "legacy hotkey");
    Check(old.radiusDip == 80 && old.opacityPercent == 30 && old.accentRgb == 0x0A0B0C, name, "legacy highlight clamps");
    Check(old.keySkin == KeySkin::Minimal, name, "legacy neon maps to minimal");
    Check(old.keyPosition == KeyPosition::Custom && old.keyCustomSet && old.keyCustomX == 123 && old.keyCustomY == 456, name, "legacy custom position");
    Check(old.keyDelayMs == 2000 && old.keyStackDelayMs == 3000 && old.keyScalePercent == 150 && old.keyOpacityPercent == 20, name, "legacy key clamps");
    Check(!old.keyStyleAuto && old.keyStyleRgb == 0x112233 && old.keyTextAuto, name, "legacy style/text colors");
    Check(old.trailEnabled && old.trailLengthPercent == 50 && old.trailLifetimeMs == 100 && old.trailSmoothness == 100 &&
        old.trailWidthPercent == 200 && old.trailOpacityPercent == 10 && old.trailGlowPercent == 100, name, "legacy trail clamps");
    Check(!old.trailColorAuto && old.trailColorRgb == 0x445566, name, "legacy trail color");
    DeleteFileW(modern.c_str());
    DeleteFileW(legacy.c_str());
}

uint8_t PixelAlpha(const trail::Bitmap& bitmap, int worldX, int worldY)
{
    const int x = worldX - bitmap.left;
    const int y = worldY - bitmap.top;
    if (x < 0 || y < 0 || x >= bitmap.width || y >= bitmap.height)
        return 0;
    return bitmap.pixels[(static_cast<size_t>(y) * static_cast<size_t>(bitmap.width) + static_cast<size_t>(x)) * 4 + 3];
}

void SaveTrailShowcase(const trail::Bitmap& bitmap, const std::wstring& path)
{
    const int margin = 24;
    const int width = bitmap.width + margin * 2;
    const int height = bitmap.height + margin * 2;
    Gdiplus::Bitmap canvas(width, height, PixelFormat32bppARGB);
    {
        Gdiplus::Graphics graphics(&canvas);
        graphics.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        Gdiplus::SolidBrush background(draw::ToGp(app::Rgb(0x0F1420)));
        graphics.FillRectangle(&background, 0, 0, width, height);
        Gdiplus::Bitmap trailBitmap(bitmap.width, bitmap.height, bitmap.width * 4, PixelFormat32bppPARGB,
            const_cast<uint8_t*>(bitmap.pixels.data()));
        graphics.DrawImage(&trailBitmap, margin, margin, bitmap.width, bitmap.height);
    }
    draw::SavePng(&canvas, path);
}

void TestTrailRaster(const std::wstring& dumpDirectory)
{
    const char* name = "trail self-crossing rasterizer";
    trail::Params params;
    params.coreWidth = 11.0f;
    params.glowRadius = 6.0f;
    params.opacity = 1.0f;
    params.smoothness = 0.0f;
    params.color = app::Rgb(0x5B8DFF);

    // Repeated left/right sweeps overlap exactly; this is the path shape that
    // created transparent holes in the old alternating-fill ribbon.
    std::vector<trail::Point> sweeps = {
        {80.0f, 200.0f}, {420.0f, 200.0f}, {80.0f, 200.0f}, {420.0f, 200.0f}, {80.0f, 200.0f},
    };
    const trail::Bitmap straight = trail::Rasterize(sweeps, params, nullptr);
    Check(!straight.Empty(), name, "rasterizer returns a bitmap");
    Check(PixelAlpha(straight, 250, 200) > 200, name, "overlapping centerline must not be transparent");
    bool centerBandHole = false;
    for (int x = 120; x <= 380; x += 4)
    {
        for (int dy = -2; dy <= 2; ++dy)
        {
            if (PixelAlpha(straight, x, 200 + dy) < 128)
                centerBandHole = true;
        }
    }
    Check(!centerBandHole, name, "no transparent hole across overlapping sweeps");
    bool premultiplied = true;
    for (size_t i = 0; i < straight.pixels.size(); i += 4)
    {
        const uint8_t b = straight.pixels[i + 0];
        const uint8_t g = straight.pixels[i + 1];
        const uint8_t r = straight.pixels[i + 2];
        const uint8_t a = straight.pixels[i + 3];
        if (r > a + 1 || g > a + 1 || b > a + 1)
            premultiplied = false;
    }
    Check(premultiplied, name, "output pixels use premultiplied alpha");

    // A smooth figure-eight self-crosses in its center.
    params.smoothness = 0.65f;
    std::vector<trail::Point> loops;
    for (int i = 0; i < 96; ++i)
    {
        const float t = 6.28318530718f * static_cast<float>(i) / 95.0f;
        loops.push_back(trail::Point{320.0f + 230.0f * std::sin(t), 180.0f + 52.0f * std::sin(2.0f * t)});
    }
    const trail::Bitmap crossing = trail::Rasterize(loops, params, nullptr);
    Check(!crossing.Empty(), name, "figure-eight bitmap");
    Check(PixelAlpha(crossing, 320, 180) > 80, name, "figure-eight crossing stays filled");

    params.opacity = 0.0f;
    Check(trail::Rasterize(loops, params, nullptr).Empty(), name, "zero opacity produces no bitmap");

    if (!dumpDirectory.empty())
    {
        const std::wstring path = dumpDirectory + L"\\trail-self-cross.png";
        SaveTrailShowcase(straight, path);
    }
}
} // namespace

int wmain(int argc, wchar_t** argv)
{
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    std::wstring dumpDirectory;
    for (int i = 1; i < argc; ++i)
    {
        if (wcscmp(argv[i], L"--dump-dir") == 0 && i + 1 < argc)
            dumpDirectory = argv[++i];
    }
    Gdiplus::GdiplusStartupInput input;
    ULONG_PTR token = 0;
    const bool gdiplus = Gdiplus::GdiplusStartup(&token, &input, nullptr) == Gdiplus::Ok;
    if (!dumpDirectory.empty())
        app::EnsureDirectory(dumpDirectory);

    std::printf("ZaYuCursorHalo tests\n");
    TestCtrlChordRegression();
    TestCtrlReleaseOrderAndNewChord();
    TestStackMode();
    TestModifierLabelsAndFiltering();
    TestImeAndReconcile();
    TestFreshModifierGestures();
    TestKeysAndHotkeys();
    TestSettingsRoundTrip();
    TestTrailRaster(dumpDirectory);

    if (gdiplus)
        Gdiplus::GdiplusShutdown(token);
    std::printf("Checks passed: %d, failed: %d\n", g_passed, g_failed);
    if (g_failed == 0)
        std::printf("ALL TESTS PASSED\n");
    return g_failed == 0 ? 0 : 1;
}
