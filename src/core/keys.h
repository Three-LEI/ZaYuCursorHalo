#pragma once

#include <windows.h>

#include <string>

struct HotkeyBinding
{
    UINT modifiers = MOD_CONTROL | MOD_ALT;
    UINT vk = 'H';
};

HotkeyBinding DefaultHotkey();

// Raw virtual-key helpers. Left/right modifier keys are normalised to the
// generic VK_CONTROL / VK_SHIFT / VK_MENU / VK_LWIN codes for display and
// matching.
bool IsModifierVk(UINT vk);
UINT CanonicalModifier(UINT vk);
bool IsCanonicalModifier(UINT canonicalVk);
int ModifierRank(UINT canonicalVk);
bool IsCharacterKey(UINT canonicalVk);
std::wstring LabelForVk(UINT vk);

bool IsSupportedHotkeyKey(UINT vk);
bool IsValidHotkey(const HotkeyBinding& binding);
std::wstring FormatHotkey(const HotkeyBinding& binding);
bool ParseHotkey(const std::wstring& text, HotkeyBinding& binding);
