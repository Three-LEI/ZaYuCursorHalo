#include "ui/settings_window.h"

#include "core/base.h"
#include "core/trail_raster.h"
#include "effects/halo_overlay.h"

#include <algorithm>
#include <cmath>
#include <cwchar>

namespace
{
constexpr unsigned kPresetColors[] = {
    0x5B8DFF,
    0x7C5CFF,
    0xE65C8A,
    0xFF6B6B,
    0xFF9F43,
    0x2FB98A,
};

app::Rgba A(app::Rgba color, float alpha)
{
    color.a = static_cast<uint8_t>(std::lround((std::max)(0.0f, (std::min)(1.0f, alpha)) * 255.0f));
    return color;
}

float Clamp01(float value)
{
    return (std::max)(0.0f, (std::min)(1.0f, value));
}

uint32_t Hash(uint32_t seed, uint32_t value)
{
    seed ^= value + 0x9E3779B9u + (seed << 6) + (seed >> 2);
    return seed;
}

} // namespace

// ---------------------------------------------------------------------------
// Shared widgets
// ---------------------------------------------------------------------------

void SettingsWindow::Card(Gdiplus::Graphics& graphics, const Gdiplus::RectF& rect, float radius, bool alternate)
{
    draw::SoftShadow(graphics, rect, radius, 2.5f, 2.0f, dark_ ? 55 : 16, 4);
    draw::FillRoundRect(graphics, rect, radius, alternate ? palette_.cardAlt : palette_.card);
    draw::StrokeRoundRect(graphics, rect, radius, palette_.border, 1.0f);
}

void SettingsWindow::SectionLabel(Gdiplus::Graphics& graphics, float x, float y, const std::wstring& text)
{
    auto font = MakeFont(12.2f, true);
    draw::Text(graphics, text, *font, Gdiplus::RectF(x, y, 500.0f, 20.0f), palette_.text);
}

void SettingsWindow::DrawSwitch(Gdiplus::Graphics& graphics, float right, float centerY, bool on, bool hover)
{
    const float width = 42.0f;
    const float height = 24.0f;
    const Gdiplus::RectF track(right - width, centerY - height * 0.5f, width, height);
    const app::Rgba accent = AccentColor(*settings_);
    if (hover)
        draw::FillRoundRect(graphics, Gdiplus::RectF(track.X - 3.0f, track.Y - 3.0f, width + 6.0f, height + 6.0f), 15.0f, A(accent, 0.14f));
    draw::FillRoundRect(graphics, track, height * 0.5f, on ? accent : palette_.switchOff);
    const float knobX = on ? track.GetRight() - 12.0f : track.X + 12.0f;
    draw::FillCircle(graphics, knobX, centerY + 1.0f, 9.6f, A(app::Rgb(0x000000), 0.16f));
    draw::FillCircle(graphics, knobX, centerY, 9.0f, app::Rgb(0xFFFFFF));
}

int SettingsWindow::ToggleSwitch(
    Gdiplus::Graphics& graphics,
    const Gdiplus::RectF& hitRect,
    float switchRight,
    float centerY,
    bool value,
    std::function<void()> onToggle)
{
    const int id = AddClick(hitRect, std::move(onToggle));
    DrawSwitch(graphics, switchRight, centerY, value, hoverId_ == id || (hasPressed_ && pressedHit_.id == id));
    return id;
}

int SettingsWindow::ToggleRow(
    Gdiplus::Graphics& graphics,
    const Gdiplus::RectF& row,
    const std::wstring& title,
    const std::wstring& subtitle,
    bool value,
    std::function<void()> onToggle)
{
    const int id = AddClick(row, std::move(onToggle));
    const bool hover = hoverId_ == id || (hasPressed_ && pressedHit_.id == id);
    if (hover)
        draw::FillRoundRect(graphics, row, 10.0f, palette_.hover);
    const float textWidth = row.Width - 66.0f;
    auto titleFont = MakeFont(13.0f, false);
    if (subtitle.empty())
    {
        draw::Text(graphics, title, *titleFont, Gdiplus::RectF(row.X + 10.0f, row.Y, textWidth, row.Height), palette_.text);
    }
    else
    {
        draw::Text(graphics, title, *titleFont, Gdiplus::RectF(row.X + 10.0f, row.Y + 1.0f, textWidth, 21.0f), palette_.text);
        auto subtitleFont = MakeFont(10.5f, false);
        draw::Text(graphics, subtitle, *subtitleFont, Gdiplus::RectF(row.X + 10.0f, row.Y + 21.0f, textWidth, 17.0f), palette_.muted);
    }
    DrawSwitch(graphics, row.GetRight() - 12.0f, row.Y + row.Height * 0.5f, value, hover);
    return id;
}

int SettingsWindow::Chip(
    Gdiplus::Graphics& graphics,
    const Gdiplus::RectF& rect,
    const std::wstring& text,
    bool selected,
    std::function<void()> onClick)
{
    const int id = AddClick(rect, std::move(onClick));
    const bool hover = hoverId_ == id || (hasPressed_ && pressedHit_.id == id);
    const app::Rgba accent = AccentColor(*settings_);
    const float radius = (std::min)(10.0f, rect.Height * 0.5f);
    if (selected)
    {
        draw::FillRoundRect(graphics, rect, radius, accent);
    }
    else
    {
        draw::FillRoundRect(graphics, rect, radius, hover ? palette_.controlHover : palette_.control);
        draw::StrokeRoundRect(graphics, rect, radius, hover ? palette_.border : A(palette_.border, 0.65f), 1.0f);
    }
    auto font = MakeFont(12.0f, selected);
    draw::Text(graphics, text, *font, rect, selected ? ContrastText(accent) : palette_.text, draw::TextAlign::Center);
    return id;
}

int SettingsWindow::Button(
    Gdiplus::Graphics& graphics,
    const Gdiplus::RectF& rect,
    const std::wstring& text,
    ButtonStyle style,
    std::function<void()> onClick,
    bool compact)
{
    const int id = AddClick(rect, std::move(onClick));
    const bool hover = hoverId_ == id || (hasPressed_ && pressedHit_.id == id);
    const app::Rgba accent = AccentColor(*settings_);
    app::Rgba fill = palette_.control;
    app::Rgba border = palette_.border;
    app::Rgba textColor = palette_.text;
    switch (style)
    {
    case ButtonStyle::Primary:
        fill = hover ? app::Mix(accent, dark_ ? app::Rgb(0x000000) : app::Rgb(0xFFFFFF), 0.12f) : accent;
        border = fill;
        textColor = ContrastText(accent);
        break;
    case ButtonStyle::Secondary:
        fill = hover ? palette_.controlHover : palette_.control;
        border = palette_.border;
        textColor = palette_.text;
        break;
    case ButtonStyle::Ghost:
        fill = hover ? palette_.hover : app::Rgba{0, 0, 0, 0};
        border = app::Rgba{0, 0, 0, 0};
        textColor = AccentInk(accent, palette_, dark_);
        break;
    case ButtonStyle::Danger:
        fill = hover ? app::Mix(palette_.dangerSoft, palette_.danger, 0.10f) : palette_.dangerSoft;
        border = A(palette_.danger, 0.35f);
        textColor = palette_.danger;
        break;
    }
    const float radius = (std::min)(9.0f, rect.Height * 0.5f);
    if (fill.a > 0)
        draw::FillRoundRect(graphics, rect, radius, fill);
    if (border.a > 0)
        draw::StrokeRoundRect(graphics, rect, radius, border, 1.0f);
    auto font = MakeFont(compact ? 11.2f : 12.2f, style == ButtonStyle::Primary);
    draw::Text(graphics, text, *font, rect, textColor, draw::TextAlign::Center);
    return id;
}

