// This file is part of PadOS.
//
// Copyright (c) 2026 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////

#include <utility>

#include <App/Application.h>
#include <GUI/Style/GUIStyle.h>
#include <GUI/ViewFactory.h>
#include <Storage/Path.h>
#include <System/ExceptionHandling.h>

#include "GUIStyleVariantItemView.h"

namespace guistylepreferences
{

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

GUIStyleVariantItemView::GUIStyleVariantItemView()
    : PView(
        PString::zero,
        PViewFlag::WillDraw | PViewFlag::FullUpdateOnResize | PViewFlag::IgnoreParentColorTransform | PViewFlag::IgnoreParentDrawingBrushColorTransform)
{
    PViewFactory::Get().LoadView(ptr_tmp_cast(this), "Preferences/GUIStyleVariantItemView.xml");
    FindChild("ContentView", m_ContentView);
    FindChild("PreviewView", m_PreviewView);
    FindChild("NameView", m_NameView);
    FindChild("ActiveMarkerView", m_ActiveMarkerView);
    if (m_ContentView == nullptr || m_PreviewView == nullptr || m_NameView == nullptr || m_ActiveMarkerView == nullptr) {
        PERROR_THROW_CODE_WHAT(PErrorCode::INVAL, "Failed to load GUI style list item layout");
    }
    // Loaded style names are finalized after OnStyleChanged() callbacks.
    GetApplication()->SignalGUIStyleChanged.Connect(this, &GUIStyleVariantItemView::UpdateActiveMarker);
    OnStyleChanged();
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void GUIStyleVariantItemView::OnStyleChanged()
{
    PView::OnStyleChanged();
    const PGUIStyle& style = *GetStyle();
    SetBackgroundBrush(PBrush::zero);
    m_ContentView->SetBackgroundBrush(PBrush(style.GetColor(PGUIColorID::Background), GetApplication()));
    m_ContentView->SetBorders(GetFrameInsets(PGUIFrameStyle::Raised, PGUIFrameMode::Transparent));
    m_NameView->SetTextColor(style.GetColor(PGUIColorID::Foreground));
    UpdateActiveMarker();
    UpdateAppearance();
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void GUIStyleVariantItemView::OnPaint(const PRect&)
{
    DrawFrame(GetBounds(), PGUIFrameStyle::Raised, PGUIFrameMode::Transparent);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void GUIStyleVariantItemView::AttachedToScreen()
{
    PView::AttachedToScreen();
    UpdatePreview();
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void GUIStyleVariantItemView::DetachedFromScreen()
{
    m_PreviewView->ClearBitmap();
    PView::DetachedFromScreen();
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void GUIStyleVariantItemView::SetData(Ptr<const GUIStyleVariantItemData> item, bool isSelected, bool isHighlighted)
{
    m_Item = std::move(item);
    m_PreviewView->ClearBitmap();
    m_NameView->SetText((m_Item != nullptr) ? m_Item->Variant.DisplayName : PString::zero);
    UpdatePreview();
    UpdateActiveMarker();
    UpdateSelection(isSelected, isHighlighted);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void GUIStyleVariantItemView::UpdateSelection(bool isSelected, bool isHighlighted)
{
    m_IsSelected = isSelected;
    m_IsHighlighted = isHighlighted;
    UpdateAppearance();
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void GUIStyleVariantItemView::UpdateActiveMarker()
{
    const PApplication* application = GetApplication();
    const bool isActive = m_Item != nullptr && m_Item->StyleName == application->GetGUIStyleName()
        && m_Item->Variant.Name == application->GetGUIStyleVariant();
    const PString marker = isActive ? "✓" : PString::zero;
    if (m_ActiveMarkerView->GetText() != marker) {
        m_ActiveMarkerView->SetText(marker);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void GUIStyleVariantItemView::UpdateAppearance()
{
    const PGUIStyle& style = *GetStyle();
    PColorTransform foreground = PColorTransform::identity;
    PColorTransform background = style.GetColorTransform(PGUIColorTransformID::BackgroundL2);
    if (m_IsSelected)
    {
        foreground = style.GetColorTransform(PGUIColorTransformID::ForegroundSelected);
        background = style.GetColorTransform(PGUIColorTransformID::BackgroundSelected) * background;
    }
    if (m_IsHighlighted)
    {
        foreground = style.GetColorTransform(PGUIColorTransformID::ForegroundPressed) * foreground;
        background = style.GetColorTransform(PGUIColorTransformID::BackgroundPressed) * background;
    }
    SetColorTransform(background);
    SetDrawingBrushColorTransform(background);
    m_ContentView->SetColorTransform(foreground);
    m_ContentView->SetBackgroundColorTransform(background);
    Invalidate(true);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void GUIStyleVariantItemView::UpdatePreview()
{
    if (HasFlags(PViewFlag::IsAttachedToScreen) && m_Item != nullptr && !m_Item->Variant.PreviewPath.empty()) {
        m_PreviewView->LoadBitmap(PPath(m_Item->Variant.PreviewPath));
    }
}

} // namespace guistylepreferences
