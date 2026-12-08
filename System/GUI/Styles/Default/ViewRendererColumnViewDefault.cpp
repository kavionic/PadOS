// This file is part of PadOS.
//
// Copyright (c) 2026 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////

#include <algorithm>
#include <cmath>

#include <GUI/Style/ViewRendererContext.h>
#include <GUI/Style/ViewStyleColumnView.h>
#include <GUI/Styles/Default/ViewRendererColumnViewDefault.h>
#include <System/ExceptionHandling.h>

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

Ptr<PtrTarget> PViewRendererColumnViewDefault::Setup(PView& target) const
{
    Ptr<PtrTarget> context = ptr_new<PViewRendererContext<PViewStyleColumnView>>(target);
    target.SetBackgroundBrush(target.GetStyle()->GetBrush(PGUIColorID::TextBoxBackgroundNormal));
    return context;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PViewRendererColumnViewDefault::Paint(PView& target, const PRect& frame, const PRect& updateRect, PtrTarget* context) const
{
    target.EraseRect(updateRect);
    target.GetStyle()->DrawFrame(target, frame, PGUIFrameStyle::Recessed, PGUIFrameMode::Transparent);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PViewRendererColumnViewDefault::GetPreferredSize(const PView& target, PPoint* minSize, PPoint* maxSize, PtrTarget* context) const
{
    const PColumnViewStyleData&     data            = static_cast<PViewRendererContext<PViewStyleColumnView>*>(context)->GetTarget().GetColumnViewStyleData();
    const PColumnViewStyleMetrics   metrics         = GetMetrics(target, context);
    const PFontHeight               fontHeight      = target.GetFontHeight();
    const float                     rowHeight       = std::ceil(
        fontHeight.ascender + fontHeight.descender + metrics.CellPadding.top + metrics.CellPadding.bottom);
    const float                     headerHeight    = data.ShowHeader ? metrics.HeaderHeight : 0.0f;
    *minSize = PPoint(80.0f, metrics.FrameInsets.top + metrics.FrameInsets.bottom + headerHeight + rowHeight);
    *maxSize = PPoint(LAYOUT_MAX_SIZE);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PColumnViewStyleMetrics PViewRendererColumnViewDefault::GetMetrics(const PView& target, PtrTarget* context) const
{
    PColumnViewStyleMetrics metrics;
    metrics.FrameInsets = target.GetStyle()->GetFrameInsets(PGUIFrameStyle::Recessed, PGUIFrameMode::Transparent);
    const PFontHeight fontHeight = target.GetFontHeight();
    const float textHeight = fontHeight.ascender + fontHeight.descender + metrics.CellPadding.top + metrics.CellPadding.bottom;
    metrics.HeaderHeight = std::ceil(std::max(metrics.HeaderHeight, textHeight));
    return metrics;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PViewRendererColumnViewDefault::PaintHeader(PView& headerTarget, const PView& target, const PRect& updateRect, PtrTarget* context) const
{
    const PColumnViewStyleData&     data        = static_cast<PViewRendererContext<PViewStyleColumnView>*>(context)->GetTarget().GetColumnViewStyleData();
    const PColumnViewStyleMetrics   metrics     = GetMetrics(target, context);
    const PGUIStyle&                style       = *target.GetStyle();
    const PBrush                    background  = style.GetBrush(PGUIColorID::Background);
    const PColor                    foreground  = style.GetColor(PGUIColorID::Foreground);
    PColor                          separator   = style.GetColor(PGUIColorID::FrameBorder);
    if (!data.IsEnabled) {
        separator = style.GetColorTransform(PGUIColorTransformID::ForegroundDisabled).Transform(separator);
    }
    const PColorTransform previousTransform = headerTarget.GetDrawingBrushColorTransform();
    const PPoint previousOrigin = headerTarget.GetDrawingBrushOrigin();
    PScopeExit restoreTransform([&headerTarget, previousTransform, previousOrigin]
    {
        headerTarget.SetDrawingBrushColorTransform(previousTransform);
        headerTarget.SetBrushOrigin(previousOrigin);
    });
    headerTarget.SetDrawingMode(PDrawingMode::Copy);
    const PRect bounds = headerTarget.GetBounds();
    const PColorTransform normalTransform = data.IsEnabled ? PColorTransform::identity : style.GetColorTransform(PGUIColorTransformID::BackgroundDisabled);
    const PRect leadingFrame = PRect(bounds.left, bounds.top, std::min(0.0f, bounds.right), bounds.bottom) & updateRect;
    if (leadingFrame.IsValid())
    {
        headerTarget.SetBrushOrigin(bounds.TopLeft());
        headerTarget.SetDrawingBrushColorTransform(normalTransform);
        headerTarget.FillRect(leadingFrame, background);
    }
    float position = 0.0f;
    for (const PColumnViewColumn& column : data.Columns)
    {
        const PRect frame(position, bounds.top, position + column.Width, bounds.bottom);
        position = frame.right;
        if (frame.left >= updateRect.right) {
            break;
        }
        if (frame.right <= updateRect.left) {
            continue;
        }
        PColor          textColor = foreground;
        PColorTransform backgroundTransform;
        if (column.Identifier == data.PressedColumn)
        {
            backgroundTransform = style.GetColorTransform(PGUIColorTransformID::BackgroundPressed);
            textColor = style.GetColorTransform(PGUIColorTransformID::ForegroundPressed).Transform(textColor);
        }
        else if (column.Identifier == data.HoveredColumn)
        {
            backgroundTransform = style.GetColorTransform(PGUIColorTransformID::BackgroundHovered);
            textColor = style.GetColorTransform(PGUIColorTransformID::ForegroundHovered).Transform(textColor);
        }
        if (!data.IsEnabled)
        {
            backgroundTransform = style.GetColorTransform(PGUIColorTransformID::BackgroundDisabled) * backgroundTransform;
            textColor = style.GetColorTransform(PGUIColorTransformID::ForegroundDisabled).Transform(textColor);
        }
        headerTarget.SetBrushOrigin(frame.TopLeft());
        headerTarget.SetDrawingBrushColorTransform(backgroundTransform);
        headerTarget.SetFgColor(textColor);
        DrawHeaderLabel(headerTarget, column, frame, metrics.CellPadding, background, column.Identifier == data.SortColumn, data.SortAscending);
        headerTarget.FillRect(PRect(frame.right - 1.0f, frame.top, frame.right, frame.bottom), separator);
    }
    const PRect trailingFrame = PRect(position, bounds.top, bounds.right, bounds.bottom) & updateRect;
    if (trailingFrame.IsValid())
    {
        headerTarget.SetBrushOrigin(bounds.TopLeft());
        headerTarget.SetDrawingBrushColorTransform(normalTransform);
        headerTarget.FillRect(trailingFrame, background);
    }
    headerTarget.FillRect(PRect(bounds.left, bounds.bottom - 1.0f, bounds.right, bounds.bottom), separator);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PViewRendererColumnViewDefault::PaintRow(
    PView& rowTarget,
    const PView& target,
    const PRect& updateRect,
    bool selected,
    bool highlighted,
    PtrTarget* context) const
{
    const PColumnViewStyleData& data    = static_cast<PViewRendererContext<PViewStyleColumnView>*>(context)->GetTarget().GetColumnViewStyleData();
    const PGUIStyle&            style   = *target.GetStyle();
    PColorTransform             backgroundTransform;
    if (selected) {
        backgroundTransform = style.GetColorTransform(PGUIColorTransformID::BackgroundSelected);
    }
    if (highlighted) {
        backgroundTransform = style.GetColorTransform(PGUIColorTransformID::BackgroundHovered) * backgroundTransform;
    }
    if (!data.IsEnabled) {
        backgroundTransform = style.GetColorTransform(PGUIColorTransformID::BackgroundDisabled) * backgroundTransform;
    }
    // Text with no explicit brush resolves this same background, including state effects.
    rowTarget.SetBackgroundBrush(style.GetBrush(PGUIColorID::TextBoxBackgroundNormal));
    rowTarget.SetBackgroundColorTransform(backgroundTransform);
    rowTarget.SetBackgroundBrushOrigin(rowTarget.GetBounds().TopLeft());
    const PColumnViewStyleMetrics   metrics         = GetMetrics(target, context);
    const float                     rightPadding    = std::max(metrics.CellPadding.right, data.ShowColumnSeparators ? 1.0f : 0.0f);
    PColor                          separator       = style.GetColor(PGUIColorID::FrameBorder);
    if (!data.IsEnabled) {
        separator = style.GetColorTransform(PGUIColorTransformID::ForegroundDisabled).Transform(separator);
    }
    float position = 0.0f;
    for (const PColumnViewColumn& column : data.Columns)
    {
        const float right = position + column.Width;
        const float textRight = std::max(position, right - rightPadding);
        // Copy-mode text paints the cell through textRight, including its left padding.
        const PRect paddingFrame = PRect(textRight, updateRect.top, right, updateRect.bottom) & updateRect;
        if (paddingFrame.IsValid()) {
            rowTarget.EraseRect(paddingFrame);
        }
        if (data.ShowColumnSeparators)
        {
            const PRect separatorFrame = PRect(right - 1.0f, updateRect.top, right, updateRect.bottom) & updateRect;
            if (separatorFrame.IsValid()) {
                rowTarget.FillRect(separatorFrame, separator);
            }
        }
        position = right;
        if (position >= updateRect.right) {
            break;
        }
    }
    const PRect trailingFrame = PRect(position, updateRect.top, rowTarget.GetBounds().right, updateRect.bottom) & updateRect;
    if (trailingFrame.IsValid()) {
        rowTarget.EraseRect(trailingFrame);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PColor PViewRendererColumnViewDefault::GetRowForeground(const PView& target, bool selected, bool highlighted, PtrTarget* context) const
{
    const PGUIStyle&    style       = *target.GetStyle();
    PColor              foreground  = style.GetColor(PGUIColorID::TextBoxTextNormal);
    if (selected) {
        foreground = style.GetColorTransform(PGUIColorTransformID::ForegroundSelected).Transform(foreground);
    }
    if (highlighted) {
        foreground = style.GetColorTransform(PGUIColorTransformID::ForegroundHovered).Transform(foreground);
    }
    const PColumnViewStyleData& data = static_cast<PViewRendererContext<PViewStyleColumnView>*>(context)->GetTarget().GetColumnViewStyleData();
    if (!data.IsEnabled) {
        foreground = style.GetColorTransform(PGUIColorTransformID::ForegroundDisabled).Transform(foreground);
    }
    return foreground;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PViewRendererColumnViewDefault::DrawHeaderLabel(
    PView& target,
    const PColumnViewColumn& column,
    const PRect& frame,
    const PRect& padding,
    const PBrush& background,
    bool sorted,
    bool ascending)
{
    const PFontHeight fontHeight = target.GetFontHeight();
    const float textRight = std::max(frame.left, frame.right - std::max(padding.right, 1.0f) - (sorted ? SORT_INDICATOR_WIDTH : 0.0f));
    const float textLeft = std::min(frame.left + padding.left, textRight);
    const float availableWidth = std::max(0.0f, textRight - textLeft);
    const float textWidth = std::min(target.GetStringWidth(column.Title), availableWidth);
    float position = textLeft;
    if (column.Alignment == PAlignment::Right) {
        position = textRight - textWidth;
    } else if (column.Alignment == PAlignment::Center) {
        position += std::floor((availableWidth - textWidth) * 0.5f);
    }
    const float baseline = std::round(frame.top + (frame.Height() - fontHeight.ascender - fontHeight.descender) * 0.5f + fontHeight.ascender);
    target.DrawString(background, column.Title, PPoint(position, baseline), PRect(frame.left, frame.top, textRight, frame.bottom), false);
    target.FillRect(PRect(textRight, frame.top, frame.right, frame.bottom), background);
    if (sorted && frame.Width() >= padding.left + padding.right + SORT_INDICATOR_WIDTH)
    {
        const float center = frame.right - padding.right - SORT_INDICATOR_WIDTH * 0.5f;
        const float top = std::floor((frame.top + frame.bottom) * 0.5f) - 2.0f;
        for (size_t i = 0; i < 4; ++i)
        {
            const float halfWidth = float(i);
            const float positionY = top + (ascending ? float(i) : 3.0f - float(i));
            target.DrawLine(PPoint(center - halfWidth, positionY), PPoint(center + halfWidth, positionY));
        }
    }
}