int SettingsWindow::Slider(
    Gdiplus::Graphics& graphics,
    const Gdiplus::RectF& area,
    const std::wstring& label,
    const std::wstring& valueText,
    int value,
    int minV,
    int maxV,
    int step,
    std::function<void(int)> onChange)
{
    const float trackY = area.Y + 34.0f;
    const float trackHeight = 6.0f;
    const Gdiplus::RectF hitRect(area.X - 8.0f, area.Y + 20.0f, area.Width + 16.0f, 30.0f);
    const int id = AddSlider(hitRect, area.X, area.Width, minV, maxV, step, std::move(onChange));
    const bool active = (hasActiveSlider_ && activeSlider_.id == id) || hoverId_ == id;
    const app::Rgba accent = AccentColor(*settings_);
    const float fraction = Clamp01(static_cast<float>(value - minV) / static_cast<float>((std::max)(1, maxV - minV)));
    auto labelFont = MakeFont(11.6f, false);
    auto valueFont = MakeFont(11.0f, false);
    draw::Text(graphics, label, *labelFont, Gdiplus::RectF(area.X, area.Y, area.Width - 96.0f, 18.0f), palette_.text);
    draw::Text(graphics, valueText, *valueFont, Gdiplus::RectF(area.X + area.Width - 110.0f, area.Y, 110.0f, 18.0f), palette_.muted, draw::TextAlign::Far);

    draw::FillRoundRect(graphics, Gdiplus::RectF(area.X, trackY - trackHeight * 0.5f, area.Width, trackHeight), trackHeight * 0.5f, palette_.track);
    if (fraction > 0.0f)
    {
        const float fillWidth = (std::max)(trackHeight, area.Width * fraction);
        draw::FillRoundRect(graphics, Gdiplus::RectF(area.X, trackY - trackHeight * 0.5f, fillWidth, trackHeight), trackHeight * 0.5f, accent);
    }
    const float knobX = area.X + area.Width * fraction;
    if (active)
        draw::FillCircle(graphics, knobX, trackY, 12.0f, A(accent, 0.16f));
    draw::FillCircle(graphics, knobX, trackY + 1.0f, 8.6f, A(app::Rgb(0x000000), 0.15f));
    draw::FillCircle(graphics, knobX, trackY, 8.4f, palette_.card);
    draw::StrokeCircle(graphics, knobX, trackY, 8.4f, accent, (active ? 2.4f : 2.0f));
    return id;
}

void SettingsWindow::ColorRow(
    Gdiplus::Graphics& graphics,
    float x,
    float y,
    float width,
    unsigned current,
    bool autoAvailable,
    bool isAuto,
    std::function<void(bool automatic, unsigned rgb)> onPick)
{
    const app::Rgba accent = AccentColor(*settings_);
    const float startX = x;
    if (autoAvailable)
    {
        const Gdiplus::RectF autoRect(x, y, 46.0f, 24.0f);
        const int id = AddClick(autoRect, [onPick, current]() { onPick(true, current); });
        const bool selected = isAuto;
        const bool hover = hoverId_ == id;
        draw::FillRoundRect(graphics, autoRect, 12.0f, selected ? accent : (hover ? palette_.controlHover : palette_.control));
        if (!selected)
            draw::StrokeRoundRect(graphics, autoRect, 12.0f, palette_.border, 1.0f);
        auto font = MakeFont(10.8f, selected);
        draw::Text(graphics, L"自动", *font, autoRect, selected ? ContrastText(accent) : palette_.muted, draw::TextAlign::Center);
        x += 46.0f + 8.0f;
    }

    for (size_t i = 0; i < _countof(kPresetColors); ++i)
    {
        const float centerX = x + 11.0f + static_cast<float>(i) * 30.0f;
        const float centerY = y + 12.0f;
        const Gdiplus::RectF hitRect(centerX - 12.0f, centerY - 12.0f, 24.0f, 24.0f);
        const unsigned color = kPresetColors[i];
        const int id = AddClick(hitRect, [onPick, color]() { onPick(false, color); });
        const bool selected = !isAuto && ((current & 0xFFFFFFu) == color);
        const bool hover = hoverId_ == id;
        if (hover && !selected)
            draw::StrokeCircle(graphics, centerX, centerY, 13.0f, A(palette_.text, 0.32f), 1.3f);
        if (selected)
            draw::StrokeCircle(graphics, centerX, centerY, 13.0f, palette_.text, 1.6f);
        draw::FillCircle(graphics, centerX, centerY, 10.5f, app::Rgb(color));
        if (selected)
        {
            const app::Rgba check = ContrastText(app::Rgb(color));
            Gdiplus::Pen pen(draw::ToGp(check), 1.8f);
            pen.SetStartCap(Gdiplus::LineCapRound);
            pen.SetEndCap(Gdiplus::LineCapRound);
            graphics.DrawLine(&pen, centerX - 4.0f, centerY, centerX - 1.0f, centerY + 3.0f);
            graphics.DrawLine(&pen, centerX - 1.0f, centerY + 3.0f, centerX + 4.2f, centerY - 3.2f);
        }
    }
    x += 172.0f + 8.0f;

    const float remaining = width - (x - startX);
    const float customWidth = (std::max)(68.0f, (std::min)(86.0f, remaining));
    const Gdiplus::RectF customRect(x, y, customWidth, 24.0f);
    const int customId = AddClick(customRect, [this, current, onPick]() {
        unsigned chosen = current;
        if (ChooseColorDialog(current, chosen))
            onPick(false, chosen);
    });
    const bool customHover = hoverId_ == customId;
    draw::FillRoundRect(graphics, customRect, 12.0f, customHover ? palette_.controlHover : palette_.control);
    draw::StrokeRoundRect(graphics, customRect, 12.0f, palette_.border, 1.0f);
    draw::FillCircle(graphics, customRect.X + 14.0f, customRect.Y + 12.0f, 5.8f, app::Rgb(current & 0xFFFFFFu));
    if (!isAuto && autoAvailable)
        draw::StrokeCircle(graphics, customRect.X + 14.0f, customRect.Y + 12.0f, 7.2f, accent, 1.4f);
    auto font = MakeFont(10.8f, false);
    draw::Text(graphics, L"自定义", *font,
        Gdiplus::RectF(customRect.X + 24.0f, customRect.Y, customRect.Width - 26.0f, customRect.Height),
        palette_.text);
}

// ---------------------------------------------------------------------------
// Icons
// ---------------------------------------------------------------------------

void SettingsWindow::DrawNavIcon(Gdiplus::Graphics& graphics, int page, float cx, float cy, app::Rgba color)
{
    Gdiplus::Pen pen(draw::ToGp(color), 1.7f);
    pen.SetStartCap(Gdiplus::LineCapRound);
    pen.SetEndCap(Gdiplus::LineCapRound);
    switch (page)
    {
    case 0:
        draw::StrokeCircle(graphics, cx, cy, 7.2f, color, 1.8f);
        draw::FillCircle(graphics, cx, cy, 2.4f, color);
        break;
    case 1:
        draw::StrokeRoundRect(graphics, Gdiplus::RectF(cx - 9.0f, cy - 6.0f, 18.0f, 12.0f), 3.0f, color, 1.6f);
        draw::FillCircle(graphics, cx - 4.5f, cy - 2.0f, 1.2f, color);
        draw::FillCircle(graphics, cx + 0.0f, cy - 2.0f, 1.2f, color);
        draw::FillCircle(graphics, cx + 4.5f, cy - 2.0f, 1.2f, color);
        draw::DrawLine(graphics, cx - 4.5f, cy + 2.4f, cx + 4.5f, cy + 2.4f, color, 1.5f);
        break;
    case 2:
    {
        Gdiplus::GraphicsPath path;
        path.AddBezier(cx - 9.0f, cy + 5.0f, cx - 4.0f, cy - 9.0f, cx + 2.0f, cy + 8.0f, cx + 9.0f, cy - 5.0f);
        graphics.DrawPath(&pen, &path);
        draw::FillCircle(graphics, cx + 9.0f, cy - 5.0f, 2.2f, color);
        break;
    }
    case 3:
    {
        draw::StrokeCircle(graphics, cx, cy, 7.0f, color, 1.6f);
        draw::FillCircle(graphics, cx, cy, 2.2f, color);
        draw::DrawLine(graphics, cx, cy - 10.0f, cx, cy - 7.6f, color, 1.5f);
        draw::DrawLine(graphics, cx, cy + 7.6f, cx, cy + 10.0f, color, 1.5f);
        draw::DrawLine(graphics, cx - 10.0f, cy, cx - 7.6f, cy, color, 1.5f);
        draw::DrawLine(graphics, cx + 7.6f, cy, cx + 10.0f, cy, color, 1.5f);
        break;
    }
    case 4:
        draw::StrokeCircle(graphics, cx, cy + 1.0f, 7.0f, color, 1.7f);
        draw::DrawLine(graphics, cx, cy - 3.2f, cx, cy + 1.0f, color, 1.7f);
        draw::DrawLine(graphics, cx, cy + 1.0f, cx + 3.6f, cy + 3.2f, color, 1.7f);
        draw::DrawLine(graphics, cx - 2.5f, cy - 9.0f, cx + 2.5f, cy - 9.0f, color, 1.7f);
        break;
    case 5:
        for (int row = 0; row < 3; ++row)
        {
            const float y = cy - 5.5f + static_cast<float>(row) * 5.5f;
            draw::DrawLine(graphics, cx - 9.0f, y, cx + 9.0f, y, color, 1.5f);
            const float knob = (row == 0) ? cx - 3.0f : (row == 1 ? cx + 4.0f : cx - 1.0f);
            draw::FillCircle(graphics, knob, y, 2.2f, color);
        }
        break;
    default:
        draw::StrokeCircle(graphics, cx, cy, 8.0f, color, 1.7f);
        draw::FillCircle(graphics, cx, cy - 3.6f, 1.3f, color);
        draw::DrawLine(graphics, cx, cy - 0.8f, cx, cy + 4.0f, color, 1.8f);
        break;
    }
}

