#include "core/settings.h"

#include "core/base.h"

#include <algorithm>
#include <cwchar>
#include <unordered_map>

namespace
{
constexpr wchar_t kRunKey[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
constexpr wchar_t kRunValue[] = L"ZaYuCursorHalo";
constexpr wchar_t kLegacyRunValue[] = L"CursorHalo";

int ClampInt(int value, int minimum, int maximum)
{
    return (std::max)(minimum, (std::min)(maximum, value));
}

std::wstring DecodeIniBytes(const std::vector<uint8_t>& bytes)
{
    if (bytes.size() >= 2 && bytes[0] == 0xFF && bytes[1] == 0xFE)
    {
        const size_t count = (bytes.size() - 2) / 2;
        std::wstring text(count, L'\0');
        for (size_t i = 0; i < count; ++i)
        {
            text[i] = static_cast<wchar_t>(
                bytes[2 + i * 2] | (static_cast<unsigned>(bytes[3 + i * 2]) << 8));
        }
        return text;
    }
    if (bytes.size() >= 2 && bytes[0] == 0xFE && bytes[1] == 0xFF)
    {
        const size_t count = (bytes.size() - 2) / 2;
        std::wstring text(count, L'\0');
        for (size_t i = 0; i < count; ++i)
        {
            text[i] = static_cast<wchar_t>(
                (static_cast<unsigned>(bytes[2 + i * 2]) << 8) | bytes[3 + i * 2]);
        }
        return text;
    }

    size_t offset = 0;
    if (bytes.size() >= 3 && bytes[0] == 0xEF && bytes[1] == 0xBB && bytes[2] == 0xBF)
        offset = 3;
    const int count = static_cast<int>(bytes.size() - offset);
    if (count <= 0)
        return std::wstring();

    const char* data = reinterpret_cast<const char*>(bytes.data() + offset);
    int length = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, data, count, nullptr, 0);
    UINT codePage = CP_UTF8;
    if (length <= 0)
    {
        codePage = CP_ACP;
        length = MultiByteToWideChar(codePage, 0, data, count, nullptr, 0);
    }
    if (length <= 0)
        return std::wstring();
    std::wstring text(static_cast<size_t>(length), L'\0');
    MultiByteToWideChar(codePage, 0, data, count, text.data(), length);
    return text;
}

struct IniFile
{
    std::unordered_map<std::wstring, std::unordered_map<std::wstring, std::wstring>> sections;

    std::wstring Get(const wchar_t* section, const wchar_t* key, const wchar_t* fallback) const
    {
        const auto sectionIt = sections.find(app::Lower(section));
        if (sectionIt == sections.end())
            return fallback;
        const auto valueIt = sectionIt->second.find(app::Lower(key));
        if (valueIt == sectionIt->second.end())
            return fallback;
        return valueIt->second;
    }

    int GetInt(const wchar_t* section, const wchar_t* key, int fallback) const
    {
        const std::wstring value = Get(section, key, L"");
        if (value.empty())
            return fallback;
        wchar_t* end = nullptr;
        const long parsed = wcstol(value.c_str(), &end, 10);
        if (end == value.c_str())
            return fallback;
        return static_cast<int>(parsed);
    }

