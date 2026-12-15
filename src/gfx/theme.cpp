#include "gfx/theme.h"

#include <cmath>

namespace
{
app::Rgba Color(unsigned rgb, uint8_t alpha = 255)
{
    return app::Rgb(rgb, alpha);
}
} // namespace

Palette MakePalette(bool dark)
{
    Palette p;
    if (!dark)
    {
        p.window = Color(0xF7F8FC);
        p.sidebar = Color(0xF0F3F9);
        p.card = Color(0xFFFFFF);
        p.cardAlt = Color(0xF7F9FD);
        p.border = Color(0xE3E7F0);
        p.divider = Color(0xEBEEF5);
        p.text = Color(0x151923);
        p.muted = Color(0x6F778A);
        p.subtle = Color(0x9299A9);
        p.hover = Color(0xE7ECF6);
        p.control = Color(0xF1F4FA);
        p.controlHover = Color(0xE7ECF5);
        p.track = Color(0xE1E6F0);
        p.switchOff = Color(0xCBD2DF);
        p.white = Color(0xFFFFFF);
        p.danger = Color(0xD04A4A);
        p.dangerSoft = Color(0xFCECEC);
        p.success = Color(0x1D9A67);
        p.shadow = Color(0x0B1020, 70);
    }
    else
    {
        p.window = Color(0x12151C);
        p.sidebar = Color(0x171B23);
        p.card = Color(0x1C2029);
        p.cardAlt = Color(0x181C24);
        p.border = Color(0x2B3140);
        p.divider = Color(0x252B37);
        p.text = Color(0xF1F4FA);
        p.muted = Color(0xA3ABBB);
        p.subtle = Color(0x7E8798);
        p.hover = Color(0x242B39);
        p.control = Color(0x242A35);
        p.controlHover = Color(0x2C3342);
        p.track = Color(0x323A4B);
        p.switchOff = Color(0x404A5D);
        p.white = Color(0xFFFFFF);
        p.danger = Color(0xEF7A7A);
        p.dangerSoft = Color(0x3B2228);
        p.success = Color(0x4CCB8C);
        p.shadow = Color(0x000000, 150);
    }
    return p;
}

bool IsSystemDarkTheme()
{
    DWORD value = 1;
    DWORD size = sizeof(value);
    const LSTATUS result = RegGetValueW(
        HKEY_CURRENT_USER,
        L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
        L"AppsUseLightTheme",
        RRF_RT_REG_DWORD,
        nullptr,
        &value,
        &size);
    return result == ERROR_SUCCESS && value == 0;
}

bool ResolveDarkTheme(ThemeMode mode)
{
    if (mode == ThemeMode::Dark)
        return true;
    if (mode == ThemeMode::Light)
        return false;
    return IsSystemDarkTheme();
}

app::Rgba AccentColor(const AppSettings& settings)
{
    return app::Rgb(settings.accentRgb & 0xFFFFFFu);
}

float Luminance(app::Rgba color)
{
    return (0.2126f * static_cast<float>(color.r) +
        0.7152f * static_cast<float>(color.g) +
        0.0722f * static_cast<float>(color.b)) / 255.0f;
}

app::Rgba ContrastText(app::Rgba background)
{
    return Luminance(background) > 0.62f
        ? app::Rgb(0x111827)
        : app::Rgb(0xFFFFFF);
}

app::Rgba AccentInk(app::Rgba accent, const Palette& palette, bool dark)
{
    (void)palette;
    (void)dark;
    // Accent fills use ContrastText; accent-as-text on a light card needs a
    // little extra depth for yellow/orange accents.
    if (Luminance(accent) > 0.58f)
        return app::Mix(accent, app::Rgb(0x1B2333), 0.45f);
    return accent;
}