// ---------------------------------------------------------------------------
// Previews
// ---------------------------------------------------------------------------

void SettingsWindow::DrawHaloPreview(Gdiplus::Graphics& graphics, const Gdiplus::RectF& card)
{
    auto labelFont = MakeFont(11.2f, false);
    auto smallFont = MakeFont(10.3f, false);
    const app::Rgba accent = AccentColor(*settings_);
    draw::Text(graphics, L"实时预览", *labelFont, Gdiplus::RectF(card.X + 18.0f, card.Y + 12.0f, 160.0f, 20.0f), palette_.muted);
    draw::Text(graphics, app::Format(L"半径 %d px  ·  不透明度 %d%%", settings_->radiusDip, settings_->opacityPercent),
        *smallFont, Gdiplus::RectF(card.X + 18.0f, card.GetBottom() - 30.0f, 300.0f, 18.0f), palette_.subtle);

    // Decorative desktop window behind the halo.
    const Gdiplus::RectF window(card.X + 154.0f, card.Y + 34.0f, 500.0f, 88.0f);
    draw::FillRoundRect(graphics, window, 12.0f, palette_.card);
    draw::StrokeRoundRect(graphics, window, 12.0f, A(palette_.border, 0.9f), 1.0f);
    draw::FillCircle(graphics, window.X + 18.0f, window.Y + 16.0f, 3.0f, A(palette_.muted, 0.45f));
    draw::FillCircle(graphics, window.X + 29.0f, window.Y + 16.0f, 3.0f, A(palette_.muted, 0.30f));
    draw::FillCircle(graphics, window.X + 40.0f, window.Y + 16.0f, 3.0f, A(palette_.muted, 0.22f));
    draw::FillRoundRect(graphics, Gdiplus::RectF(window.X + 22.0f, window.Y + 34.0f, 154.0f, 9.0f), 4.5f, A(palette_.muted, 0.22f));
    draw::FillRoundRect(graphics, Gdiplus::RectF(window.X + 22.0f, window.Y + 52.0f, 250.0f, 7.0f), 3.5f, A(palette_.muted, 0.12f));
    draw::FillRoundRect(graphics, Gdiplus::RectF(window.X + 22.0f, window.Y + 66.0f, 190.0f, 7.0f), 3.5f, A(palette_.muted, 0.10f));
    draw::FillRoundRect(graphics, Gdiplus::RectF(window.GetRight() - 90.0f, window.Y + 30.0f, 62.0f, 20.0f), 10.0f, A(accent, 0.14f));

    const float radius = static_cast<float>(settings_->radiusDip);
    const float fit = (std::min)(1.0f, 50.0f / (std::max)(1.0f, radius));
    const float opacity = (settings_->enabled ? static_cast<float>(settings_->opacityPercent) / 100.0f : 0.22f);
    const float centerX = card.X + 490.0f;
    const float centerY = card.Y + 78.0f;
    PaintHalo(graphics, centerX, centerY, radius * fit, fit, accent, opacity, settings_->haloStyle);
    DrawCursorGlyph(graphics, centerX - 3.0f, centerY - 2.0f, 0.95f);

    if (!settings_->enabled)
    {
        draw::FillRoundRect(graphics, Gdiplus::RectF(card.GetRight() - 86.0f, card.Y + 12.0f, 66.0f, 22.0f), 11.0f, palette_.control);
        draw::Text(graphics, L"已暂停", *smallFont, Gdiplus::RectF(card.GetRight() - 86.0f, card.Y + 12.0f, 66.0f, 22.0f), palette_.muted, draw::TextAlign::Center);
    }
}

void SettingsWindow::DrawKeysPreview(Gdiplus::Graphics& graphics, const Gdiplus::RectF& card)
{
    auto labelFont = MakeFont(11.2f, false);
    draw::Text(graphics, L"按键预览", *labelFont, Gdiplus::RectF(card.X + 18.0f, card.Y + 10.0f, 160.0f, 20.0f), palette_.muted);
    const KeyStyle style = KeyStyleFromSettings(*settings_);
    const float previewScale = 0.95f * static_cast<float>(settings_->keyScalePercent) / 100.0f;
    const std::vector<std::wstring> labels = {L"Ctrl", L"S"};
    const std::vector<float> widths = keycaps_.Measure(labels, previewScale, style);
    const float rowWidth = KeycapRenderer::RowWidth(widths, previewScale);
    const float capHeight = KeycapRenderer::CapHeight(previewScale);
    const float x = card.X + (card.Width - rowWidth) * 0.5f;
    const float y = card.Y + 30.0f + (card.Height - 38.0f - capHeight) * 0.5f;
    keycaps_.DrawRow(graphics, labels, widths, x, y, previewScale, style, 1.0f);
}

bool SettingsWindow::TrailPreviewBitmap(const Gdiplus::RectF& card, int& left, int& top, int& width, int& height, std::vector<uint8_t>& pixels)
{
    const unsigned color = settings_->trailColorAuto ? settings_->accentRgb : settings_->trailColorRgb;
    uint32_t key = 0x811C9DC5u;
    key = Hash(key, static_cast<uint32_t>(settings_->trailWidthPercent));
    key = Hash(key, static_cast<uint32_t>(settings_->trailOpacityPercent));
    key = Hash(key, static_cast<uint32_t>(settings_->trailGlowPercent));
    key = Hash(key, static_cast<uint32_t>(settings_->trailSmoothness));
    key = Hash(key, color & 0xFFFFFFu);
    key = Hash(key, settings_->trailColorAuto ? 1u : 0u);
    key = Hash(key, static_cast<uint32_t>(std::lround(card.Width)));
    key = Hash(key, static_cast<uint32_t>(std::lround(card.Height)));

    if (trailCache_.key == key && !trailCache_.pixels.empty())
    {
        left = trailCache_.left;
        top = trailCache_.top;
        width = trailCache_.width;
        height = trailCache_.height;
        pixels = trailCache_.pixels;
        return true;
    }

    trail::Params params;
    params.coreWidth = 5.5f * static_cast<float>(settings_->trailWidthPercent) / 100.0f;
    params.glowRadius = 9.0f * static_cast<float>(settings_->trailGlowPercent) / 100.0f;
    params.opacity = static_cast<float>(settings_->trailOpacityPercent) / 100.0f;
    params.smoothness = static_cast<float>(settings_->trailSmoothness) / 100.0f;
    params.color = app::Rgb(color);

    const float centerX = card.X + card.Width * 0.5f;
    const float centerY = card.Y + card.Height * 0.62f;
    const float amplitudeX = (std::min)(250.0f, card.Width * 0.38f);
    const float amplitudeY = card.Height * 0.25f;
    std::vector<trail::Point> points;
    constexpr int kCount = 86;
    for (int i = 0; i < kCount; ++i)
    {
        const float t = 6.28318530718f * static_cast<float>(i) / static_cast<float>(kCount - 1);
        points.push_back(trail::Point{
            centerX + amplitudeX * std::sin(2.0f * t),
            centerY + amplitudeY * std::sin(3.0f * t)});
    }
    const trail::Bitmap bitmap = trail::Rasterize(points, params, nullptr);
    if (bitmap.Empty())
        return false;

    trailCache_.key = key;
    trailCache_.left = bitmap.left;
    trailCache_.top = bitmap.top;
    trailCache_.width = bitmap.width;
    trailCache_.height = bitmap.height;
    trailCache_.pixels = bitmap.pixels;
    left = bitmap.left;
    top = bitmap.top;
    width = bitmap.width;
    height = bitmap.height;
    pixels = trailCache_.pixels;
    return true;
}

