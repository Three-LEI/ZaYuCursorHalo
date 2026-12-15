#include "core/key_display_core.h"

#include "core/keys.h"

#include <algorithm>

namespace
{
uint32_t ModifierBitFor(UINT canonicalVk)
{
    switch (canonicalVk)
    {
    case VK_CONTROL: return 1u;
    case VK_SHIFT: return 2u;
    case VK_MENU: return 4u;
    case VK_LWIN: return 8u;
    default: return 0u;
    }
}
} // namespace

void KeyDisplayCore::Configure(const KeyDisplayConfig& config)
{
    config_ = config;
    if (!config_.stack && rows_.size() > 1)
        rows_.erase(rows_.begin(), rows_.end() - 1);
}

void KeyDisplayCore::Reset()
{
    pressed_.clear();
    rows_.clear();
    suppressModifierOnly_ = false;
    suppressedModifierMask_ = 0;
}

uint32_t KeyDisplayCore::RowDelay() const
{
    return config_.stack ? config_.stackDelayMs : config_.delayMs;
}

bool KeyDisplayCore::IsPressed(UINT vk) const
{
    return std::find(pressed_.begin(), pressed_.end(), vk) != pressed_.end();
}

bool KeyDisplayCore::AnyModifierHeld() const
{
    for (UINT vk : pressed_)
    {
        if (CanonicalModifier(vk) != 0)
            return true;
    }
    return false;
}

bool KeyDisplayCore::AnyActiveChordRow() const
{
    for (const KeyDisplayRow& row : rows_)
    {
        if (row.active && row.trigger != 0)
            return true;
    }
    return false;
}

uint32_t KeyDisplayCore::CurrentModifierMask() const
{
    uint32_t mask = 0;
    for (UINT vk : pressed_)
    {
        const UINT canonical = CanonicalModifier(vk);
        if (canonical != 0)
            mask |= ModifierBitFor(canonical);
    }
    return mask;
}

void KeyDisplayCore::RefreshModifierSuppression()
{
    if (!suppressModifierOnly_)
    {
        suppressedModifierMask_ = 0;
        return;
    }
    if ((CurrentModifierMask() & suppressedModifierMask_) == 0)
    {
        suppressModifierOnly_ = false;
        suppressedModifierMask_ = 0;
    }
}

bool KeyDisplayCore::HasActiveRows() const
{
    for (const KeyDisplayRow& row : rows_)
    {
        if (row.active)
            return true;
    }
    return false;
}

bool KeyDisplayCore::NeedsFrame(uint64_t now) const
{
    for (const KeyDisplayRow& row : rows_)
    {
        if (row.active)
        {
            if (row.bornAt + kEnterMs > now)
                return true;
        }
        else if (row.expireAt == 0 || row.expireAt + kFadeMs > now)
        {
            return true;
        }
    }
    return false;
}

std::vector<UINT> KeyDisplayCore::HeldModifiers() const
{
    std::vector<UINT> modifiers;
    for (UINT vk : pressed_)
    {
        const UINT canonical = CanonicalModifier(vk);
        if (canonical == 0)
            continue;
        if (std::find(modifiers.begin(), modifiers.end(), canonical) == modifiers.end())
            modifiers.push_back(canonical);
    }
    std::sort(modifiers.begin(), modifiers.end(), [](UINT a, UINT b) {
        return ModifierRank(a) < ModifierRank(b);
    });
    return modifiers;
}

std::vector<std::wstring> KeyDisplayCore::ModifierLabels() const
{
    std::vector<std::wstring> labels;
    for (UINT modifier : HeldModifiers())
        labels.push_back(LabelForVk(modifier));
    return labels;
}

std::vector<std::wstring> KeyDisplayCore::ChordLabels(UINT trigger) const
{
    std::vector<std::wstring> labels = ModifierLabels();
    const std::wstring triggerLabel = LabelForVk(trigger);
    if (triggerLabel.empty())
        return {};
    labels.push_back(triggerLabel);
    return labels;
}

bool KeyDisplayCore::TrimRows()
{
    bool changed = false;
    if (config_.stack)
    {
        while (rows_.size() > kMaxRows)
        {
            rows_.erase(rows_.begin());
            changed = true;
        }
    }
    else if (rows_.size() > 1)
    {
        rows_.erase(rows_.begin(), rows_.end() - 1);
        changed = true;
    }
    return changed;
}

bool KeyDisplayCore::CreateModifierOnlyRow(uint64_t now)
{
    KeyDisplayRow row;
    row.id = nextId_++;
    row.labels = ModifierLabels();
    if (row.labels.empty())
        return false;
    row.bornAt = now;
    row.expireAt = 0;
    row.trigger = 0;
    row.active = true;
    rows_.push_back(std::move(row));
    TrimRows();
    return true;
}

