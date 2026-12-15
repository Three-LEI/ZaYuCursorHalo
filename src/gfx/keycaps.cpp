#include "gfx/keycaps.h"

#include <algorithm>
#include <cmath>

KeyStyle KeyStyleFromSettings(const AppSettings& settings)
{
    KeyStyle style;
    style.skin = settings.keySkin;
    style.textAuto = settings.keyTextAuto;
    style.textRgb = settings.keyTextRgb;
    style.styleAuto = settings.keyStyleAuto;
    style.styleRgb = settings.keyStyleRgb;
    style.accentRgb = settings.accentRgb;
    style.opacity = static_cast<float>(settings.keyOpacityPercent) / 100.0f;
    return style;
}

namespace
{
app::Rgba DeriveBorder(app::Rgba fill)
{
    if (Luminance(fill) > 0.55f)
        return app::Mix(fill, app::Rgb(0x101520), 0.42f);
    return app::Mix(fill, app::Rgb(0xFFFFFF), 0.50f);
}

struct ResolvedStyle
{
    KeySkin skin = KeySkin::Classic;
    app::Rgba fill;
    app::Rgba border;
    app::Rgba text;
    app::Rgba highlight;
    app::Rgba lip;
    app::Rgba plus;
    float radiusDip = 9.0f;
    bool boldFont = true;
    bool hasLip = false;
    bool retro = false;
};

ResolvedStyle Resolve(KeyStyle style)
{
    ResolvedStyle result;
    result.skin = style.skin;
    const app::Rgba accent = app::Rgb(style.accentRgb & 0xFFFFFFu);
    switch (style.skin)
    {
    case KeySkin::Minimal:
    {
        result.fill = style.styleAuto ? app::Rgb(0xF8FAFE) : app::Rgb(style.styleRgb & 0xFFFFFFu);
        result.border = DeriveBorder(result.fill);
        result.text = style.textAuto ? ContrastText(result.fill) : app::Rgb(style.textRgb & 0xFFFFFFu);
        result.highlight = app::WithAlpha(app::Rgb(0xFFFFFF), 190);
        result.plus = app::WithAlpha(result.text, 150);
        result.radiusDip = 10.0f;
        break;
    }
    case KeySkin::Mechanical:
        result.fill = app::Rgb(0x262B34);
        result.border = app::Rgb(0x0D1016);
        result.text = style.textAuto ? app::Rgb(0xF7F8FB) : app::Rgb(style.textRgb & 0xFFFFFFu);
        result.highlight = app::WithAlpha(app::Rgb(0xFFFFFF), 34);
        result.lip = app::Rgb(0x11151C);
        result.plus = app::WithAlpha(app::Rgb(0xFFFFFF), 190);
        result.radiusDip = 7.0f;
        result.hasLip = true;
        break;
    case KeySkin::Win98:
        result.fill = app::Rgb(0xC3C3C3);
        result.border = app::Rgb(0x222222);
        result.text = style.textAuto ? app::Rgb(0x111111) : app::Rgb(style.textRgb & 0xFFFFFFu);
        result.highlight = app::Rgb(0xFFFFFF);
        result.lip = app::Rgb(0x777777);
        result.plus = app::WithAlpha(result.text, 190);
        result.radiusDip = 1.5f;
        result.boldFont = false;
        result.retro = true;
        break;
    case KeySkin::Classic:
    default:
        result.fill = app::Rgb(0x1B2230);
        result.border = app::Mix(accent, app::Rgb(0xFFFFFF), 0.18f);
        result.text = style.textAuto ? app::Rgb(0xF8FAFF) : app::Rgb(style.textRgb & 0xFFFFFFu);
        result.highlight = app::WithAlpha(app::Rgb(0xFFFFFF), 28);
        result.plus = app::WithAlpha(app::Rgb(0xFFFFFF), 190);
        result.radiusDip = 9.0f;
        break;
    }
    return result;
}

bool FindFamily(const wchar_t* name)
{
    Gdiplus::FontFamily family(name);
    return family.GetLastStatus() == Gdiplus::Ok;
}
} // namespace

KeycapRenderer::~KeycapRenderer()
{
    Release();
}

