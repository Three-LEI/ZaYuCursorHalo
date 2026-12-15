#pragma once

#include "core/settings.h"
#include "gfx/draw.h"

#include <memory>
#include <string>
#include <vector>

struct KeyStyle
{
    KeySkin skin = KeySkin::Classic;
    bool textAuto = true;
    unsigned textRgb = 0xFFFFFF;
    bool styleAuto = true;
    unsigned styleRgb = 0xFFFFFF;
    unsigned accentRgb = 0x5B8DFF;
    float opacity = 1.0f;
};

KeyStyle KeyStyleFromSettings(const AppSettings& settings);

// Shared keycap layout/painter used by the live overlay and settings previews.
// All dimensions are in device pixels; "layoutScale" already contains the DPI
// and user key-scale factors.
class KeycapRenderer
{
public:
    KeycapRenderer() = default;
    ~KeycapRenderer();

    KeycapRenderer(const KeycapRenderer&) = delete;
    KeycapRenderer& operator=(const KeycapRenderer&) = delete;

    bool Initialize();
    void Release();

    static float CapHeight(float layoutScale);
    static float RowPitch(float layoutScale);
    static float PlusGap(float layoutScale);
    static float RowWidth(const std::vector<float>& widths, float layoutScale);

    std::vector<float> Measure(const std::vector<std::wstring>& labels, float layoutScale, const KeyStyle& style);
    void DrawRow(
        Gdiplus::Graphics& graphics,
        const std::vector<std::wstring>& labels,
        const std::vector<float>& widths,
        float x,
        float y,
        float layoutScale,
        const KeyStyle& style,
        float alpha) const;

private:
    Gdiplus::Font* MakeFont(float pixelSize, bool bold) const;
    std::wstring familyName_;
    std::unique_ptr<Gdiplus::FontFamily> family_;
    std::unique_ptr<Gdiplus::Bitmap> scratchBitmap_;
    std::unique_ptr<Gdiplus::Graphics> scratch_;
};