    bool GetBool(const wchar_t* section, const wchar_t* key, bool fallback) const
    {
        const std::wstring value = app::Lower(app::Trim(Get(section, key, L"")));
        if (value.empty())
            return fallback;
        if (value == L"1" || value == L"true" || value == L"yes" || value == L"on")
            return true;
        if (value == L"0" || value == L"false" || value == L"no" || value == L"off")
            return false;
        return fallback;
    }
};

IniFile ParseIni(const std::wstring& text)
{
    IniFile file;
    std::wstring section;
    size_t start = 0;
    if (!text.empty() && text[0] == 0xFEFF)
        start = 1;
    while (start <= text.size())
    {
        size_t end = text.find_first_of(L"\r\n", start);
        if (end == std::wstring::npos)
            end = text.size();
        const std::wstring line = app::Trim(text.substr(start, end - start));
        if (!line.empty() && line[0] != L';' && line[0] != L'#')
        {
            if (line.front() == L'[' && line.back() == L']')
            {
                section = app::Lower(app::Trim(line.substr(1, line.size() - 2)));
            }
            else
            {
                const size_t equals = line.find(L'=');
                if (equals != std::wstring::npos && !section.empty())
                {
                    const std::wstring key = app::Lower(app::Trim(line.substr(0, equals)));
                    const std::wstring value = app::Trim(line.substr(equals + 1));
                    if (!key.empty())
                        file.sections[section][key] = value;
                }
            }
        }
        if (end == text.size())
            break;
        start = end + 1;
        while (start < text.size() && (text[start] == L'\r' || text[start] == L'\n'))
            ++start;
    }
    return file;
}

std::string EncodeIniUtf8(const std::wstring& text)
{
    std::string bytes("\xEF\xBB\xBF", 3);
    bytes += app::WideToUtf8(text);
    return bytes;
}

void AppendInt(std::wstring& out, const wchar_t* key, int value)
{
    out += key;
    out += L"=";
    out += std::to_wstring(value);
    out += L"\r\n";
}

void AppendBool(std::wstring& out, const wchar_t* key, bool value)
{
    out += key;
    out += value ? L"=1\r\n" : L"=0\r\n";
}

void AppendString(std::wstring& out, const wchar_t* key, const std::wstring& value)
{
    out += key;
    out += L"=";
    out += value;
    out += L"\r\n";
}

void AppendColorAuto(std::wstring& out, const wchar_t* key, bool automatic, unsigned rgb)
{
    out += key;
    out += L"=";
    out += automatic ? L"auto" : app::RgbToHex(rgb);
    out += L"\r\n";
}

std::wstring BuildIni(const AppSettings& s)
{
    std::wstring out;
    out += L"[general]\r\n";
    AppendBool(out, L"enabled", s.enabled);
    AppendBool(out, L"start_with_windows", s.startWithWindows);
    AppendString(out, L"hotkey", FormatHotkey(s.hotkey));
    AppendString(out, L"theme", FormatThemeMode(s.theme));
    AppendBool(out, L"show_keys", s.showKeys);
    AppendBool(out, L"first_run", s.firstRun);
    out += L"\r\n[highlight]\r\n";
    AppendInt(out, L"radius", s.radiusDip);
    AppendInt(out, L"opacity", s.opacityPercent);
    AppendString(out, L"color", app::RgbToHex(s.accentRgb));
    AppendString(out, L"style", FormatHaloStyle(s.haloStyle));
    out += L"\r\n[keys]\r\n";
    AppendString(out, L"skin", FormatKeySkin(s.keySkin));
    AppendString(out, L"position", FormatKeyPosition(s.keyPosition));
    AppendInt(out, L"delay_ms", s.keyDelayMs);
    AppendBool(out, L"show_letter_keys", s.showLetterKeys);
    AppendBool(out, L"stack", s.keyStack);
    AppendInt(out, L"stack_delay_ms", s.keyStackDelayMs);
    AppendInt(out, L"scale_percent", s.keyScalePercent);
    AppendInt(out, L"opacity_percent", s.keyOpacityPercent);
    AppendColorAuto(out, L"style_color", s.keyStyleAuto, s.keyStyleRgb);
    AppendColorAuto(out, L"text_color", s.keyTextAuto, s.keyTextRgb);
    AppendInt(out, L"custom_x", s.keyCustomX);
    AppendInt(out, L"custom_y", s.keyCustomY);
    AppendBool(out, L"custom_set", s.keyCustomSet);
    out += L"\r\n[effects]\r\n";
    AppendBool(out, L"click_ripple", s.clickRippleEnabled);
    AppendBool(out, L"click_sound", s.clickSoundEnabled);
    AppendString(out, L"left_color", app::RgbToHex(s.clickLeftRgb));
    AppendString(out, L"right_color", app::RgbToHex(s.clickRightRgb));
    AppendInt(out, L"volume", s.clickVolumePercent);
    AppendString(out, L"sound_preset", FormatClickSoundPreset(s.clickSoundPreset));
    AppendString(out, L"sound_file", s.clickSoundFile);
    out += L"\r\n[timer]\r\n";
    AppendBool(out, L"enabled", s.timerEnabled);
    AppendBool(out, L"auto_start", s.timerAutoStart);
    AppendBool(out, L"show_hours", s.timerShowHours);
    AppendBool(out, L"reset_on_stop", s.timerResetOnStop);
    AppendString(out, L"mode", FormatTimerMode(s.timerMode));
    AppendInt(out, L"countdown_minutes", s.timerCountdownMinutes);
    AppendInt(out, L"x", s.timerX);
    AppendInt(out, L"y", s.timerY);
    AppendBool(out, L"has_position", s.timerHasPosition);
    out += L"\r\n[trail]\r\n";
    AppendBool(out, L"enabled", s.trailEnabled);
    AppendInt(out, L"length_percent", s.trailLengthPercent);
    AppendInt(out, L"lifetime_ms", s.trailLifetimeMs);
    AppendInt(out, L"smoothness", s.trailSmoothness);
    AppendInt(out, L"width_percent", s.trailWidthPercent);
    AppendInt(out, L"opacity_percent", s.trailOpacityPercent);
    AppendInt(out, L"glow_percent", s.trailGlowPercent);
    AppendBool(out, L"color_auto", s.trailColorAuto);
    AppendString(out, L"color", app::RgbToHex(s.trailColorRgb));
    out += L"\r\n";
    return out;
}

std::wstring GetRunCommand()
{
    const std::wstring exe = app::GetExecutablePath();
    if (exe.empty())
        return std::wstring();
    return L"\"" + exe + L"\"";
}
} // namespace

