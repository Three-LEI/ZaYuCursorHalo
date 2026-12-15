#include "core/keys.h"

#include "core/base.h"

#include <algorithm>
#include <cwchar>
#include <cwctype>

namespace
{
bool ParseKey(const std::wstring& token, UINT& vk)
{
    if (token.size() == 1)
    {
        const wchar_t character = static_cast<wchar_t>(towupper(token[0]));
        if ((character >= L'A' && character <= L'Z') || (character >= L'0' && character <= L'9'))
        {
            vk = static_cast<UINT>(character);
            return true;
        }
    }

    if ((token[0] == L'F' || token[0] == L'f') && token.size() >= 2 && token.size() <= 3)
    {
        wchar_t* end = nullptr;
        const long number = wcstol(token.c_str() + 1, &end, 10);
        if (end != token.c_str() + 1 && *end == L'\0' && number >= 1 && number <= 24)
        {
            vk = VK_F1 + static_cast<UINT>(number - 1);
            return true;
        }
    }

    struct Alias
    {
        const wchar_t* name;
        UINT vk;
    };
    static const Alias aliases[] = {
        {L"space", VK_SPACE},
        {L"spacebar", VK_SPACE},
        {L"tab", VK_TAB},
        {L"enter", VK_RETURN},
        {L"return", VK_RETURN},
        {L"backspace", VK_BACK},
        {L"left", VK_LEFT},
        {L"right", VK_RIGHT},
        {L"up", VK_UP},
        {L"down", VK_DOWN},
        {L"home", VK_HOME},
        {L"end", VK_END},
        {L"pgup", VK_PRIOR},
        {L"pageup", VK_PRIOR},
        {L"pgdn", VK_NEXT},
        {L"pagedown", VK_NEXT},
        {L"insert", VK_INSERT},
        {L"ins", VK_INSERT},
        {L"delete", VK_DELETE},
        {L"del", VK_DELETE},
    };
    for (const Alias& alias : aliases)
    {
        if (app::EqualsNoCase(token, alias.name))
        {
            vk = alias.vk;
            return true;
        }
    }
    return false;
}
} // namespace

HotkeyBinding DefaultHotkey()
{
    return HotkeyBinding{MOD_CONTROL | MOD_ALT, 'H'};
}

UINT CanonicalModifier(UINT vk)
{
    switch (vk)
    {
    case VK_CONTROL:
    case VK_LCONTROL:
    case VK_RCONTROL:
        return VK_CONTROL;
    case VK_SHIFT:
    case VK_LSHIFT:
    case VK_RSHIFT:
        return VK_SHIFT;
    case VK_MENU:
    case VK_LMENU:
    case VK_RMENU:
        return VK_MENU;
    case VK_LWIN:
    case VK_RWIN:
        return VK_LWIN;
    default:
        return 0;
    }
}

bool IsModifierVk(UINT vk)
{
    return CanonicalModifier(vk) != 0;
}

bool IsCanonicalModifier(UINT canonicalVk)
{
    return canonicalVk == VK_CONTROL || canonicalVk == VK_SHIFT ||
        canonicalVk == VK_MENU || canonicalVk == VK_LWIN;
}

int ModifierRank(UINT canonicalVk)
{
    switch (canonicalVk)
    {
    case VK_CONTROL: return 0;
    case VK_SHIFT: return 1;
    case VK_MENU: return 2;
    case VK_LWIN: return 3;
    default: return 4;
    }
}

bool IsCharacterKey(UINT vk)
{
    if ((vk >= 'A' && vk <= 'Z') || (vk >= '0' && vk <= '9'))
        return true;
    if (vk >= VK_NUMPAD0 && vk <= VK_NUMPAD9)
        return true;
    switch (vk)
    {
    case VK_SPACE:
    case VK_OEM_1:
    case VK_OEM_PLUS:
    case VK_OEM_COMMA:
    case VK_OEM_MINUS:
    case VK_OEM_PERIOD:
    case VK_OEM_2:
    case VK_OEM_3:
    case VK_OEM_4:
    case VK_OEM_5:
    case VK_OEM_6:
    case VK_OEM_7:
    case VK_OEM_8:
    case VK_OEM_102:
    case VK_ADD:
    case VK_SUBTRACT:
    case VK_MULTIPLY:
    case VK_DIVIDE:
    case VK_DECIMAL:
        return true;
    default:
        return false;
    }
}