void SettingsWindow::DrawTrailPreview(Gdiplus::Graphics& graphics, const Gdiplus::RectF& card)
{
    auto labelFont = MakeFont(11.2f, false);
    auto smallFont = MakeFont(10.3f, false);
    draw::Text(graphics, L"实时预览 · 自交路径不挖空", *labelFont, Gdiplus::RectF(card.X + 18.0f, card.Y + 12.0f, 300.0f, 20.0f), palette_.muted);
    int left = 0, top = 0, width = 0, height = 0;
    std::vector<uint8_t> pixels;
    if (TrailPreviewBitmap(card, left, top, width, height, pixels))
    {
        Gdiplus::Bitmap bitmap(width, height, width * 4, PixelFormat32bppPARGB, pixels.data());
        if (bitmap.GetLastStatus() == Gdiplus::Ok)
            graphics.DrawImage(&bitmap, left, top, width, height);
    }
    if (!settings_->trailEnabled)
    {
        draw::FillRoundRect(graphics, Gdiplus::RectF(card.GetRight() - 86.0f, card.Y + 12.0f, 66.0f, 22.0f), 11.0f, palette_.control);
        draw::Text(graphics, L"已关闭", *smallFont, Gdiplus::RectF(card.GetRight() - 86.0f, card.Y + 12.0f, 66.0f, 22.0f), palette_.muted, draw::TextAlign::Center);
    }
}