AppSettings DefaultSettings()
{
    return AppSettings();
}

HaloStyle ParseHaloStyle(const std::wstring& text)
{
    if (app::EqualsNoCase(text, L"double"))
        return HaloStyle::Double;
    if (app::EqualsNoCase(text, L"crosshair"))
        return HaloStyle::Crosshair;
    if (app::EqualsNoCase(text, L"dot"))
        return HaloStyle::Dot;
    return HaloStyle::Ring;
}

std::wstring FormatHaloStyle(HaloStyle style)
{
    switch (style)
    {
    case HaloStyle::Double: return L"double";
    case HaloStyle::Crosshair: return L"crosshair";
    case HaloStyle::Dot: return L"dot";
    default: return L"ring";
    }
}

KeySkin ParseKeySkin(const std::wstring& text)
{
    if (app::EqualsNoCase(text, L"minimal") || app::EqualsNoCase(text, L"neon") ||
        app::EqualsNoCase(text, L"paper") || app::EqualsNoCase(text, L"terminal"))
    {
        return KeySkin::Minimal;
    }
    if (app::EqualsNoCase(text, L"mechanical"))
        return KeySkin::Mechanical;
    if (app::EqualsNoCase(text, L"win98"))
        return KeySkin::Win98;
    return KeySkin::Classic;
}

std::wstring FormatKeySkin(KeySkin skin)
{
    switch (skin)
    {
    case KeySkin::Minimal: return L"minimal";
    case KeySkin::Mechanical: return L"mechanical";
    case KeySkin::Win98: return L"win98";
    default: return L"classic";
    }
}

KeyPosition ParseKeyPosition(const std::wstring& text)
{
    if (app::EqualsNoCase(text, L"top") || app::EqualsNoCase(text, L"top_center"))
        return KeyPosition::Top;
    if (app::EqualsNoCase(text, L"cursor") || app::EqualsNoCase(text, L"follow_cursor"))
        return KeyPosition::FollowCursor;
    if (app::EqualsNoCase(text, L"custom"))
        return KeyPosition::Custom;
    return KeyPosition::Bottom;
}

