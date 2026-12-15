#include "gfx/draw.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cwchar>

namespace draw
{
Gdiplus::Color ToGp(const app::Rgba& color)
{
    return Gdiplus::Color(color.a, color.r, color.g, color.b);
}

Gdiplus::Color ToGp(const app::Rgba& color, float alphaScale)
{
    const float alpha = (std::max)(0.0f, (std::min)(255.0f, static_cast<float>(color.a) * alphaScale));
    return Gdiplus::Color(static_cast<BYTE>(std::lround(alpha)), color.r, color.g, color.b);
}

Gdiplus::RectF RectF(float x, float y, float w, float h)
{
    return Gdiplus::RectF(x, y, w, h);
}

void AddRoundRect(Gdiplus::GraphicsPath& path, const Gdiplus::RectF& rect, float radius)
{
    radius = (std::max)(0.0f, (std::min)(radius, (std::min)(rect.Width, rect.Height) * 0.5f));
    if (radius <= 0.01f)
    {
        path.AddRectangle(rect);
        return;
    }
    const float diameter = radius * 2.0f;
    path.AddArc(rect.X, rect.Y, diameter, diameter, 180.0f, 90.0f);
    path.AddArc(rect.GetRight() - diameter, rect.Y, diameter, diameter, 270.0f, 90.0f);
    path.AddArc(rect.GetRight() - diameter, rect.GetBottom() - diameter, diameter, diameter, 0.0f, 90.0f);
    path.AddArc(rect.X, rect.GetBottom() - diameter, diameter, diameter, 90.0f, 90.0f);
    path.CloseFigure();
}

void FillRoundRect(Gdiplus::Graphics& graphics, const Gdiplus::RectF& rect, float radius, const app::Rgba& color)
{
    if (color.a == 0)
        return;
    Gdiplus::GraphicsPath path;
    AddRoundRect(path, rect, radius);
    Gdiplus::SolidBrush brush(ToGp(color));
    graphics.FillPath(&brush, &path);
}

void StrokeRoundRect(Gdiplus::Graphics& graphics, const Gdiplus::RectF& rect, float radius, const app::Rgba& color, float width)
{
    if (color.a == 0)
        return;
    Gdiplus::GraphicsPath path;
    AddRoundRect(path, rect, radius);
    Gdiplus::Pen pen(ToGp(color), width);
    graphics.DrawPath(&pen, &path);
}

void FillCircle(Gdiplus::Graphics& graphics, float centerX, float centerY, float radius, const app::Rgba& color)
{
    if (color.a == 0 || radius <= 0.0f)
        return;
    Gdiplus::SolidBrush brush(ToGp(color));
    graphics.FillEllipse(&brush, centerX - radius, centerY - radius, radius * 2.0f, radius * 2.0f);
}

void StrokeCircle(Gdiplus::Graphics& graphics, float centerX, float centerY, float radius, const app::Rgba& color, float width)
{
    if (color.a == 0 || radius <= 0.0f)
        return;
    Gdiplus::Pen pen(ToGp(color), width);
    graphics.DrawEllipse(&pen, centerX - radius, centerY - radius, radius * 2.0f, radius * 2.0f);
}

void DrawLine(Gdiplus::Graphics& graphics, float x1, float y1, float x2, float y2, const app::Rgba& color, float width)
{
    if (color.a == 0)
        return;
    Gdiplus::Pen pen(ToGp(color), width);
    graphics.DrawLine(&pen, x1, y1, x2, y2);
}

void SoftShadow(
    Gdiplus::Graphics& graphics,
    const Gdiplus::RectF& rect,
    float radius,
    float spread,
    float offsetY,
    uint8_t alpha,
    int layers)
{
    if (alpha == 0 || layers <= 0)
        return;
    const int count = (std::max)(1, layers);
    const uint8_t layerAlpha = static_cast<uint8_t>((std::max)(1, static_cast<int>(std::lround(static_cast<double>(alpha) / count))));
    for (int i = count - 1; i >= 0; --i)
    {
        const float grow = spread * static_cast<float>(i + 1) / static_cast<float>(count);
        Gdiplus::RectF layer(
            rect.X - grow,
            rect.Y - grow + offsetY,
            rect.Width + grow * 2.0f,
            rect.Height + grow * 2.0f);
        FillRoundRect(graphics, layer, radius + grow, app::WithAlpha(app::Rgb(0x000000), layerAlpha));
    }
}

void Text(
    Gdiplus::Graphics& graphics,
    const std::wstring& text,
    const Gdiplus::Font& font,
    const Gdiplus::RectF& rect,
    const app::Rgba& color,
    TextAlign align,
    bool wrap)
{
    if (text.empty() || color.a == 0)
        return;
    Gdiplus::StringFormat format;
    format.SetAlignment(align == TextAlign::Center
        ? Gdiplus::StringAlignmentCenter
        : (align == TextAlign::Far ? Gdiplus::StringAlignmentFar : Gdiplus::StringAlignmentNear));
    format.SetLineAlignment(Gdiplus::StringAlignmentCenter);
    if (!wrap)
    {
        format.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
        format.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);
    }
    else
    {
        format.SetTrimming(Gdiplus::StringTrimmingEllipsisWord);
    }
    Gdiplus::SolidBrush brush(ToGp(color));
    graphics.DrawString(text.c_str(), static_cast<INT>(text.size()), &font, rect, &format, &brush);
}

