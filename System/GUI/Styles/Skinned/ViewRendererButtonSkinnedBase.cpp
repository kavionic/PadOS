// This file is part of PadOS.
//
// Copyright (c) 2026 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////

#include <algorithm>
#include <cmath>

#include <GUI/Styles/Skinned/ViewRendererButtonSkinnedBase.h>
#include <System/ExceptionHandling.h>

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

Ptr<PtrTarget> PViewRendererButtonSkinnedBase::Setup(PView& target, bool usesViewBackground)
{
    Ptr<Context> context = ptr_new<Context>(target);
    UpdateColorTransforms(target, context->GetTarget().IsButtonEnabled(), context->GetTarget().GetButtonStyleData(), usesViewBackground);
    return context;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PViewRendererButtonSkinnedBase::PropertyChanged(PView& target, PButtonProperties properties, PtrTarget* context, bool usesViewBackground)
{
    const Context& renderContext = *static_cast<Context*>(context);
    UpdateColorTransforms(target, renderContext.GetTarget().IsButtonEnabled(), renderContext.GetTarget().GetButtonStyleData(), usesViewBackground);
    if (properties.HasAny(PButtonProperties(PButtonProperty::Label, PButtonProperty::Font))) {
        static_cast<Context*>(context)->IsLabelSizeValid = false;
    }
    const PButtonProperties appearanceProperties(PButtonProperty::Enabled, PButtonProperty::Pressed, PButtonProperty::Checked, PButtonProperty::Hovered);
    target.Invalidate(properties.HasAny(appearanceProperties));
    if (properties.HasAny(PButtonProperties(PButtonProperty::Label, PButtonProperty::Font, PButtonProperty::LabelAlignment))) {
        target.PreferredSizeChanged();
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PViewRendererButtonSkinnedBase::UpdateColorTransforms(PView& target, bool isEnabled, const PButtonStyleData& data, bool usesViewBackground)
{
    const PGUIStyle& style = *target.GetStyle();
    const PColorTransform* foreground = &PColorTransform::identity;
    const PColorTransform* background = &PColorTransform::identity;
    if (!isEnabled)
    {
        foreground = &style.GetColorTransform(PGUIColorTransformID::ForegroundDisabled);
        background = &style.GetColorTransform(PGUIColorTransformID::BackgroundDisabled);
    }
    else if (data.IsPointerOver && !data.IsPressed)
    {
        foreground = &style.GetColorTransform(PGUIColorTransformID::ForegroundHovered);
        background = &style.GetColorTransform(PGUIColorTransformID::BackgroundHovered);
    }
    target.SetColorTransform(*foreground);
    target.SetDrawingBrushColorTransform(usesViewBackground ? PColorTransform::identity : *background);
    target.SetBackgroundColorTransform(usesViewBackground ? *background : PColorTransform::identity);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PGUIColorID PViewRendererButtonSkinnedBase::GetBaseLabelColorID(const std::array<PGUIColorID, 8>& colors, bool isEnabled, const PButtonStyleData& data)
{
    const size_t state = (isEnabled && data.IsPressed) ? 2 : 0;
    return colors[state + (data.IsChecked ? colors.size() / 2 : 0)];
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PViewRendererButtonSkinnedBase::UpdateMetrics(const PView& target, const PButtonStyleData& data, Context& context)
{
    if (!context.IsLabelSizeValid)
    {
        context.LabelSize.x = target.GetStringWidth(data.Label);
        const PFontHeight fontHeight = target.GetFontHeight();
        context.LabelSize.y = fontHeight.descender + fontHeight.ascender + fontHeight.line_gap;
        context.IsLabelSizeValid = true;
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PButtonSkinState PViewRendererButtonSkinnedBase::GetButtonState(bool isEnabled, const PButtonStyleData& data)
{
    return (isEnabled && data.IsPressed) ? PButtonSkinState::Pressed : PButtonSkinState::Normal;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PViewRendererButtonSkinnedBase::PaintIndicatorButton(
    PView& target,
    const PRect& frame,
    bool isEnabled,
    const PButtonStyleData& data,
    const PButtonIndicatorSkin& skin,
    const PPoint& indicatorPosition,
    const PPoint& labelPosition,
    bool labelOverlapsIndicator,
    PGUIColorID labelColorID)
{
    UpdateColorTransforms(target, isEnabled, data, false);
    const PButtonSkinState state = GetButtonState(isEnabled, data);
    const PButtonSkinAppearance& appearance = data.IsChecked ? skin.CheckedStates[std::to_underlying(state)] : skin.States[std::to_underlying(state)];
    const PBrush& normal = skin.States[std::to_underlying(PButtonSkinState::Normal)].Background;
    const PBrush& brush = (appearance.Background.IsValid()) ? appearance.Background : normal;
    target.SetBackgroundBrush(PBrush::zero);
    target.SetBrush(PBrush::zero);
    target.SetFgColor(target.GetStyle()->GetColor(labelColorID));
    target.SetBrushOrigin(indicatorPosition);
    const PDrawingMode previousMode = target.GetDrawingMode();
    PScopeExit restoreMode([&target, previousMode] { target.SetDrawingMode(previousMode); });
    target.SetDrawingMode(PDrawingMode::Copy);
    const PRect indicatorFrame(indicatorPosition, indicatorPosition + PPoint(skin.Size));
    if (labelOverlapsIndicator)
    {
        PaintOverlappingIndicator(target, frame, data.Label, labelPosition, indicatorFrame, brush);
    }
    else
    {
        target.DrawString(data.Label, labelPosition, frame);
        target.FillRect(indicatorFrame, brush);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PViewRendererButtonSkinnedBase::PaintOverlappingIndicator(
    PView& target,
    const PRect& frame,
    const PString& label,
    const PPoint& labelPosition,
    const PRect& indicatorFrame,
    PBrush brush)
{
    const PPoint scrollOffset = target.GetScrollOffset();
    const PIRect paintFrame = PIRect(frame + scrollOffset) & PIRect(target.GetNormalizedBounds());
    if (!paintFrame.IsValid()) {
        return;
    }
    const PIRect imageFrame(indicatorFrame + scrollOffset);
    const Ptr<const PRegion> previousRegion = target.GetDrawingRegion();
    Ptr<PRegion> outside = (previousRegion != nullptr) ? ptr_new<PRegion>(*previousRegion, paintFrame, false) : ptr_new<PRegion>(paintFrame);
    const Ptr<const PRegion> inside = ptr_new<PRegion>(*outside, imageFrame, false);
    outside->Exclude(imageFrame);
    PScopeExit restoreRegion([&target, previousRegion] { target.SetDrawingRegion(previousRegion); });

    // Composite text against the image only within its bounds; image brushes repeat.
    target.SetDrawingRegion(outside);
    target.DrawString(label, labelPosition, frame);
    target.SetDrawingRegion(inside);
    target.DrawString(std::move(brush), label, labelPosition, frame);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

float PViewRendererButtonSkinnedBase::GetSpacedExtent(float firstSize, float secondSize, float spacing)
{
    return std::max({firstSize, secondSize, firstSize + spacing + secondSize, -spacing});
}
