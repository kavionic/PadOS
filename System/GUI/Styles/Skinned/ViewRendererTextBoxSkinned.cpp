// This file is part of PadOS.
//
// Copyright (c) 2026 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////

#include <algorithm>

#include <GUI/Style/ViewRendererContext.h>
#include <GUI/Style/ViewStyleTextBox.h>
#include <GUI/Styles/Skinned/SkinnedImage.h>
#include <GUI/Styles/Skinned/ViewRendererTextBoxSkinned.h>
#include <System/ExceptionHandling.h>

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PViewRendererTextBoxSkinned::PViewRendererTextBoxSkinned(const PTextBoxSkin& skin) : m_TextBoxSkin(skin)
{
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

Ptr<PtrTarget> PViewRendererTextBoxSkinned::Setup(PView& target) const
{
    Ptr<PViewRendererContext<PViewStyleTextBox>> context = ptr_new<PViewRendererContext<PViewStyleTextBox>>(target);
    target.SetBrush(PBrush::zero);
    target.SetDrawingMode(PDrawingMode::Copy);
    target.SetDrawingBrushColorTransform(PColorTransform::identity);
    UpdateAppearance(target, context->GetTarget().GetTextBoxStyleData());
    return context;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PViewRendererTextBoxSkinned::Paint(PView& target, const PRect& frame, const PRect& updateRect, PtrTarget* context) const
{
    const PDrawingMode previousMode = target.GetDrawingMode();
    PScopeExit restoreMode([&target, previousMode] { target.SetDrawingMode(previousMode); });
    target.SetBackgroundBrushOrigin(frame.TopLeft());
    target.SetDrawingMode(PDrawingMode::Copy);
    target.EraseRect(frame);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PViewRendererTextBoxSkinned::GetPreferredSize(const PView& target, PPoint* minSize, PPoint* maxSize, PtrTarget* context) const
{
    const PTextBoxStyleData& data = static_cast<PViewRendererContext<PViewStyleTextBox>*>(context)->GetTarget().GetTextBoxStyleData();
    *minSize = GetSizeForContent(target, data.EditorSize, context);
    *maxSize = *minSize;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PViewRendererTextBoxSkinned::PropertyChanged(PView& target, PTextBoxProperties properties, PtrTarget* context) const
{
    const PTextBoxProperties appearanceProperties(PTextBoxProperty::ReadOnly, PTextBoxProperty::RaisedFrame, PTextBoxProperty::Enabled);
    if (properties.HasAny(appearanceProperties))
    {
        const PTextBoxStyleData& data = static_cast<PViewRendererContext<PViewStyleTextBox>*>(context)->GetTarget().GetTextBoxStyleData();
        UpdateAppearance(target, data);
    }
    if (properties.Has(PTextBoxProperty::EditorSize)) {
        target.PreferredSizeChanged();
    }
    if (properties != PTextBoxProperty::EditorSize) {
        target.Invalidate(properties.HasAny(appearanceProperties));
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PRect PViewRendererTextBoxSkinned::GetEditorFrame(const PView& target, PtrTarget* context) const
{
    return PInsetSkinnedFrame(target.GetBounds(), m_TextBoxSkin.EditorInsets);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PPoint PViewRendererTextBoxSkinned::GetSizeForContent(const PView& target, const PPoint& contentSize, PtrTarget* context) const
{
    const PRect& insets = m_TextBoxSkin.EditorInsets;
    return PPoint(
        std::max(m_TextBoxSkin.MinimumSize.x, contentSize.x + insets.left + insets.right),
        std::max(m_TextBoxSkin.MinimumSize.y, contentSize.y + insets.top + insets.bottom));
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PViewRendererTextBoxSkinned::UpdateAppearance(PView& target, const PTextBoxStyleData& data) const
{
    const PTextBoxSkinState state = data.IsReadOnly ? PTextBoxSkinState::ReadOnly : PTextBoxSkinState::Normal;
    const size_t stateIndex = std::to_underlying(state);
    const PBrush& background = data.HasRaisedFrame ? m_TextBoxSkin.RaisedStates[stateIndex] : m_TextBoxSkin.States[stateIndex];
    UpdateStateTransforms(target, data);
    target.SetBackgroundBrush(background);
    target.SetBackgroundBrushOrigin(target.GetBounds().TopLeft());
}