Gdiplus::SizeF MeasureText(
    Gdiplus::Graphics& graphics,
    const std::wstring& text,
    const Gdiplus::Font& font,
    float maxWidth,
    bool wrap)
{
    if (text.empty())
        return Gdiplus::SizeF(0.0f, 0.0f);
    Gdiplus::StringFormat format(Gdiplus::StringFormat::GenericTypographic());
    if (!wrap)
        format.SetFormatFlags(format.GetFormatFlags() | Gdiplus::StringFormatFlagsNoWrap);
    Gdiplus::RectF layout(0.0f, 0.0f, (std::max)(1.0f, maxWidth), 10000.0f);
    Gdiplus::RectF bounds;
    graphics.MeasureString(text.c_str(), static_cast<INT>(text.size()), &font, layout, &format, &bounds);
    // GDI+ may add a tiny amount of bearing; 0.5 px is rounded up by callers.
    return Gdiplus::SizeF(bounds.Width + 0.5f, bounds.Height + 0.5f);
}

std::wstring Ellipsize(
    Gdiplus::Graphics& graphics,
    const std::wstring& text,
    const Gdiplus::Font& font,
    float maxWidth)
{
    if (text.empty() || maxWidth <= 1.0f)
        return std::wstring();
    if (MeasureText(graphics, text, font, 10000.0f, false).Width <= maxWidth)
        return text;
    const std::wstring ellipsis = L"\u2026";
    if (MeasureText(graphics, ellipsis, font, 10000.0f, false).Width > maxWidth)
        return std::wstring();
    size_t low = 0;
    size_t high = text.size();
    while (low < high)
    {
        const size_t mid = (low + high + 1) / 2;
        const std::wstring candidate = text.substr(0, mid) + ellipsis;
        if (MeasureText(graphics, candidate, font, 10000.0f, false).Width <= maxWidth)
            low = mid;
        else
            high = mid - 1;
    }
    return text.substr(0, low) + ellipsis;
}