bool KeycapRenderer::Initialize()
{
    Release();
    const wchar_t* candidates[] = {
        L"Microsoft YaHei UI",
        L"Microsoft YaHei",
        L"Segoe UI",
        L"Tahoma",
    };
    for (const wchar_t* candidate : candidates)
    {
        if (FindFamily(candidate))
        {
            family_.reset(new Gdiplus::FontFamily(candidate));
            if (family_->GetLastStatus() == Gdiplus::Ok)
            {
                familyName_ = candidate;
                break;
            }
            family_.reset();
        }
    }
    if (!family_)
    {
        const Gdiplus::FontFamily* fallback = Gdiplus::FontFamily::GenericSansSerif();
        if (fallback)
        {
            wchar_t name[LF_FACESIZE] = {};
            fallback->GetFamilyName(name);
            if (name[0])
                family_.reset(new Gdiplus::FontFamily(name));
        }
    }
    if (!family_)
        return false;
    scratchBitmap_.reset(new Gdiplus::Bitmap(8, 8, PixelFormat32bppPARGB));
    scratch_.reset(new Gdiplus::Graphics(scratchBitmap_.get()));
    scratch_->SetTextRenderingHint(Gdiplus::TextRenderingHintAntiAliasGridFit);
    return true;
}

void KeycapRenderer::Release()
{
    scratch_.reset();
    scratchBitmap_.reset();
    family_.reset();
    familyName_.clear();
}

float KeycapRenderer::CapHeight(float layoutScale)
{
    return 40.0f * layoutScale;
}

float KeycapRenderer::RowPitch(float layoutScale)
{
    return 52.0f * layoutScale;
}

float KeycapRenderer::PlusGap(float layoutScale)
{
    return 22.0f * layoutScale;
}

float KeycapRenderer::RowWidth(const std::vector<float>& widths, float layoutScale)
{
    float width = 0.0f;
    for (float capWidth : widths)
        width += capWidth;
    if (widths.size() > 1)
        width += PlusGap(layoutScale) * static_cast<float>(widths.size() - 1);
    return width;
}

Gdiplus::Font* KeycapRenderer::MakeFont(float pixelSize, bool bold) const
{
    if (!family_)
        return nullptr;
    auto* font = new Gdiplus::Font(
        family_.get(),
        pixelSize,
        bold ? Gdiplus::FontStyleBold : Gdiplus::FontStyleRegular,
        Gdiplus::UnitPixel);
    if (font->GetLastStatus() != Gdiplus::Ok)
    {
        delete font;
        return nullptr;
    }
    return font;
}

std::vector<float> KeycapRenderer::Measure(
    const std::vector<std::wstring>& labels,
    float layoutScale,
    const KeyStyle& style)
{
    std::vector<float> widths;
    widths.reserve(labels.size());
    if (!scratch_ || !family_)
    {
        const float fallbackMin = 34.0f * layoutScale;
        for (size_t i = 0; i < labels.size(); ++i)
            widths.push_back(fallbackMin);
        return widths;
    }
    const ResolvedStyle resolved = Resolve(style);
    const float fontPx = 16.0f * layoutScale;
    std::unique_ptr<Gdiplus::Font> font(MakeFont(fontPx, resolved.boldFont));
    if (!font)
    {
        for (size_t i = 0; i < labels.size(); ++i)
            widths.push_back(34.0f * layoutScale);
        return widths;
    }
    const float padding = 14.0f * layoutScale;
    const float minimum = 34.0f * layoutScale;
    for (const std::wstring& label : labels)
    {
        const Gdiplus::SizeF measured = draw::MeasureText(*scratch_, label, *font, 10000.0f, false);
        widths.push_back((std::max)(minimum, std::ceil(measured.Width + padding * 2.0f)));
    }
    return widths;
}

