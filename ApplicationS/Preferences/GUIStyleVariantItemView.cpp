// This file is part of PadOS.
//
// Copyright (c) 2026 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////

#include <utility>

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

GUIStyleVariantItemView::GUIStyleVariantItemView() : PView(PString::zero, PViewFlag::WillDraw | PViewFlag::FullUpdateOnResize)
{
    PViewFactory::Get().LoadView(ptr_tmp_cast(this), "Preferences/GUIStyleVariantItemView.xml");
    FindChild("content", m_ContentView);
    FindChild("preview", m_PreviewView);
    FindChild("name", m_NameView);
    if (m_ContentView == nullptr || m_PreviewView == nullptr || m_NameView == nullptr) {
        PERROR_THROW_CODE_WHAT(PErrorCode::INVAL, "Failed to load GUI style list item layout");
    }
    OnStyleChanged();
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void GUIStyleVariantItemView::OnStyleChanged()
{
    PView::OnStyleChanged();
    UpdateAppearance();
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void GUIStyleVariantItemView::OnPaint(const PRect& updateRect)
{
    DrawElement(PGUIElementID::Item, updateRect, m_ElementStates);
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
    UpdateSelection(isSelected, isHighlighted);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void GUIStyleVariantItemView::UpdateSelection(bool isSelected, bool isHighlighted)
{
    m_ElementStates = PGUIElementStates::zero;
    if (isSelected) {
        m_ElementStates |= PGUIElementState::Selected;
    }
    if (isHighlighted) {
        m_ElementStates |= PGUIElementState::Pressed;
    }
    UpdateAppearance();
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void GUIStyleVariantItemView::UpdateAppearance()
{
    const PGUIElementAppearance appearance = GetElementAppearance(PGUIElementID::Item, m_ElementStates);
    SetBackgroundBrush(appearance.Background);
    SetBackgroundBrushOrigin(GetBounds().TopLeft());
    if (m_ContentView->GetBorders() != appearance.ContentInsets) {
        m_ContentView->SetBorders(appearance.ContentInsets);
    }
    m_NameView->SetTextColor(appearance.Foreground);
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