bool SavePng(Gdiplus::Bitmap* bitmap, const std::wstring& path)
{
    if (!bitmap || bitmap->GetLastStatus() != Gdiplus::Ok)
        return false;
    if (!app::EnsureParentDirectoryExists(path))
        return false;

    const UINT width = bitmap->GetWidth();
    const UINT height = bitmap->GetHeight();
    if (width == 0 || height == 0)
        return false;
    Gdiplus::Bitmap canvas(width, height, PixelFormat32bppARGB);
    if (canvas.GetLastStatus() != Gdiplus::Ok)
        return false;
    {
        Gdiplus::Graphics graphics(&canvas);
        graphics.SetCompositingMode(Gdiplus::CompositingModeSourceOver);
        graphics.SetInterpolationMode(Gdiplus::InterpolationModeNearestNeighbor);
        graphics.DrawImage(bitmap, 0, 0, static_cast<INT>(width), static_cast<INT>(height));
    }

    CLSID encoder = {};
    UINT count = 0;
    UINT bytes = 0;
    if (Gdiplus::GetImageEncodersSize(&count, &bytes) != Gdiplus::Ok || bytes == 0)
        return false;
    // GetImageEncoders writes the byte count returned by GetImageEncodersSize.
    // Allocate exactly that many raw bytes; the array form of new[] for this
    // GDI+ class can allocate fewer bytes than the codec writer expects when
    // older SDK headers and the system GDI+ agree only on the byte size.
    Gdiplus::ImageCodecInfo* codecs = static_cast<Gdiplus::ImageCodecInfo*>(std::malloc(bytes));
    if (!codecs)
        return false;
    if (Gdiplus::GetImageEncoders(count, bytes, codecs) != Gdiplus::Ok)
    {
        std::free(codecs);
        return false;
    }
    bool found = false;
    for (UINT i = 0; i < count; ++i)
    {
        if (wcscmp(codecs[i].MimeType, L"image/png") == 0)
        {
            encoder = codecs[i].Clsid;
            found = true;
            break;
        }
    }
    std::free(codecs);
    if (!found)
        return false;
    return canvas.Save(path.c_str(), &encoder, nullptr) == Gdiplus::Ok;
}
} // namespace draw

LayerSurface::~LayerSurface()
{
    Release();
}