void KeycapRenderer::DrawRow(
    Gdiplus::Graphics& graphics,
    const std::vector<std::wstring>& labels,
    const std::vector<float>& widths,
    float x,
    float y,
    float layoutScale,
    const KeyStyle& style,
    float alpha) const
{
    if (!family_ || labels.empty() || labels.size() != widths.size())
        return;
    const ResolvedStyle resolved = Resolve(style);
    const float opacity = (std::max)(0.0f, (std::min)(1.0f, style.opacity * alpha));
    if (opacity <= 0.004f)
        return;
    const float height = CapHeight(layoutScale);
    const float radius = resolved.radiusDip * layoutScale;
    const float borderWidth = (std::max)(1.0f, 1.15f * layoutScale);
    std::unique_ptr<Gdiplus::Font> font(MakeFont(16.0f * layoutScale, resolved.boldFont));
    const auto color = [opacity](app::Rgba value) {
        return app::Rgba{
            value.r,
            value.g,
            value.b,
            static_cast<uint8_t>(std::lround((std::max)(0.0f, (std::min)(1.0f, opacity * value.a / 255.0f)) * 255.0f))};
    };

    float cursor = x;
    for (size_t i = 0; i < labels.size(); ++i)
    {
        const float width = widths[i];
        const Gdiplus::RectF cap(cursor, y, width, height);

        if (resolved.retro)
        {
            auto* shadow = new Gdiplus::SolidBrush(draw::ToGp(color(app::Rgb(0x000000)), 0.35f));
            graphics.FillRectangle(shadow, cursor + 2.0f * layoutScale, y + 2.0f * layoutScale, width, height);
            delete shadow;

            Gdiplus::SolidBrush fill(draw::ToGp(color(resolved.fill)));
            graphics.FillRectangle(&fill, cap);

            // Win98 bevel: bright top/left, dark bottom/right, dark outline.
            const float bevel = (std::max)(1.0f, 1.4f * layoutScale);
            const app::Rgba hi = color(resolved.highlight);
            const app::Rgba lo = color(app::Rgb(0x5A5A5A));
            draw::DrawLine(graphics, cap.X + bevel, cap.Y + bevel, cap.GetRight() - bevel, cap.Y + bevel, hi, bevel);
            draw::DrawLine(graphics, cap.X + bevel, cap.Y + bevel, cap.X + bevel, cap.GetBottom() - bevel, hi, bevel);
            draw::DrawLine(graphics, cap.X + bevel, cap.GetBottom() - bevel, cap.GetRight() - bevel, cap.GetBottom() - bevel, lo, bevel);
            draw::DrawLine(graphics, cap.GetRight() - bevel, cap.Y + bevel, cap.GetRight() - bevel, cap.GetBottom() - bevel, lo, bevel);
            draw::StrokeRoundRect(graphics, cap, radius, color(resolved.border), borderWidth);
        }
        else
        {
            if (resolved.hasLip)
            {
                const Gdiplus::RectF lip(cap.X + 1.0f * layoutScale, cap.Y + 3.0f * layoutScale, cap.Width - 2.0f * layoutScale, cap.Height);
                draw::FillRoundRect(graphics, Gdiplus::RectF(lip.X, lip.Y + 2.0f * layoutScale, lip.Width, lip.Height), radius, color(app::WithAlpha(app::Rgb(0x000000), 70)));
                draw::FillRoundRect(graphics, lip, radius, color(resolved.lip));
            }
            else
            {
                draw::FillRoundRect(
                    graphics,
                    Gdiplus::RectF(cap.X, cap.Y + 3.0f * layoutScale, cap.Width, cap.Height),
                    radius,
                    color(app::WithAlpha(app::Rgb(0x000000), 80)));
            }
            draw::FillRoundRect(graphics, cap, radius, color(resolved.fill));
            if (resolved.skin == KeySkin::Classic)
            {
                const app::Rgba highlight = color(resolved.highlight);
                draw::DrawLine(
                    graphics,
                    cap.X + radius + 1.0f,
                    cap.Y + 1.3f * layoutScale,
                    cap.GetRight() - radius - 1.0f,
                    cap.Y + 1.3f * layoutScale,
                    highlight,
                    (std::max)(1.0f, layoutScale));
            }
            draw::StrokeRoundRect(graphics, cap, radius, color(resolved.border), borderWidth);
        }

        if (font)
        {
            const Gdiplus::RectF textRect(cap.X, cap.Y - 0.5f * layoutScale, cap.Width, cap.Height);
            draw::Text(graphics, labels[i], *font, textRect, color(resolved.text), draw::TextAlign::Center);
        }

        cursor += width;
        if (i + 1 < labels.size())
        {
            const float gap = PlusGap(layoutScale);
            const float centerX = cursor + gap * 0.5f;
            const float centerY = y + height * 0.5f;
            const float arm = 5.0f * layoutScale;
            const app::Rgba plusColor = color(resolved.plus);
            const float thickness = (std::max)(1.2f, 1.8f * layoutScale);
            Gdiplus::Pen pen(draw::ToGp(plusColor), thickness);
            pen.SetStartCap(Gdiplus::LineCapRound);
            pen.SetEndCap(Gdiplus::LineCapRound);
            graphics.DrawLine(&pen, centerX - arm, centerY, centerX + arm, centerY);
            graphics.DrawLine(&pen, centerX, centerY - arm, centerX, centerY + arm);
            cursor += gap;
        }
    }
}