bool KeyDisplayCore::KeyDown(UINT vk, uint64_t now)
{
    if (vk == 0 || vk == 0xFF)
        return false;
    if (vk == VK_PROCESSKEY || vk == VK_PACKET)
        return ImeEnd(now);
    if (IsPressed(vk))
        return false;

    // A filtered plain character is not tracked at all. Tracking it without a
    // visible row would leave no poll target to reconcile it, and a swallowed
    // key-up (IME, hook loss) could then poison later presses of that key.
    if (CanonicalModifier(vk) == 0 && !config_.showLetterKeys && IsCharacterKey(vk))
    {
        bool anyModifier = false;
        for (UINT pressed : pressed_)
        {
            if (CanonicalModifier(pressed) != 0)
            {
                anyModifier = true;
                break;
            }
        }
        if (!anyModifier)
            return false;
    }

    pressed_.push_back(vk);
    const UINT canonicalModifier = CanonicalModifier(vk);
    if (canonicalModifier != 0)
    {
        if (!rows_.empty())
        {
            KeyDisplayRow& latest = rows_.back();
            if (latest.active && latest.trigger == 0)
            {
                const std::vector<std::wstring> labels = ModifierLabels();
                if (labels != latest.labels)
                {
                    latest.labels = labels;
                    latest.bornAt = now;
                    return true;
                }
                return false;
            }
        }

        // Only modifiers that belonged to the lingering chord are suppressed.
        // A fresh modifier pressed after those were released is new input (a
        // user who released Ctrl and pressed it again expects to see it).
        RefreshModifierSuppression();
        if (suppressModifierOnly_)
            return false;
        if (config_.stack)
            return CreateModifierOnlyRow(now);
        // A still-held chord keeps priority until its trigger is released.
        // Once only fading rows remain, a fresh modifier is a new gesture and
        // replaces them immediately (no 600-800 ms blind wait).
        if (AnyActiveChordRow())
            return false;
        bool changed = false;
        if (!rows_.empty())
        {
            rows_.clear();
            changed = true;
        }
        if (CreateModifierOnlyRow(now))
            changed = true;
        return changed;
    }

    const std::vector<UINT> modifiers = HeldModifiers();
    std::vector<std::wstring> labels = ChordLabels(vk);
    if (labels.empty())
        return false;

    // Ctrl -> Ctrl+C keeps the same row identity so no transient duplicate
    // "Ctrl" row exists when the trigger is pressed.
    if (!rows_.empty() && rows_.back().active && rows_.back().trigger == 0)
    {
        KeyDisplayRow& row = rows_.back();
        row.labels = labels;
        row.bornAt = now;
        row.trigger = vk;
        row.active = true;
        row.expireAt = 0;
        if (!modifiers.empty())
        {
            suppressModifierOnly_ = true;
            suppressedModifierMask_ = CurrentModifierMask();
        }
        return true;
    }

    if (!config_.stack)
        rows_.clear();

    KeyDisplayRow row;
    row.id = nextId_++;
    row.labels = std::move(labels);
    row.bornAt = now;
    row.expireAt = 0;
    row.trigger = vk;
    row.active = true;
    rows_.push_back(std::move(row));
    TrimRows();
    if (!modifiers.empty())
    {
        suppressModifierOnly_ = true;
        suppressedModifierMask_ = CurrentModifierMask();
    }
    return true;
}

bool KeyDisplayCore::KeyUp(UINT vk, uint64_t now)
{
    const auto it = std::find(pressed_.begin(), pressed_.end(), vk);
    if (it == pressed_.end())
        return false;
    pressed_.erase(it);

    const uint32_t delay = RowDelay();
    bool changed = false;
    const UINT canonicalModifier = CanonicalModifier(vk);

    if (canonicalModifier != 0)
    {
        RefreshModifierSuppression();
        for (KeyDisplayRow& row : rows_)
        {
            if (!row.active || row.trigger != 0)
                continue;
            if (AnyModifierHeld())
            {
                const std::vector<std::wstring> labels = ModifierLabels();
                if (labels != row.labels)
                {
                    row.labels = labels;
                    changed = true;
                }
            }
            else
            {
                row.active = false;
                row.expireAt = now + delay;
                changed = true;
            }
        }
        return changed;
    }

    for (KeyDisplayRow& row : rows_)
    {
        if (row.active && row.trigger == vk)
        {
            row.active = false;
            row.expireAt = now + delay;
            changed = true;
        }
    }
    RefreshModifierSuppression();
    return changed;
}

void KeyDisplayCore::RemoveExpired(uint64_t now)
{
    rows_.erase(
        std::remove_if(rows_.begin(), rows_.end(), [now](const KeyDisplayRow& row) {
            return !row.active && row.expireAt != 0 && now >= row.expireAt + kFadeMs;
        }),
        rows_.end());
}

bool KeyDisplayCore::Tick(uint64_t now)
{
    const size_t before = rows_.size();
    RemoveExpired(now);
    bool changed = rows_.size() != before;

    RefreshModifierSuppression();

    if (AnyModifierHeld() && !suppressModifierOnly_)
    {
        bool activeModifierOnly = false;
        for (const KeyDisplayRow& row : rows_)
        {
            if (row.active && row.trigger == 0)
            {
                activeModifierOnly = true;
                break;
            }
        }
        if (!activeModifierOnly)
        {
            if (config_.stack)
            {
                if (CreateModifierOnlyRow(now))
                    changed = true;
            }
            else if (!AnyActiveChordRow())
            {
                if (!rows_.empty())
                {
                    rows_.clear();
                    changed = true;
                }
                if (CreateModifierOnlyRow(now))
                    changed = true;
            }
        }
    }
    return changed;
}

bool KeyDisplayCore::ImeEnd(uint64_t now)
{
    bool changed = false;
    const uint32_t delay = RowDelay();
    for (KeyDisplayRow& row : rows_)
    {
        if (row.active)
        {
            row.active = false;
            row.expireAt = now + delay;
            changed = true;
        }
    }
    // The modifiers may still be physically down while the IME consumed the
    // trigger. Suppress the modifier-only fallback until the modifier mask
    // present here has been released so the IME cannot leave a ghost row.
    if (AnyModifierHeld())
    {
        suppressModifierOnly_ = true;
        suppressedModifierMask_ = CurrentModifierMask();
    }
    return changed;
}

bool KeyDisplayCore::Reconcile(const std::function<bool(UINT)>& isDown, uint64_t now)
{
    bool changed = false;
    const std::vector<UINT> pressed = pressed_;
    for (UINT vk : pressed)
    {
        if (!isDown(vk))
        {
            if (KeyUp(vk, now))
                changed = true;
        }
    }
    return changed;
}