bool LayerSurface::Ensure(int width, int height)
{
    if (width <= 0 || height <= 0)
        return false;
    if (width == width_ && height == height_ && bitmap_ && dc_ && bits_)
        return true;
    Release();

    HDC screen = GetDC(nullptr);
    if (!screen)
        return false;
    dc_ = CreateCompatibleDC(screen);
    BITMAPINFO info = {};
    info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth = width;
    info.bmiHeader.biHeight = -height;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;
    void* bits = nullptr;
    dib_ = CreateDIBSection(screen, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
    ReleaseDC(nullptr, screen);
    if (!dc_ || !dib_ || !bits)
    {
        Release();
        return false;
    }
    oldBitmap_ = SelectObject(dc_, dib_);
    bits_ = static_cast<uint8_t*>(bits);
    bitmap_ = new Gdiplus::Bitmap(width, height, width * 4, PixelFormat32bppPARGB, bits_);
    if (!bitmap_ || bitmap_->GetLastStatus() != Gdiplus::Ok)
    {
        Release();
        return false;
    }
    width_ = width;
    height_ = height;
    return true;
}

void LayerSurface::Release()
{
    delete bitmap_;
    bitmap_ = nullptr;
    if (dc_)
    {
        if (oldBitmap_)
            SelectObject(dc_, oldBitmap_);
        DeleteDC(dc_);
        dc_ = nullptr;
        oldBitmap_ = nullptr;
    }
    if (dib_)
    {
        DeleteObject(dib_);
        dib_ = nullptr;
    }
    bits_ = nullptr;
    width_ = 0;
    height_ = 0;
}

LayeredWindow::~LayeredWindow()
{
    Destroy();
}

bool LayeredWindow::Create(
    HINSTANCE instance,
    const wchar_t* className,
    DWORD extraExStyle,
    int width,
    int height,
    const wchar_t* title)
{
    Destroy();
    instance_ = instance;
    className_ = className;
    if (!EnsureSurface(width, height))
        return false;

    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(wc);
    wc.style = 0;
    wc.lpfnWndProc = &LayeredWindow::StaticWndProc;
    wc.hInstance = instance_;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = className_.c_str();
    if (RegisterClassExW(&wc))
    {
        classRegistered_ = true;
    }
    else if (GetLastError() != ERROR_CLASS_ALREADY_EXISTS)
    {
        surface_.Release();
        return false;
    }

    hwnd_ = CreateWindowExW(
        WS_EX_LAYERED | extraExStyle,
        className_.c_str(),
        title ? title : L"",
        WS_POPUP,
        0,
        0,
        (std::max)(1, width),
        (std::max)(1, height),
        nullptr,
        nullptr,
        instance_,
        this);
    if (!hwnd_)
    {
        if (classRegistered_)
            UnregisterClassW(className_.c_str(), instance_);
        classRegistered_ = false;
        surface_.Release();
        return false;
    }
    visible_ = false;
    return true;
}

void LayeredWindow::Destroy()
{
    HWND hwnd = hwnd_;
    hwnd_ = nullptr;
    if (hwnd)
        DestroyWindow(hwnd);
    if (classRegistered_ && !className_.empty() && instance_)
        UnregisterClassW(className_.c_str(), instance_);
    classRegistered_ = false;
    surface_.Release();
    visible_ = false;
}

bool LayeredWindow::EnsureSurface(int width, int height)
{
    return surface_.Ensure(width, height);
}

void LayeredWindow::ShowActivate()
{
    if (!hwnd_)
        return;
    ShowWindow(hwnd_, SW_SHOWNORMAL);
    SetForegroundWindow(hwnd_);
    visible_ = true;
}

void LayeredWindow::ShowNoActivate()
{
    if (!hwnd_)
        return;
    ShowWindow(hwnd_, SW_SHOWNOACTIVATE);
    visible_ = true;
}

void LayeredWindow::Hide()
{
    if (hwnd_)
        ShowWindow(hwnd_, SW_HIDE);
    visible_ = false;
}

void LayeredWindow::MoveTo(int x, int y, bool topmost)
{
    if (!hwnd_)
        return;
    if (topmost)
        SetWindowPos(hwnd_, HWND_TOPMOST, x, y, 0, 0, SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOSENDCHANGING);
    else
        SetWindowPos(hwnd_, nullptr, x, y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOSENDCHANGING);
}

bool LayeredWindow::PresentAt(int x, int y, BYTE constantAlpha)
{
    if (!hwnd_ || !surface_.Valid())
        return false;
    POINT destination = {x, y};
    SIZE size = {surface_.width(), surface_.height()};
    POINT source = {0, 0};
    BLENDFUNCTION blend = {};
    blend.BlendOp = AC_SRC_OVER;
    blend.SourceConstantAlpha = constantAlpha;
    blend.AlphaFormat = AC_SRC_ALPHA;
    return UpdateLayeredWindow(
        hwnd_,
        nullptr,
        &destination,
        &size,
        surface_.dc(),
        &source,
        0,
        &blend,
        ULW_ALPHA) != FALSE;
}

bool LayeredWindow::PresentContent(BYTE constantAlpha)
{
    if (!hwnd_ || !surface_.Valid())
        return false;
    SIZE size = {surface_.width(), surface_.height()};
    POINT source = {0, 0};
    BLENDFUNCTION blend = {};
    blend.BlendOp = AC_SRC_OVER;
    blend.SourceConstantAlpha = constantAlpha;
    blend.AlphaFormat = AC_SRC_ALPHA;
    return UpdateLayeredWindow(
        hwnd_,
        nullptr,
        nullptr,
        &size,
        surface_.dc(),
        &source,
        0,
        &blend,
        ULW_ALPHA) != FALSE;
}

void LayeredWindow::SavePng(const std::wstring& path) const
{
    draw::SavePng(surface_.bitmap(), path);
}

void LayeredWindow::RefreshContent()
{
    Render();
    PresentContent();
}

LRESULT LayeredWindow::OnMessage(UINT message, WPARAM wParam, LPARAM lParam)
{
    switch (message)
    {
    case WM_NCHITTEST:
        return HTTRANSPARENT;
    case WM_MOUSEACTIVATE:
        return MA_NOACTIVATE;
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT:
    {
        PAINTSTRUCT paint = {};
        BeginPaint(hwnd_, &paint);
        EndPaint(hwnd_, &paint);
        return 0;
    }
    default:
        return DefWindowProcW(hwnd_, message, wParam, lParam);
    }
}

LRESULT CALLBACK LayeredWindow::StaticWndProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam)
{
    LayeredWindow* self = reinterpret_cast<LayeredWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (message == WM_NCCREATE)
    {
        const CREATESTRUCTW* create = reinterpret_cast<const CREATESTRUCTW*>(lParam);
        self = static_cast<LayeredWindow*>(create->lpCreateParams);
        if (self)
        {
            self->hwnd_ = hwnd;
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        }
        return TRUE;
    }
    if (!self)
        return DefWindowProcW(hwnd, message, wParam, lParam);
    const LRESULT result = self->OnMessage(message, wParam, lParam);
    if (message == WM_NCDESTROY)
    {
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
        return result;
    }
    return result;
}