std::wstring FormatKeyPosition(KeyPosition position)
{
    switch (position)
    {
    case KeyPosition::Top: return L"top";
    case KeyPosition::FollowCursor: return L"cursor";
    case KeyPosition::Custom: return L"custom";
    default: return L"bottom";
    }
}

ClickSoundPreset ParseClickSoundPreset(const std::wstring& text)
{
    if (app::EqualsNoCase(text, L"soft"))
        return ClickSoundPreset::Soft;
    if (app::EqualsNoCase(text, L"crisp"))
        return ClickSoundPreset::Crisp;
    if (app::EqualsNoCase(text, L"wood"))
        return ClickSoundPreset::Wood;
    if (app::EqualsNoCase(text, L"synth"))
        return ClickSoundPreset::Synth;
    if (app::EqualsNoCase(text, L"custom"))
        return ClickSoundPreset::Custom;
    return ClickSoundPreset::Default;
}

std::wstring FormatClickSoundPreset(ClickSoundPreset preset)
{
    switch (preset)
    {
    case ClickSoundPreset::Soft: return L"soft";
    case ClickSoundPreset::Crisp: return L"crisp";
    case ClickSoundPreset::Wood: return L"wood";
    case ClickSoundPreset::Synth: return L"synth";
    case ClickSoundPreset::Custom: return L"custom";
    default: return L"default";
    }
}

TimerMode ParseTimerMode(const std::wstring& text)
{
    return app::EqualsNoCase(text, L"down") ? TimerMode::CountDown : TimerMode::CountUp;
}

std::wstring FormatTimerMode(TimerMode mode)
{
    return mode == TimerMode::CountDown ? L"down" : L"up";
}

ThemeMode ParseThemeMode(const std::wstring& text)
{
    if (app::EqualsNoCase(text, L"dark"))
        return ThemeMode::Dark;
    if (app::EqualsNoCase(text, L"light"))
        return ThemeMode::Light;
    return ThemeMode::System;
}

std::wstring FormatThemeMode(ThemeMode mode)
{
    switch (mode)
    {
    case ThemeMode::Dark: return L"dark";
    case ThemeMode::Light: return L"light";
    default: return L"system";
    }
}

int ClampKeyDelay(int value)
{
    return ClampInt(value, 0, 2000);
}

int ClampCountdownMinutes(int value)
{
    return ClampInt(value, 1, 99);
}