std::wstring LabelForVk(UINT vk)
{
    const UINT canonicalModifier = CanonicalModifier(vk);
    if (canonicalModifier != 0)
        vk = canonicalModifier;

    if (vk >= 'A' && vk <= 'Z')
        return std::wstring(1, static_cast<wchar_t>(vk));
    if (vk >= '0' && vk <= '9')
        return std::wstring(1, static_cast<wchar_t>(vk));
    if (vk >= VK_F1 && vk <= VK_F24)
        return L"F" + std::to_wstring(vk - VK_F1 + 1);
    if (vk >= VK_NUMPAD0 && vk <= VK_NUMPAD9)
        return L"Num" + std::to_wstring(vk - VK_NUMPAD0);

    switch (vk)
    {
    case VK_CONTROL: return L"Ctrl";
    case VK_SHIFT: return L"Shift";
    case VK_MENU: return L"Alt";
    case VK_LWIN: return L"Win";
    case VK_LEFT: return L"\u2190";
    case VK_RIGHT: return L"\u2192";
    case VK_UP: return L"\u2191";
    case VK_DOWN: return L"\u2193";
    case VK_SPACE: return L"Space";
    case VK_RETURN: return L"Enter";
    case VK_ESCAPE: return L"Esc";
    case VK_TAB: return L"Tab";
    case VK_BACK: return L"Backspace";
    case VK_DELETE: return L"Del";
    case VK_INSERT: return L"Ins";
    case VK_HOME: return L"Home";
    case VK_END: return L"End";
    case VK_PRIOR: return L"PgUp";
    case VK_NEXT: return L"PgDn";
    case VK_CAPITAL: return L"Caps";
    case VK_NUMLOCK: return L"Num";
    case VK_SCROLL: return L"Scroll";
    case VK_SNAPSHOT: return L"PrtSc";
    case VK_PAUSE: return L"Pause";
    case VK_APPS: return L"Menu";
    case VK_ADD: return L"+";
    case VK_SUBTRACT: return L"-";
    case VK_MULTIPLY: return L"*";
    case VK_DIVIDE: return L"/";
    case VK_DECIMAL: return L".";
    case VK_OEM_1: return L";";
    case VK_OEM_PLUS: return L"=";
    case VK_OEM_COMMA: return L",";
    case VK_OEM_MINUS: return L"-";
    case VK_OEM_PERIOD: return L".";
    case VK_OEM_2: return L"/";
    case VK_OEM_3: return L"`";
    case VK_OEM_4: return L"[";
    case VK_OEM_5: return L"\\";
    case VK_OEM_6: return L"]";
    case VK_OEM_7: return L"'";
    default:
        break;
    }

    const UINT scancode = MapVirtualKeyW(vk, MAPVK_VK_TO_VSC);
    if (scancode != 0)
    {
        wchar_t name[64] = {};
        if (GetKeyNameTextW(static_cast<LONG>(scancode << 16), name, _countof(name)) > 0)
            return name;
    }
    return L"Key";
}

bool IsSupportedHotkeyKey(UINT vk)
{
    if ((vk >= 'A' && vk <= 'Z') || (vk >= '0' && vk <= '9'))
        return true;
    if (vk >= VK_F1 && vk <= VK_F24)
        return vk != VK_F12;
    switch (vk)
    {
    case VK_SPACE:
    case VK_RETURN:
    case VK_BACK:
    case VK_LEFT:
    case VK_RIGHT:
    case VK_UP:
    case VK_DOWN:
    case VK_HOME:
    case VK_END:
    case VK_PRIOR:
    case VK_NEXT:
    case VK_INSERT:
    case VK_DELETE:
        return true;
    default:
        return false;
    }
}

bool IsValidHotkey(const HotkeyBinding& binding)
{
    return binding.modifiers != 0 && IsSupportedHotkeyKey(binding.vk);
}

std::wstring FormatHotkey(const HotkeyBinding& binding)
{
    std::wstring text;
    const auto append = [&text](const wchar_t* part) {
        if (!text.empty())
            text += L"+";
        text += part;
    };
    if ((binding.modifiers & MOD_CONTROL) != 0)
        append(L"Ctrl");
    if ((binding.modifiers & MOD_ALT) != 0)
        append(L"Alt");
    if ((binding.modifiers & MOD_SHIFT) != 0)
        append(L"Shift");
    if ((binding.modifiers & MOD_WIN) != 0)
        append(L"Win");
    const std::wstring key = LabelForVk(binding.vk);
    if (!key.empty())
    {
        if (!text.empty())
            text += L"+";
        text += key;
    }
    return text;
}

bool ParseHotkey(const std::wstring& text, HotkeyBinding& binding)
{
    HotkeyBinding parsed;
    parsed.modifiers = 0;
    parsed.vk = 0;

    size_t start = 0;
    bool haveKey = false;
    while (start <= text.size())
    {
        size_t end = text.find(L'+', start);
        if (end == std::wstring::npos)
            end = text.size();
        const std::wstring token = app::Trim(text.substr(start, end - start));
        if (!token.empty())
        {
            if (app::EqualsNoCase(token, L"ctrl") || app::EqualsNoCase(token, L"control"))
            {
                parsed.modifiers |= MOD_CONTROL;
            }
            else if (app::EqualsNoCase(token, L"alt"))
            {
                parsed.modifiers |= MOD_ALT;
            }
            else if (app::EqualsNoCase(token, L"shift"))
            {
                parsed.modifiers |= MOD_SHIFT;
            }
            else if (app::EqualsNoCase(token, L"win") || app::EqualsNoCase(token, L"windows"))
            {
                parsed.modifiers |= MOD_WIN;
            }
            else
            {
                if (haveKey || !ParseKey(token, parsed.vk))
                    return false;
                haveKey = true;
            }
        }
        if (end == text.size())
            break;
        start = end + 1;
    }

    if (!haveKey || !IsValidHotkey(parsed))
        return false;
    binding = parsed;
    return true;
}
