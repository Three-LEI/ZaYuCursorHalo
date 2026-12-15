#pragma once

#include <windows.h>

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

struct KeyDisplayConfig
{
    bool showLetterKeys = false;
    bool stack = false;
    uint32_t delayMs = 650;
    uint32_t stackDelayMs = 650;
};

struct KeyDisplayRow
{
    uint64_t id = 0;
    std::vector<std::wstring> labels;
    uint64_t bornAt = 0;
    uint64_t expireAt = 0;
    UINT trigger = 0; // 0 means a modifier-only row
    bool active = false;
};

// Input-driven chord snapshot state machine.
//
// The important invariant (and the original bug) is that a chord row is an
// immutable snapshot. Releasing the trigger key starts its linger/fade phase;
// releasing the modifiers afterwards must never rebuild a modifier-only "Ctrl"
// row from hooks that were part of that chord. Suppression is tied to the
// modifier set that belonged to the chord, not to "any modifier currently
// held": once those modifiers are all released, a fresh modifier press is a
// new gesture and may be shown again.
//
// Grouping/lingering, filter-first and lost-key-up reconciliation follow the
// model used by Keyviz's key_event store, with one deliberate difference: this
// app refuses to leave a modifier-only remnant after a chord. See
// docs/architecture.md for the reference links.
class KeyDisplayCore
{
public:
    static constexpr uint32_t kEnterMs = 140;
    static constexpr uint32_t kFadeMs = 180;
    static constexpr size_t kMaxRows = 5;

    void Configure(const KeyDisplayConfig& config);
    const KeyDisplayConfig& Config() const { return config_; }
    void Reset();

    bool KeyDown(UINT vk, uint64_t now);
    bool KeyUp(UINT vk, uint64_t now);
    bool Tick(uint64_t now);
    bool ImeEnd(uint64_t now);
    bool Reconcile(const std::function<bool(UINT)>& isDown, uint64_t now);

    bool IsPressed(UINT vk) const;
    bool HasRows() const { return !rows_.empty(); }
    bool HasActiveRows() const;
    bool NeedsFrame(uint64_t now) const;
    const std::vector<KeyDisplayRow>& Rows() const { return rows_; }

private:
    uint32_t RowDelay() const;
    std::vector<UINT> HeldModifiers() const;
    std::vector<std::wstring> ModifierLabels() const;
    std::vector<std::wstring> ChordLabels(UINT trigger) const;
    bool AnyModifierHeld() const;
    bool AnyActiveChordRow() const;
    uint32_t CurrentModifierMask() const;
    void RefreshModifierSuppression();
    bool TrimRows();
    bool CreateModifierOnlyRow(uint64_t now);
    void RemoveExpired(uint64_t now);

    KeyDisplayConfig config_;
    std::vector<UINT> pressed_;
    std::vector<KeyDisplayRow> rows_;
    uint64_t nextId_ = 1;
    bool suppressModifierOnly_ = false;
    uint32_t suppressedModifierMask_ = 0;
};