AppSettings LoadSettings(const std::wstring& path)
{
    AppSettings settings = DefaultSettings();
    std::vector<uint8_t> bytes;
    if (!app::ReadFileBytes(path, bytes, 4 * 1024 * 1024) &&
        app::EqualsNoCase(path, app::GetConfigPath()))
    {
        app::ReadFileBytes(app::GetLegacyConfigPath(), bytes, 4 * 1024 * 1024);
    }
    if (bytes.empty())
        return settings;

    const IniFile ini = ParseIni(DecodeIniBytes(bytes));
    settings.enabled = ini.GetBool(L"general", L"enabled", settings.enabled);
    settings.startWithWindows = ini.GetBool(L"general", L"start_with_windows", settings.startWithWindows);
    HotkeyBinding hotkey;
    if (ParseHotkey(ini.Get(L"general", L"hotkey", L"Ctrl+Alt+H"), hotkey))
        settings.hotkey = hotkey;
    else
        settings.hotkey = DefaultHotkey();
    settings.theme = ParseThemeMode(ini.Get(L"general", L"theme", L"system"));
    settings.showKeys = ini.GetBool(L"general", L"show_keys", settings.showKeys);
    settings.firstRun = ini.GetBool(L"general", L"first_run", settings.firstRun);

    settings.radiusDip = ClampInt(ini.GetInt(L"highlight", L"radius", settings.radiusDip), 20, 80);
    settings.opacityPercent = ClampInt(ini.GetInt(L"highlight", L"opacity", settings.opacityPercent), 30, 100);
    settings.accentRgb = app::HexToRgb(ini.Get(L"highlight", L"color", L"5B8DFF"), settings.accentRgb) & 0xFFFFFFu;
    settings.haloStyle = ParseHaloStyle(ini.Get(L"highlight", L"style", L"ring"));

    settings.keySkin = ParseKeySkin(ini.Get(L"keys", L"skin", L"classic"));
    settings.keyPosition = ParseKeyPosition(ini.Get(L"keys", L"position", L"bottom"));
    settings.keyDelayMs = ClampKeyDelay(ini.GetInt(L"keys", L"delay_ms", settings.keyDelayMs));
    settings.showLetterKeys = ini.GetBool(L"keys", L"show_letter_keys", settings.showLetterKeys);
    settings.keyStack = ini.GetBool(L"keys", L"stack", settings.keyStack);
    settings.keyStackDelayMs = ClampInt(ini.GetInt(L"keys", L"stack_delay_ms", settings.keyStackDelayMs), 0, 3000);
    settings.keyScalePercent = ClampInt(ini.GetInt(L"keys", L"scale_percent", settings.keyScalePercent), 70, 150);
    settings.keyOpacityPercent = ClampInt(ini.GetInt(L"keys", L"opacity_percent", settings.keyOpacityPercent), 20, 100);
    const std::wstring styleColor = ini.Get(L"keys", L"style_color", L"auto");
    if (app::EqualsNoCase(styleColor, L"auto"))
    {
        settings.keyStyleAuto = true;
    }
    else
    {
        settings.keyStyleAuto = false;
        settings.keyStyleRgb = app::HexToRgb(styleColor, 0xFFFFFF) & 0xFFFFFFu;
    }
    const std::wstring textColor = ini.Get(L"keys", L"text_color", L"auto");
    if (app::EqualsNoCase(textColor, L"auto"))
    {
        settings.keyTextAuto = true;
    }
    else
    {
        settings.keyTextAuto = false;
        settings.keyTextRgb = app::HexToRgb(textColor, 0xFFFFFF) & 0xFFFFFFu;
    }
    settings.keyCustomX = ini.GetInt(L"keys", L"custom_x", 0);
    settings.keyCustomY = ini.GetInt(L"keys", L"custom_y", 0);
    settings.keyCustomSet = ini.GetBool(L"keys", L"custom_set", false);
    if (settings.keyPosition == KeyPosition::Custom && !settings.keyCustomSet)
        settings.keyPosition = KeyPosition::Bottom;

    settings.clickRippleEnabled = ini.GetBool(L"effects", L"click_ripple", settings.clickRippleEnabled);
    settings.clickSoundEnabled = ini.GetBool(L"effects", L"click_sound", settings.clickSoundEnabled);
    settings.clickVolumePercent = ClampInt(ini.GetInt(L"effects", L"volume", settings.clickVolumePercent), 0, 100);
    settings.clickLeftRgb = app::HexToRgb(ini.Get(L"effects", L"left_color", L"5B8DFF"), settings.clickLeftRgb) & 0xFFFFFFu;
    settings.clickRightRgb = app::HexToRgb(ini.Get(L"effects", L"right_color", L"FF6B6B"), settings.clickRightRgb) & 0xFFFFFFu;
    settings.clickSoundPreset = ParseClickSoundPreset(ini.Get(L"effects", L"sound_preset", L"default"));
    settings.clickSoundFile = ini.Get(L"effects", L"sound_file", L"");

    settings.timerEnabled = ini.GetBool(L"timer", L"enabled", settings.timerEnabled);
    settings.timerAutoStart = ini.GetBool(L"timer", L"auto_start", settings.timerAutoStart);
    settings.timerShowHours = ini.GetBool(L"timer", L"show_hours", settings.timerShowHours);
    settings.timerResetOnStop = ini.GetBool(L"timer", L"reset_on_stop", settings.timerResetOnStop);
    settings.timerMode = ParseTimerMode(ini.Get(L"timer", L"mode", L"up"));
    settings.timerCountdownMinutes = ClampCountdownMinutes(ini.GetInt(L"timer", L"countdown_minutes", settings.timerCountdownMinutes));
    settings.timerX = ini.GetInt(L"timer", L"x", settings.timerX);
    settings.timerY = ini.GetInt(L"timer", L"y", settings.timerY);
    settings.timerHasPosition = ini.GetBool(L"timer", L"has_position", settings.timerHasPosition);

    settings.trailEnabled = ini.GetBool(L"trail", L"enabled", settings.trailEnabled);
    settings.trailLengthPercent = ClampInt(ini.GetInt(L"trail", L"length_percent", settings.trailLengthPercent), 50, 200);
    settings.trailLifetimeMs = ClampInt(ini.GetInt(L"trail", L"lifetime_ms", settings.trailLifetimeMs), 100, 1200);
    settings.trailSmoothness = ClampInt(ini.GetInt(L"trail", L"smoothness", settings.trailSmoothness), 0, 100);
    settings.trailWidthPercent = ClampInt(ini.GetInt(L"trail", L"width_percent", settings.trailWidthPercent), 50, 200);
    settings.trailOpacityPercent = ClampInt(ini.GetInt(L"trail", L"opacity_percent", settings.trailOpacityPercent), 10, 100);
    settings.trailGlowPercent = ClampInt(ini.GetInt(L"trail", L"glow_percent", settings.trailGlowPercent), 0, 100);
    settings.trailColorAuto = ini.GetBool(L"trail", L"color_auto", settings.trailColorAuto);
    settings.trailColorRgb = app::HexToRgb(ini.Get(L"trail", L"color", L"5B8DFF"), settings.trailColorRgb) & 0xFFFFFFu;

    if (settings.keySkin != KeySkin::Minimal)
    {
        // style_color historically applied to the minimal skin only; keep the
        // value in the file for a lossless round trip but it will not alter the
        // other skins.
    }
    return settings;
}

