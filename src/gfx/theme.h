#pragma once

#include "core/base.h"
#include "core/settings.h"

struct Palette
{
    app::Rgba window;
    app::Rgba sidebar;
    app::Rgba card;
    app::Rgba cardAlt;
    app::Rgba border;
    app::Rgba divider;
    app::Rgba text;
    app::Rgba muted;
    app::Rgba subtle;
    app::Rgba hover;
    app::Rgba control;
    app::Rgba controlHover;
    app::Rgba track;
    app::Rgba switchOff;
    app::Rgba white;
    app::Rgba danger;
    app::Rgba dangerSoft;
    app::Rgba success;
    app::Rgba shadow;
};

Palette MakePalette(bool dark);
bool IsSystemDarkTheme();
bool ResolveDarkTheme(ThemeMode mode);
app::Rgba AccentColor(const AppSettings& settings);
app::Rgba AccentInk(app::Rgba accent, const Palette& palette, bool dark);
app::Rgba ContrastText(app::Rgba background);
float Luminance(app::Rgba color);
