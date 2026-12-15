#pragma once

#include "core/base.h"
#include "gfx/theme.h"

#include <objidl.h>
#include <propidl.h>

// The GDI+ headers shipped with older Windows SDKs use unqualified min/max.
// NOMINMAX is required by the rest of the codebase, so provide temporary
// macros only while GdiplusTypes.h is parsed and restore NOMINMAX afterwards.
#pragma push_macro("min")
#pragma push_macro("max")
#undef min
#undef max
#define min(a, b) (((a) < (b)) ? (a) : (b))
#define max(a, b) (((a) > (b)) ? (a) : (b))
#pragma warning(push)
#pragma warning(disable : 4458)
#include <gdiplus.h>
#pragma warning(pop)
#pragma pop_macro("max")
#pragma pop_macro("min")

#include <memory>
#include <string>

namespace draw
{
enum class TextAlign
{
    Near,
    Center,
    Far,
};

Gdiplus::Color ToGp(const app::Rgba& color);
Gdiplus::Color ToGp(const app::Rgba& color, float alphaScale);
Gdiplus::RectF RectF(float x, float y, float w, float h);

void AddRoundRect(Gdiplus::GraphicsPath& path, const Gdiplus::RectF& rect, float radius);
void FillRoundRect(Gdiplus::Graphics& graphics, const Gdiplus::RectF& rect, float radius, const app::Rgba& color);
void StrokeRoundRect(Gdiplus::Graphics& graphics, const Gdiplus::RectF& rect, float radius, const app::Rgba& color, float width);
void FillCircle(Gdiplus::Graphics& graphics, float centerX, float centerY, float radius, const app::Rgba& color);
void StrokeCircle(Gdiplus::Graphics& graphics, float centerX, float centerY, float radius, const app::Rgba& color, float width);
void DrawLine(Gdiplus::Graphics& graphics, float x1, float y1, float x2, float y2, const app::Rgba& color, float width);
void SoftShadow(
    Gdiplus::Graphics& graphics,
    const Gdiplus::RectF& rect,
    float radius,
    float spread,
    float offsetY,
    uint8_t alpha,
    int layers = 10);

void Text(
    Gdiplus::Graphics& graphics,
    const std::wstring& text,
    const Gdiplus::Font& font,
    const Gdiplus::RectF& rect,
    const app::Rgba& color,
    TextAlign align = TextAlign::Near,
    bool wrap = false);
Gdiplus::SizeF MeasureText(
    Gdiplus::Graphics& graphics,
    const std::wstring& text,
    const Gdiplus::Font& font,
    float maxWidth = 10000.0f,
    bool wrap = false);
std::wstring Ellipsize(
    Gdiplus::Graphics& graphics,
    const std::wstring& text,
    const Gdiplus::Font& font,
    float maxWidth);

bool SavePng(Gdiplus::Bitmap* bitmap, const std::wstring& path);
} // namespace draw

class LayerSurface
{
public:
    LayerSurface() = default;
    ~LayerSurface();

    LayerSurface(const LayerSurface&) = delete;
    LayerSurface& operator=(const LayerSurface&) = delete;

    bool Ensure(int width, int height);
    void Release();
    bool Valid() const { return bitmap_ != nullptr && dc_ != nullptr && bits_ != nullptr; }
    int width() const { return width_; }
    int height() const { return height_; }
    HDC dc() const { return dc_; }
    Gdiplus::Bitmap* bitmap() const { return bitmap_; }
    uint8_t* bits() const { return bits_; }

private:
    HDC dc_ = nullptr;
    HBITMAP dib_ = nullptr;
    HGDIOBJ oldBitmap_ = nullptr;
    uint8_t* bits_ = nullptr;
    Gdiplus::Bitmap* bitmap_ = nullptr;
    int width_ = 0;
    int height_ = 0;
};

class LayeredWindow
{
public:
    LayeredWindow() = default;
    virtual ~LayeredWindow();

    LayeredWindow(const LayeredWindow&) = delete;
    LayeredWindow& operator=(const LayeredWindow&) = delete;

    bool Create(
        HINSTANCE instance,
        const wchar_t* className,
        DWORD extraExStyle,
        int width,
        int height,
        const wchar_t* title = L"");
    void Destroy();

    HWND hwnd() const { return hwnd_; }
    bool IsCreated() const { return hwnd_ != nullptr; }
    bool IsVisible() const { return visible_; }
    LayerSurface& surface() { return surface_; }
    const LayerSurface& surface() const { return surface_; }
    bool EnsureSurface(int width, int height);

    void ShowActivate();
    void ShowNoActivate();
    void Hide();
    void MoveTo(int x, int y, bool topmost);
    bool PresentAt(int x, int y, BYTE constantAlpha = 255);
    bool PresentContent(BYTE constantAlpha = 255);
    void SavePng(const std::wstring& path) const;
    void RefreshContent();

    virtual void Render() = 0;

protected:
    virtual LRESULT OnMessage(UINT message, WPARAM wParam, LPARAM lParam);
    static LRESULT CALLBACK StaticWndProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam);

    HINSTANCE instance_ = nullptr;
    HWND hwnd_ = nullptr;
    bool classRegistered_ = false;
    bool visible_ = false;
    std::wstring className_;
    LayerSurface surface_;
};