bool SaveSettings(const std::wstring& path, const AppSettings& settings)
{
    const std::string bytes = EncodeIniUtf8(BuildIni(settings));
    return app::WriteFileBytesAtomic(path, bytes.data(), bytes.size());
}

bool ApplyAutoStart(bool enabled)
{
    HKEY key = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, kRunKey, 0, nullptr, 0, KEY_SET_VALUE | KEY_QUERY_VALUE, nullptr, &key, nullptr) != ERROR_SUCCESS)
        return false;

    LONG result = ERROR_SUCCESS;
    if (enabled)
    {
        const std::wstring command = GetRunCommand();
        if (command.empty())
        {
            result = ERROR_FILE_NOT_FOUND;
        }
        else
        {
            result = RegSetValueExW(
                key,
                kRunValue,
                0,
                REG_SZ,
                reinterpret_cast<const BYTE*>(command.c_str()),
                static_cast<DWORD>((command.size() + 1) * sizeof(wchar_t)));
        }
    }
    else
    {
        result = RegDeleteValueW(key, kRunValue);
        if (result == ERROR_FILE_NOT_FOUND)
            result = ERROR_SUCCESS;
    }
    RegDeleteValueW(key, kLegacyRunValue);
    RegCloseKey(key);
    return result == ERROR_SUCCESS;
}

bool AutoStartEntryExists()
{
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kRunKey, 0, KEY_QUERY_VALUE, &key) != ERROR_SUCCESS)
        return false;
    const LONG result = RegQueryValueExW(key, kRunValue, nullptr, nullptr, nullptr, nullptr);
    RegCloseKey(key);
    return result == ERROR_SUCCESS;
}