void SettingsWindow::DrawTimerPreview(Gdiplus::Graphics& graphics, const Gdiplus::RectF& card)
{
    auto labelFont = MakeFont(11.2f, false);
    draw::Text(graphics, L"浮窗预览", *labelFont, Gdiplus::RectF(card.X + 18.0f, card.Y + 12.0f, 160.0f, 20.0f), palette_.muted);
    const app::Rgba accent = AccentColor(*settings_);
    std::wstring time;
    if (settings_->timerMode == TimerMode::CountDown)
    {
        const int total = settings_->timerCountdownMinutes * 60;
        if (settings_->timerShowHours)
            time = app::Format(L"%02d:%02d:00", total / 3600, (total % 3600) / 60);
        else
            time = app::Format(L"%02d:00", total / 60);
    }
    else
    {
        time = settings_->timerShowHours ? L"00:00:00" : L"00:00";
    }
    Gdiplus::Font timeFont(L"Consolas", 22.0f, Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
    const Gdiplus::SizeF timeSize = draw::MeasureText(graphics, time, timeFont, 10000.0f, false);
    const float capsuleWidth = timeSize.Width + 132.0f;
    const Gdiplus::RectF capsule(card.X + (card.Width - capsuleWidth) * 0.5f, card.Y + 38.0f, capsuleWidth, 38.0f);
    draw::SoftShadow(graphics, capsule, 19.0f, 4.0f, 2.0f, dark_ ? 90 : 34, 5);
    draw::FillRoundRect(graphics, capsule, 19.0f, palette_.card);
    draw::StrokeRoundRect(graphics, capsule, 19.0f, palette_.border, 1.0f);
    for (int row = -1; row <= 1; ++row)
    {
        draw::FillCircle(graphics, capsule.X + 17.0f, capsule.Y + 19.0f + static_cast<float>(row) * 5.0f, 1.4f, A(palette_.muted, 0.7f));
        draw::FillCircle(graphics, capsule.X + 22.0f, capsule.Y + 19.0f + static_cast<float>(row) * 5.0f, 1.4f, A(palette_.muted, 0.7f));
    }
    draw::FillCircle(graphics, capsule.X + 50.0f, capsule.Y + 19.0f, 12.0f, accent);
    Gdiplus::PointF triangle[3] = {
        Gdiplus::PointF(capsule.X + 48.0f, capsule.Y + 13.0f),
        Gdiplus::PointF(capsule.X + 56.0f, capsule.Y + 19.0f),
        Gdiplus::PointF(capsule.X + 48.0f, capsule.Y + 25.0f),
    };
    Gdiplus::SolidBrush playBrush(draw::ToGp(ContrastText(accent)));
    graphics.FillPolygon(&playBrush, triangle, 3);
    draw::Text(graphics, time, timeFont,
        Gdiplus::RectF(capsule.X + 72.0f, capsule.Y, timeSize.Width + 24.0f, capsule.Height),
        palette_.text);
    const bool hidden = !settings_->timerEnabled;
    if (hidden)
    {
        auto smallFont = MakeFont(10.3f, false);
        draw::FillRoundRect(graphics, Gdiplus::RectF(card.GetRight() - 86.0f, card.Y + 12.0f, 66.0f, 22.0f), 11.0f, palette_.control);
        draw::Text(graphics, L"已隐藏", *smallFont, Gdiplus::RectF(card.GetRight() - 86.0f, card.Y + 12.0f, 66.0f, 22.0f), palette_.muted, draw::TextAlign::Center);
    }
}

// ---------------------------------------------------------------------------
// Page 0: Highlight
// ---------------------------------------------------------------------------

void SettingsWindow::RenderHighlightPage(Gdiplus::Graphics& graphics)
{
    const float x = kContentX;
    const float w = kContentWidth;
    const Gdiplus::RectF preview(x, 104.0f, w, 148.0f);
    Card(graphics, preview);
    DrawHaloPreview(graphics, preview);

    ToggleRow(
        graphics,
        Gdiplus::RectF(x + 4.0f, 260.0f, w - 8.0f, 40.0f),
        L"启用鼠标高亮",
        L"关闭后仅暂停光环；按键、拖尾、点击反馈和计时器不受影响",
        settings_->enabled,
        [this]() { settings_->enabled = !settings_->enabled; Commit(SettingsDomain::Master); });

    SectionLabel(graphics, x, 314.0f, L"光环样式");
    struct StyleItem { const wchar_t* label; HaloStyle style; };
    static const StyleItem styles[] = {
        {L"光环", HaloStyle::Ring},
        {L"双环", HaloStyle::Double},
        {L"准星", HaloStyle::Crosshair},
        {L"光点", HaloStyle::Dot},
    };
    const float chipGap = 10.0f;
    const float chipWidth = (w - chipGap * 3.0f) / 4.0f;
    for (int i = 0; i < 4; ++i)
    {
        Chip(
            graphics,
            Gdiplus::RectF(x + static_cast<float>(i) * (chipWidth + chipGap), 338.0f, chipWidth, 36.0f),
            styles[i].label,
            settings_->haloStyle == styles[i].style,
            [this, style = styles[i].style]() { settings_->haloStyle = style; Commit(SettingsDomain::Highlight); });
    }

    const float columnWidth = (w - 20.0f) / 2.0f;
    Slider(graphics, Gdiplus::RectF(x, 392.0f, columnWidth, 46.0f), L"光环大小",
        app::Format(L"%d px", settings_->radiusDip), settings_->radiusDip, 20, 80, 1,
        [this](int value) { settings_->radiusDip = value; Commit(SettingsDomain::Highlight); });
    Slider(graphics, Gdiplus::RectF(x + columnWidth + 20.0f, 392.0f, columnWidth, 46.0f), L"不透明度",
        app::Format(L"%d%%", settings_->opacityPercent), settings_->opacityPercent, 30, 100, 1,
        [this](int value) { settings_->opacityPercent = value; Commit(SettingsDomain::Highlight); });

    SectionLabel(graphics, x, 462.0f, L"主题色");
    auto hexFont = MakeFont(11.0f, false);
    draw::Text(graphics, L"#" + app::RgbToHex(settings_->accentRgb), *hexFont,
        Gdiplus::RectF(x + w - 120.0f, 462.0f, 120.0f, 20.0f), palette_.muted, draw::TextAlign::Far);
    ColorRow(graphics, x, 486.0f, w, settings_->accentRgb, false, false,
        [this](bool, unsigned rgb) { settings_->accentRgb = rgb; Commit(SettingsDomain::Highlight); });
    auto hintFont = MakeFont(10.4f, false);
    draw::Text(graphics, L"主题色同时用于极简键帽描边、计时器按钮和拖尾自动颜色。", *hintFont,
        Gdiplus::RectF(x, 526.0f, w, 18.0f), palette_.subtle);
}

// ---------------------------------------------------------------------------
// Page 1: Key display (appearance + colors + stack all on one page)
// ---------------------------------------------------------------------------

void SettingsWindow::RenderKeysPage(Gdiplus::Graphics& graphics)
{
    const float x = kContentX;
    const float w = kContentWidth;
    const Gdiplus::RectF preview(x, 104.0f, w, 98.0f);
    Card(graphics, preview);
    DrawKeysPreview(graphics, preview);
    auto smallFont = MakeFont(10.3f, false);
    if (!settings_->showKeys)
    {
        draw::FillRoundRect(graphics, Gdiplus::RectF(preview.GetRight() - 86.0f, preview.Y + 10.0f, 66.0f, 22.0f), 11.0f, palette_.control);
        draw::Text(graphics, L"已关闭", *smallFont, Gdiplus::RectF(preview.GetRight() - 86.0f, preview.Y + 10.0f, 66.0f, 22.0f), palette_.muted, draw::TextAlign::Center);
    }

    ToggleRow(
        graphics,
        Gdiplus::RectF(x + 4.0f, 208.0f, w - 8.0f, 38.0f),
        L"启用按键显示",
        L"只做屏幕绘制，不记录任何按键；关闭后不显示键帽",
        settings_->showKeys,
        [this]() { settings_->showKeys = !settings_->showKeys; Commit(SettingsDomain::Keys); });

    const float leftX = x;
    const float rightX = x + 368.0f;
    const float colW = 348.0f;
    const float top = 256.0f;

    // Left: keycap appearance -> colors -> stack.
    SectionLabel(graphics, leftX, top, L"键帽外观");
    struct SkinItem { const wchar_t* label; KeySkin skin; };
    static const SkinItem skins[] = {
        {L"经典", KeySkin::Classic},
        {L"极简", KeySkin::Minimal},
        {L"机械", KeySkin::Mechanical},
        {L"Win98", KeySkin::Win98},
    };
    const float skinGap = 8.0f;
    const float skinWidth = (colW - skinGap * 3.0f) / 4.0f;
    for (int i = 0; i < 4; ++i)
    {
        Chip(
            graphics,
            Gdiplus::RectF(leftX + static_cast<float>(i) * (skinWidth + skinGap), top + 24.0f, skinWidth, 34.0f),
            skins[i].label,
            settings_->keySkin == skins[i].skin,
            [this, skin = skins[i].skin]() { settings_->keySkin = skin; Commit(SettingsDomain::Keys); });
    }
    auto labelFont = MakeFont(11.2f, false);
    draw::Text(graphics, L"文字颜色", *labelFont, Gdiplus::RectF(leftX, top + 68.0f, 160.0f, 18.0f), palette_.muted);
    ColorRow(graphics, leftX, top + 88.0f, colW, settings_->keyTextRgb, true, settings_->keyTextAuto,
        [this](bool automatic, unsigned rgb) {
            settings_->keyTextAuto = automatic;
            if (!automatic)
                settings_->keyTextRgb = rgb;
            Commit(SettingsDomain::Keys);
        });
    draw::Text(graphics, L"极简主色", *labelFont, Gdiplus::RectF(leftX, top + 124.0f, 160.0f, 18.0f), palette_.muted);
    ColorRow(graphics, leftX, top + 144.0f, colW, settings_->keyStyleRgb, true, settings_->keyStyleAuto,
        [this](bool automatic, unsigned rgb) {
            settings_->keyStyleAuto = automatic;
            if (!automatic)
                settings_->keyStyleRgb = rgb;
            Commit(SettingsDomain::Keys);
        });
    auto hintFont = MakeFont(10.2f, false);
    draw::Text(graphics, L"“极简主色”只作用于极简皮肤，边框与文字自动推导。", *hintFont,
        Gdiplus::RectF(leftX, top + 174.0f, colW, 26.0f), palette_.subtle, draw::TextAlign::Near, true);

    ToggleRow(
        graphics,
        Gdiplus::RectF(leftX - 2.0f, top + 206.0f, colW + 4.0f, 40.0f),
        L"堆叠显示",
        L"保留最近 5 条按键，逐行独立淡出",
        settings_->keyStack,
        [this]() { settings_->keyStack = !settings_->keyStack; Commit(SettingsDomain::Keys); });
    Slider(
        graphics,
        Gdiplus::RectF(leftX, top + 250.0f, colW, 46.0f),
        L"每条停留时间",
        app::Format(L"%d ms", settings_->keyStackDelayMs),
        settings_->keyStackDelayMs, 0, 3000, 50,
        [this](int value) { settings_->keyStackDelayMs = value; Commit(SettingsDomain::Keys); });

    // Right: position -> scale/opacity/delay -> letters.
    SectionLabel(graphics, rightX, top, L"显示位置");
    Button(
        graphics,
        Gdiplus::RectF(rightX + colW - 96.0f, top - 3.0f, 96.0f, 26.0f),
        L"定位到屏幕…",
        ButtonStyle::Secondary,
        [this]() {
            if (host_)
                host_->RequestCustomKeyPlacement();
        },
        true);
    struct PositionItem { const wchar_t* label; KeyPosition position; };
    static const PositionItem positions[] = {
        {L"底部居中", KeyPosition::Bottom},
        {L"顶部居中", KeyPosition::Top},
        {L"跟随光标", KeyPosition::FollowCursor},
        {L"自定义", KeyPosition::Custom},
    };
    const float posGap = 8.0f;
    const float posWidth = (colW - posGap * 3.0f) / 4.0f;
    for (int i = 0; i < 4; ++i)
    {
        Chip(
            graphics,
            Gdiplus::RectF(rightX + static_cast<float>(i) * (posWidth + posGap), top + 28.0f, posWidth, 34.0f),
            positions[i].label,
            settings_->keyPosition == positions[i].position,
            [this, position = positions[i].position]() {
                if (position == KeyPosition::Custom && !settings_->keyCustomSet)
                {
                    if (host_)
                        host_->RequestCustomKeyPlacement();
                    return;
                }
                settings_->keyPosition = position;
                Commit(SettingsDomain::Keys);
            });
    }
    Slider(
        graphics,
        Gdiplus::RectF(rightX, top + 74.0f, colW, 46.0f),
        L"按键缩放",
        app::Format(L"%d%%", settings_->keyScalePercent),
        settings_->keyScalePercent, 70, 150, 5,
        [this](int value) { settings_->keyScalePercent = value; Commit(SettingsDomain::Keys); });
    Slider(
        graphics,
        Gdiplus::RectF(rightX, top + 120.0f, colW, 46.0f),
        L"不透明度",
        app::Format(L"%d%%", settings_->keyOpacityPercent),
        settings_->keyOpacityPercent, 20, 100, 1,
        [this](int value) { settings_->keyOpacityPercent = value; Commit(SettingsDomain::Keys); });
    Slider(
        graphics,
        Gdiplus::RectF(rightX, top + 166.0f, colW, 46.0f),
        L"停留延迟",
        app::Format(L"%d ms", settings_->keyDelayMs),
        settings_->keyDelayMs, 0, 2000, 25,
        [this](int value) { settings_->keyDelayMs = value; Commit(SettingsDomain::Keys); });
    ToggleRow(
        graphics,
        Gdiplus::RectF(rightX - 2.0f, top + 220.0f, colW + 4.0f, 38.0f),
        L"显示普通字母键",
        L"关闭后只显示功能键与带修饰键的组合",
        settings_->showLetterKeys,
        [this]() { settings_->showLetterKeys = !settings_->showLetterKeys; Commit(SettingsDomain::Keys); });
}

// ---------------------------------------------------------------------------
// Page 2: Trail
// ---------------------------------------------------------------------------

void SettingsWindow::RenderTrailPage(Gdiplus::Graphics& graphics)
{
    const float x = kContentX;
    const float w = kContentWidth;
    const Gdiplus::RectF preview(x, 104.0f, w, 142.0f);
    Card(graphics, preview);
    DrawTrailPreview(graphics, preview);

    ToggleRow(
        graphics,
        Gdiplus::RectF(x + 4.0f, 254.0f, w - 8.0f, 40.0f),
        L"启用鼠标拖尾",
        L"独立于鼠标高亮：关闭或暂停光环后仍然可用",
        settings_->trailEnabled,
        [this]() { settings_->trailEnabled = !settings_->trailEnabled; Commit(SettingsDomain::Trail); });

    const float colW = (w - 20.0f) / 2.0f;
    const float x2 = x + colW + 20.0f;
    const float y1 = 306.0f;
    const float y2 = 354.0f;
    const float y3 = 402.0f;
    Slider(graphics, Gdiplus::RectF(x, y1, colW, 46.0f), L"拖尾长度",
        app::Format(L"%d%%", settings_->trailLengthPercent), settings_->trailLengthPercent, 50, 200, 5,
        [this](int value) { settings_->trailLengthPercent = value; Commit(SettingsDomain::Trail); });
    Slider(graphics, Gdiplus::RectF(x2, y1, colW, 46.0f), L"停留时间",
        app::Format(L"%d ms", settings_->trailLifetimeMs), settings_->trailLifetimeMs, 100, 1200, 20,
        [this](int value) { settings_->trailLifetimeMs = value; Commit(SettingsDomain::Trail); });
    Slider(graphics, Gdiplus::RectF(x, y2, colW, 46.0f), L"曲线平滑度",
        app::Format(L"%d%%", settings_->trailSmoothness), settings_->trailSmoothness, 0, 100, 5,
        [this](int value) { settings_->trailSmoothness = value; Commit(SettingsDomain::Trail); });
    Slider(graphics, Gdiplus::RectF(x2, y2, colW, 46.0f), L"拖尾宽度",
        app::Format(L"%d%%", settings_->trailWidthPercent), settings_->trailWidthPercent, 50, 200, 5,
        [this](int value) { settings_->trailWidthPercent = value; Commit(SettingsDomain::Trail); });
    Slider(graphics, Gdiplus::RectF(x, y3, colW, 46.0f), L"不透明度",
        app::Format(L"%d%%", settings_->trailOpacityPercent), settings_->trailOpacityPercent, 10, 100, 1,
        [this](int value) { settings_->trailOpacityPercent = value; Commit(SettingsDomain::Trail); });
    Slider(graphics, Gdiplus::RectF(x2, y3, colW, 46.0f), L"发光强度",
        app::Format(L"%d%%", settings_->trailGlowPercent), settings_->trailGlowPercent, 0, 100, 5,
        [this](int value) { settings_->trailGlowPercent = value; Commit(SettingsDomain::Trail); });

    SectionLabel(graphics, x, 462.0f, L"拖尾颜色");
    Button(
        graphics,
        Gdiplus::RectF(x + w - 104.0f, 456.0f, 104.0f, 26.0f),
        L"恢复默认",
        ButtonStyle::Secondary,
        [this]() {
            const AppSettings defaults = DefaultSettings();
            settings_->trailLengthPercent = defaults.trailLengthPercent;
            settings_->trailLifetimeMs = defaults.trailLifetimeMs;
            settings_->trailSmoothness = defaults.trailSmoothness;
            settings_->trailWidthPercent = defaults.trailWidthPercent;
            settings_->trailOpacityPercent = defaults.trailOpacityPercent;
            settings_->trailGlowPercent = defaults.trailGlowPercent;
            settings_->trailColorAuto = defaults.trailColorAuto;
            settings_->trailColorRgb = defaults.trailColorRgb;
            Commit(SettingsDomain::Trail);
        },
        true);
    ColorRow(graphics, x, 486.0f, w, settings_->trailColorRgb, true, settings_->trailColorAuto,
        [this](bool automatic, unsigned rgb) {
            settings_->trailColorAuto = automatic;
            if (!automatic)
                settings_->trailColorRgb = rgb;
            Commit(SettingsDomain::Trail);
        });
    auto hintFont = MakeFont(10.4f, false);
    draw::Text(graphics, L"“自动”使用主题色；每条轨迹由独立图元取最大覆盖率合成，自交处不会出现透明挖空。", *hintFont,
        Gdiplus::RectF(x, 522.0f, w, 18.0f), palette_.subtle);
}

// ---------------------------------------------------------------------------
// Page 3: Click feedback (ripple + sound grouped into two cards)
// ---------------------------------------------------------------------------

void SettingsWindow::RenderClickPage(Gdiplus::Graphics& graphics)
{
    const float x = kContentX;
    const float w = kContentWidth;
    auto titleFont = MakeFont(14.0f, true);
    auto subtitleFont = MakeFont(10.6f, false);
    auto labelFont = MakeFont(11.2f, false);

    // ---- Ripple card ----
    {
        const Gdiplus::RectF card(x, 104.0f, w, 154.0f);
        Card(graphics, card);
        const bool ripple = settings_->clickRippleEnabled;
        const Gdiplus::RectF header(card.X + 10.0f, card.Y + 8.0f, card.Width - 20.0f, 46.0f);
        const int headerId = AddClick(header, [this]() {
            settings_->clickRippleEnabled = !settings_->clickRippleEnabled;
            Commit(SettingsDomain::Click);
        });
        draw::Text(graphics, L"点击波纹", *titleFont, Gdiplus::RectF(card.X + 20.0f, card.Y + 12.0f, 300.0f, 22.0f), palette_.text);
        draw::Text(graphics, L"左右键按下时显示向外扩散的圆环", *subtitleFont, Gdiplus::RectF(card.X + 20.0f, card.Y + 36.0f, 360.0f, 18.0f), palette_.muted);
        DrawSwitch(graphics, card.GetRight() - 22.0f, card.Y + 29.0f, ripple, hoverId_ == headerId || (hasPressed_ && pressedHit_.id == headerId));

        const float colW = (card.Width - 40.0f - 20.0f) / 2.0f;
        const float leftX = card.X + 20.0f;
        const float rightX = leftX + colW + 20.0f;
        draw::Text(graphics, L"左键颜色", *labelFont, Gdiplus::RectF(leftX, card.Y + 66.0f, 180.0f, 18.0f), palette_.muted);
        ColorRow(graphics, leftX, card.Y + 86.0f, colW, settings_->clickLeftRgb, false, false,
            [this](bool, unsigned rgb) { settings_->clickLeftRgb = rgb; Commit(SettingsDomain::Click); });
        draw::Text(graphics, L"右键颜色", *labelFont, Gdiplus::RectF(rightX, card.Y + 66.0f, 180.0f, 18.0f), palette_.muted);
        ColorRow(graphics, rightX, card.Y + 86.0f, colW, settings_->clickRightRgb, false, false,
            [this](bool, unsigned rgb) { settings_->clickRightRgb = rgb; Commit(SettingsDomain::Click); });
    }

    // ---- Sound card ----
    {
        const Gdiplus::RectF card(x, 272.0f, w, 300.0f);
        Card(graphics, card);
        const bool soundEnabled = settings_->clickSoundEnabled;
        const Gdiplus::RectF header(card.X + 10.0f, card.Y + 8.0f, card.Width - 20.0f, 46.0f);
        const int headerId = AddClick(header, [this]() {
            settings_->clickSoundEnabled = !settings_->clickSoundEnabled;
            Commit(SettingsDomain::Click);
        });
        draw::Text(graphics, L"点击音效", *titleFont, Gdiplus::RectF(card.X + 20.0f, card.Y + 12.0f, 300.0f, 22.0f), palette_.text);
        draw::Text(graphics, L"内置音效或导入自己的 WAV / MP3", *subtitleFont, Gdiplus::RectF(card.X + 20.0f, card.Y + 36.0f, 360.0f, 18.0f), palette_.muted);
        DrawSwitch(graphics, card.GetRight() - 22.0f, card.Y + 29.0f, soundEnabled, hoverId_ == headerId || (hasPressed_ && pressedHit_.id == headerId));

        draw::Text(graphics, L"音效预设", *labelFont, Gdiplus::RectF(card.X + 20.0f, card.Y + 64.0f, 180.0f, 18.0f), palette_.muted);
        struct PresetItem { const wchar_t* label; ClickSoundPreset preset; };
        static const PresetItem presets[] = {
            {L"默认", ClickSoundPreset::Default},
            {L"轻柔", ClickSoundPreset::Soft},
            {L"清脆", ClickSoundPreset::Crisp},
            {L"木质", ClickSoundPreset::Wood},
            {L"合成", ClickSoundPreset::Synth},
            {L"自定义", ClickSoundPreset::Custom},
        };
        const float innerWidth = card.Width - 40.0f;
        const float presetGap = 8.0f;
        const float presetWidth = (innerWidth - presetGap * 5.0f) / 6.0f;
        for (int i = 0; i < 6; ++i)
        {
            Chip(
                graphics,
                Gdiplus::RectF(card.X + 20.0f + static_cast<float>(i) * (presetWidth + presetGap), card.Y + 84.0f, presetWidth, 34.0f),
                presets[i].label,
                settings_->clickSoundPreset == presets[i].preset,
                [this, preset = presets[i].preset]() {
                    settings_->clickSoundPreset = preset;
                    Commit(SettingsDomain::Click);
                });
        }

        const float rowY = card.Y + 132.0f;
        const bool hasFile = !settings_->clickSoundFile.empty();
        const std::wstring fileName = hasFile ? app::FileNameOf(settings_->clickSoundFile) : L"未选择自定义音频";
        auto fileFont = MakeFont(10.6f, false);
        const Gdiplus::RectF chooseRect(card.GetRight() - 20.0f - 66.0f - 8.0f - 116.0f, rowY, 116.0f, 32.0f);
        const Gdiplus::RectF auditionRect(card.GetRight() - 20.0f - 66.0f, rowY, 66.0f, 32.0f);
        draw::Text(graphics, fileName, *fileFont, Gdiplus::RectF(card.X + 20.0f, rowY, chooseRect.X - card.X - 32.0f, 32.0f),
            hasFile ? palette_.text : palette_.subtle);
        Button(graphics, chooseRect, L"选择音频…", ButtonStyle::Secondary, [this]() { ImportSoundDialog(); }, true);
        Button(graphics, auditionRect, L"试听", ButtonStyle::Secondary, [this]() { PreviewSound(false); }, true);

        Slider(
            graphics,
            Gdiplus::RectF(card.X + 20.0f, card.Y + 172.0f, 420.0f, 46.0f),
            L"音量",
            app::Format(L"%d%%", settings_->clickVolumePercent),
            settings_->clickVolumePercent, 0, 100, 1,
            [this](int value) { settings_->clickVolumePercent = value; Commit(SettingsDomain::Click); });
        Button(graphics, Gdiplus::RectF(card.GetRight() - 20.0f - 110.0f - 8.0f - 110.0f, card.Y + 180.0f, 110.0f, 34.0f),
            L"试听左键", ButtonStyle::Secondary, [this]() { PreviewSound(false); }, true);
        Button(graphics, Gdiplus::RectF(card.GetRight() - 20.0f - 110.0f, card.Y + 180.0f, 110.0f, 34.0f),
            L"试听右键", ButtonStyle::Secondary, [this]() { PreviewSound(true); }, true);

        auto noteFont = MakeFont(10.2f, false);
        draw::Text(graphics, L"支持 PCM WAV（8/16 位）与 MP3，最长 15 秒；MP3 会转换为 WAV 保存在本地配置目录。", *noteFont,
            Gdiplus::RectF(card.X + 20.0f, card.Y + 242.0f, innerWidth, 34.0f), palette_.subtle, draw::TextAlign::Near, true);
    }
}

// ---------------------------------------------------------------------------
// Page 4: Timer
// ---------------------------------------------------------------------------

void SettingsWindow::RenderTimerPage(Gdiplus::Graphics& graphics)
{
    const float x = kContentX;
    const float w = kContentWidth;
    const Gdiplus::RectF preview(x, 104.0f, w, 88.0f);
    Card(graphics, preview);
    DrawTimerPreview(graphics, preview);

    ToggleRow(
        graphics,
        Gdiplus::RectF(x + 4.0f, 202.0f, w - 8.0f, 38.0f),
        L"显示计时器浮窗",
        L"关闭后隐藏浮窗，当前计时状态保持不变",
        settings_->timerEnabled,
        [this]() { settings_->timerEnabled = !settings_->timerEnabled; Commit(SettingsDomain::Timer); });

    SectionLabel(graphics, x, 250.0f, L"计时模式");
    const float chipWidth = 164.0f;
    Chip(graphics, Gdiplus::RectF(x, 274.0f, chipWidth, 36.0f), L"正计时", settings_->timerMode == TimerMode::CountUp,
        [this]() { settings_->timerMode = TimerMode::CountUp; Commit(SettingsDomain::Timer); });
    Chip(graphics, Gdiplus::RectF(x + chipWidth + 8.0f, 274.0f, chipWidth, 36.0f), L"倒计时", settings_->timerMode == TimerMode::CountDown,
        [this]() { settings_->timerMode = TimerMode::CountDown; Commit(SettingsDomain::Timer); });
    auto noteFont = MakeFont(10.4f, false);
    draw::Text(graphics, L"倒计时结束会停在 00:00；右键浮窗也可切换模式与标记分段。", *noteFont,
        Gdiplus::RectF(x + chipWidth * 2.0f + 30.0f, 274.0f, w - chipWidth * 2.0f - 30.0f, 36.0f), palette_.subtle);

    Slider(
        graphics,
        Gdiplus::RectF(x, 318.0f, w, 46.0f),
        L"倒计时时长（仅倒计时模式）",
        app::Format(L"%d 分钟", settings_->timerCountdownMinutes),
        settings_->timerCountdownMinutes, 1, 99, 1,
        [this](int value) { settings_->timerCountdownMinutes = ClampCountdownMinutes(value); Commit(SettingsDomain::Timer); });

    ToggleRow(graphics, Gdiplus::RectF(x + 4.0f, 374.0f, w - 8.0f, 42.0f), L"显示小时位",
        L"按 HH:MM:SS 显示；关闭后按 MM:SS 显示", settings_->timerShowHours,
        [this]() { settings_->timerShowHours = !settings_->timerShowHours; Commit(SettingsDomain::Timer); });
    ToggleRow(graphics, Gdiplus::RectF(x + 4.0f, 416.0f, w - 8.0f, 42.0f), L"启动后自动开始计时",
        L"下次启动程序时自动开始", settings_->timerAutoStart,
        [this]() { settings_->timerAutoStart = !settings_->timerAutoStart; Commit(SettingsDomain::Timer); });
    ToggleRow(graphics, Gdiplus::RectF(x + 4.0f, 458.0f, w - 8.0f, 42.0f), L"停止时归零",
        L"暂停计时后自动回到 00:00", settings_->timerResetOnStop,
        [this]() { settings_->timerResetOnStop = !settings_->timerResetOnStop; Commit(SettingsDomain::Timer); });

    Button(graphics, Gdiplus::RectF(x, 512.0f, 170.0f, 36.0f), L"启动 / 暂停计时", ButtonStyle::Primary,
        [this]() { if (host_) host_->ToggleTimerRunning(); });
    Button(graphics, Gdiplus::RectF(x + 182.0f, 512.0f, 120.0f, 36.0f), L"立即归零", ButtonStyle::Secondary,
        [this]() { if (host_) host_->ResetTimer(); });
}

// ---------------------------------------------------------------------------
// Page 5: General
// ---------------------------------------------------------------------------

void SettingsWindow::RenderGeneralPage(Gdiplus::Graphics& graphics)
{
    const float x = kContentX;
    const float w = kContentWidth;
    auto labelFont = MakeFont(13.0f, false);
    auto smallFont = MakeFont(10.6f, false);

    // Startup + hotkey card.
    {
        const Gdiplus::RectF card(x, 104.0f, w, 166.0f);
        Card(graphics, card);
        ToggleRow(
            graphics,
            Gdiplus::RectF(card.X + 10.0f, card.Y + 10.0f, card.Width - 20.0f, 44.0f),
            L"开机启动",
            L"登录 Windows 后自动在托盘运行，可随时关闭",
            settings_->startWithWindows,
            [this]() { settings_->startWithWindows = !settings_->startWithWindows; Commit(SettingsDomain::AutoStart); });
        draw::DrawLine(graphics, card.X + 20.0f, card.Y + 62.0f, card.GetRight() - 20.0f, card.Y + 62.0f, palette_.divider, 1.0f);
        draw::Text(graphics, L"全局快捷键", *labelFont, Gdiplus::RectF(card.X + 20.0f, card.Y + 76.0f, 300.0f, 22.0f), palette_.text);
        draw::Text(graphics, L"用于开关鼠标高亮；点击右侧按钮重新录制", *smallFont,
            Gdiplus::RectF(card.X + 20.0f, card.Y + 99.0f, 380.0f, 18.0f), palette_.muted);
        const std::wstring hotkeyText = capturingHotkey_ ? L"请按下组合键…" : FormatHotkey(settings_->hotkey);
        const int id = Button(
            graphics,
            Gdiplus::RectF(card.GetRight() - 20.0f - 214.0f, card.Y + 86.0f, 214.0f, 38.0f),
            hotkeyText,
            capturingHotkey_ ? ButtonStyle::Primary : ButtonStyle::Secondary,
            [this]() { HandleHotkeyButton(); });
        hotkeyButtonHitId_ = id;
    }

    // Theme card.
    {
        const Gdiplus::RectF card(x, 282.0f, w, 128.0f);
        Card(graphics, card);
        draw::Text(graphics, L"界面主题", *labelFont, Gdiplus::RectF(card.X + 20.0f, card.Y + 14.0f, 300.0f, 22.0f), palette_.text);
        draw::Text(graphics, L"跟随系统在 Win7 上等同浅色；深色主题适合夜间使用", *smallFont,
            Gdiplus::RectF(card.X + 20.0f, card.Y + 37.0f, 500.0f, 18.0f), palette_.muted);
        struct ThemeItem { const wchar_t* label; ThemeMode mode; };
        static const ThemeItem themes[] = {
            {L"跟随系统", ThemeMode::System},
            {L"浅色", ThemeMode::Light},
            {L"深色", ThemeMode::Dark},
        };
        for (int i = 0; i < 3; ++i)
        {
            Chip(
                graphics,
                Gdiplus::RectF(card.X + 20.0f + static_cast<float>(i) * 158.0f, card.Y + 68.0f, 150.0f, 36.0f),
                themes[i].label,
                settings_->theme == themes[i].mode,
                [this, mode = themes[i].mode]() { settings_->theme = mode; Commit(SettingsDomain::Theme); });
        }
    }

    // Config card.
    {
        const Gdiplus::RectF card(x, 422.0f, w, 156.0f);
        Card(graphics, card);
        draw::Text(graphics, L"配置文件", *labelFont, Gdiplus::RectF(card.X + 20.0f, card.Y + 14.0f, 300.0f, 22.0f), palette_.text);
        auto pathFont = MakeFont(10.4f, false);
        const Gdiplus::GraphicsState state = graphics.Save();
        draw::Text(graphics, app::GetConfigPath(), *pathFont,
            Gdiplus::RectF(card.X + 20.0f, card.Y + 38.0f, card.Width - 40.0f, 20.0f), palette_.muted);
        graphics.Restore(state);
        Button(graphics, Gdiplus::RectF(card.X + 20.0f, card.Y + 72.0f, 160.0f, 36.0f), L"打开配置文件夹", ButtonStyle::Secondary,
            [this]() { OpenConfigFolder(); });
        Button(graphics, Gdiplus::RectF(card.X + 192.0f, card.Y + 72.0f, 160.0f, 36.0f), L"重置所有选项", ButtonStyle::Danger,
            [this]() {
                if (capturingHotkey_)
                    StopHotkeyCapture(true);
                if (host_)
                    host_->ResetAllSettings();
                SetStatus(L"已恢复默认设置。");
            });
        draw::Text(graphics, L"重置会恢复所有页面的默认值，并重新应用启动项与快捷键。", *smallFont,
            Gdiplus::RectF(card.X + 20.0f, card.Y + 118.0f, card.Width - 40.0f, 18.0f), palette_.subtle);
    }
}

// ---------------------------------------------------------------------------
// Page 6: About
// ---------------------------------------------------------------------------

void SettingsWindow::RenderAboutPage(Gdiplus::Graphics& graphics)
{
    const float x = kContentX;
    const float w = kContentWidth;
    const app::Rgba accent = AccentColor(*settings_);
    auto titleFont = MakeFont(23.0f, true);
    auto bodyFont = MakeFont(11.4f, false);
    auto smallFont = MakeFont(10.5f, false);
    auto sectionFont = MakeFont(12.2f, true);

    {
        const Gdiplus::RectF card(x, 104.0f, w, 190.0f);
        Card(graphics, card);
        const float logoX = card.X + 62.0f;
        const float logoY = card.Y + 58.0f;
        draw::FillCircle(graphics, logoX, logoY, 30.0f, A(accent, 0.14f));
        draw::StrokeCircle(graphics, logoX, logoY, 18.5f, accent, 4.0f);
        draw::FillCircle(graphics, logoX, logoY, 6.5f, accent);
        draw::Text(graphics, L"ZaYuCursorHalo", *titleFont, Gdiplus::RectF(card.X + 108.0f, card.Y + 22.0f, 460.0f, 36.0f), palette_.text);
        draw::Text(graphics, L"版本 1.0.0  ·  Windows 7 SP1 x86 原生应用", *smallFont,
            Gdiplus::RectF(card.X + 110.0f, card.Y + 62.0f, 500.0f, 18.0f), palette_.muted);
        draw::Text(graphics, L"为 Windows 7 重写的鼠标高亮、按键显示、鼠标拖尾与点击反馈工具。只使用 Win32 与 GDI+，离线运行，无需管理员权限。", *bodyFont,
            Gdiplus::RectF(card.X + 110.0f, card.Y + 88.0f, card.Width - 140.0f, 44.0f), palette_.text, draw::TextAlign::Near, true);
        draw::Text(graphics, L"制作：three-lei × DeepSeek  ·  MIT License", *smallFont,
            Gdiplus::RectF(card.X + 110.0f, card.Y + 148.0f, 500.0f, 18.0f), AccentInk(accent, palette_, dark_));
    }

    {
        const Gdiplus::RectF card(x, 306.0f, w, 150.0f);
        Card(graphics, card);
        draw::Text(graphics, L"项目链接", *sectionFont, Gdiplus::RectF(card.X + 20.0f, card.Y + 14.0f, 300.0f, 20.0f), palette_.text);
        const float innerWidth = card.Width - 40.0f;
        const float gap = 10.0f;
        const float buttonWidth = (innerWidth - gap * 3.0f) / 4.0f;
        Button(graphics, Gdiplus::RectF(card.X + 20.0f, card.Y + 48.0f, buttonWidth, 36.0f), L"GitHub 仓库", ButtonStyle::Primary,
            [this]() { OpenUrl(app::kRepositoryUrl); });
        Button(graphics, Gdiplus::RectF(card.X + 20.0f + (buttonWidth + gap), card.Y + 48.0f, buttonWidth, 36.0f), L"Releases", ButtonStyle::Secondary,
            [this]() { OpenUrl(app::kReleasesUrl); });
        Button(graphics, Gdiplus::RectF(card.X + 20.0f + (buttonWidth + gap) * 2.0f, card.Y + 48.0f, buttonWidth, 36.0f), L"哔哩哔哩", ButtonStyle::Secondary,
            [this]() { OpenUrl(app::kBilibiliUrl); });
        Button(graphics, Gdiplus::RectF(card.X + 20.0f + (buttonWidth + gap) * 3.0f, card.Y + 48.0f, buttonWidth, 36.0f), L"复制仓库地址", ButtonStyle::Secondary,
            [this]() { CopyRepositoryUrl(); });
        draw::Text(graphics, L"github.com/Three-LEI/ZaYuCursorHalo", *smallFont,
            Gdiplus::RectF(card.X + 20.0f, card.Y + 102.0f, innerWidth, 18.0f), palette_.muted);
    }

    {
        const Gdiplus::RectF card(x, 468.0f, w, 142.0f);
        Card(graphics, card);
        draw::Text(graphics, L"Win7 兼容与依赖", *sectionFont, Gdiplus::RectF(card.X + 20.0f, card.Y + 14.0f, 300.0f, 20.0f), palette_.text);
        const wchar_t* lines[] = {
            L"· x86 · /MT 静态运行库 · /SUBSYSTEM:WINDOWS,6.01 · MSVC v141",
            L"· 仅依赖系统自带的 Win32、GDI+ 与多媒体组件；无 .NET / Electron / WebView2 / VC++ 运行库",
            L"· 真机 Windows 7 SP1 的验证状态以 Release Notes 为准",
            L"· 第三方组件：minimp3（CC0 1.0）与 DSEG7 Modern 字体（SIL OFL 1.1）",
        };
        for (int i = 0; i < 4; ++i)
        {
            draw::Text(graphics, lines[i], *smallFont,
                Gdiplus::RectF(card.X + 20.0f, card.Y + 38.0f + static_cast<float>(i) * 22.0f, card.Width - 40.0f, 18.0f),
                palette_.muted);
        }
    }
}
