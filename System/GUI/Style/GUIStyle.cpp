// This file is part of PadOS.
//
// Copyright (c) 2026 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////

#include <cassert>

#include <App/Application.h>
#include <GUI/Style/GUIStyle.h>
#include <GUI/Style/ViewRenderer.h>
#include <GUI/Styles/Default/ViewRendererButtonDefault.h>
#include <GUI/Styles/Default/ViewRendererCheckBoxDefault.h>
#include <GUI/Styles/Default/ViewRendererColumnViewDefault.h>
#include <GUI/Styles/Default/ViewRendererDropdownMenuDefault.h>
#include <GUI/Styles/Default/ViewRendererDropdownMenuPopupDefault.h>
#include <GUI/Styles/Default/ViewRendererDropdownMenuPopupFrameDefault.h>
#include <GUI/Styles/Default/ViewRendererGroupViewDefault.h>
#include <GUI/Styles/Default/ViewRendererProgressBarDefault.h>
#include <GUI/Styles/Default/ViewRendererRadioButtonDefault.h>
#include <GUI/Styles/Default/ViewRendererScrollBarDefault.h>
#include <GUI/Styles/Default/ViewRendererSliderDefault.h>
#include <GUI/Styles/Default/ViewRendererTabViewDefault.h>
#include <GUI/Styles/Default/ViewRendererTextBoxDefault.h>
#include <GUI/View.h>
#include <System/ExceptionHandling.h>

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PGUIStyle::PGUIStyle(PApplication* application) : m_Application(ptr_weak_cast((application != nullptr) ? application : PApplication::GetCurrentApplication()))
{
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PBrush PGUIStyle::GetBrush(PGUIColorID colorID) const
{
    const size_t index = std::to_underlying(colorID);
    if (index >= m_Brushes.size()) {
        PERROR_THROW_CODE(PErrorCode::INVAL);
    }
    PApplication* application = ptr_raw_pointer_cast(m_Application);
    if (application == nullptr) {
        PERROR_THROW_CODE(PErrorCode::NOENT);
    }
    assert(!application->IsRunning() || application->GetMutex().IsLocked());
    PBrush& brush = m_Brushes[index];
    if (!brush.IsValid()) {
        brush = PBrush(GetColor(colorID), application);
    }
    return brush;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PRect PGUIStyle::GetFrameInsets(PGUIFrameStyle frameStyle, PGUIFrameMode mode) const
{
    if (std::to_underlying(frameStyle) >= std::to_underlying(PGUIFrameStyle::Count)
        || std::to_underlying(mode) >= std::to_underlying(PGUIFrameMode::Count)) {
        PERROR_THROW_CODE(PErrorCode::INVAL);
    }
    return PRect((frameStyle == PGUIFrameStyle::Flat) ? 1.0f : 2.0f);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PGUIStyle::DrawFrame(PView& target, const PRect& frame, PGUIFrameStyle frameStyle, PGUIFrameMode mode) const
{
    const PRect insets = PGUIStyle::GetFrameInsets(frameStyle, mode);
    PRect border = frame.GetFloored();
    if (!border.IsValid()) {
        return;
    }
    const PColor highlight = GetColor(PGUIColorID::BevelHighlight);
    const PColor light = GetColor(PGUIColorID::BevelLight);
    const PColor dark = GetColor(PGUIColorID::BevelDark);
    const PColor shadow = GetColor(PGUIColorID::BevelShadow);
    std::array<PColor, 2> upperColors = {light, highlight};
    std::array<PColor, 2> lowerColors = {dark, shadow};
    if (frameStyle == PGUIFrameStyle::Recessed)
    {
        upperColors = {shadow, dark};
        lowerColors = {highlight, light};
    }
    else if (frameStyle == PGUIFrameStyle::Flat)
    {
        upperColors[0] = GetColor(PGUIColorID::FrameBorder);
        lowerColors[0] = upperColors[0];
    }
    for (size_t depth = 0; depth < size_t(insets.left) && border.IsValid(); ++depth)
    {
        target.FillRect(PRect(border.left, border.top, border.right, border.top + 1.0f), upperColors[depth]);
        if (border.Height() > 1.0f) {
            target.FillRect(PRect(border.left, border.top + 1.0f, border.left + 1.0f, border.bottom), upperColors[depth]);
        }
        if (border.Width() > 1.0f && border.Height() > 1.0f) {
            target.FillRect(PRect(border.left + 1.0f, border.bottom - 1.0f, border.right, border.bottom), lowerColors[depth]);
        }
        if (border.Width() > 1.0f && border.Height() > 2.0f) {
            target.FillRect(PRect(border.right - 1.0f, border.top + 1.0f, border.right, border.bottom - 1.0f), lowerColors[depth]);
        }
        border.Resize(1.0f, 1.0f, -1.0f, -1.0f);
    }
    if (mode == PGUIFrameMode::Filled && border.IsValid())
    {
        PBrush fill = target.GetBrush();
        if (!fill.IsValid() || fill.GetStyle() == PBrushStyle::None) {
            fill = GetBrush(PGUIColorID::Background);
        }
        target.FillRect(border, fill);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

Ptr<const PViewRenderer> PGUIStyle::CreateDefaultRenderer(PGUIComponentID componentID)
{
    switch (componentID)
    {
        case PGUIComponentID::Button:
            return ptr_new<PViewRendererButtonDefault>();
        case PGUIComponentID::CheckBox:
            return ptr_new<PViewRendererCheckBoxDefault>();
        case PGUIComponentID::ColumnView:
            return ptr_new<PViewRendererColumnViewDefault>();
        case PGUIComponentID::RadioButton:
            return ptr_new<PViewRendererRadioButtonDefault>();
        case PGUIComponentID::Slider:
            return ptr_new<PViewRendererSliderDefault>();
        case PGUIComponentID::ScrollBar:
            return ptr_new<PViewRendererScrollBarDefault>();
        case PGUIComponentID::DropdownMenu:
            return ptr_new<PViewRendererDropdownMenuDefault>();
        case PGUIComponentID::DropdownMenuPopupFrame:
            return ptr_new<PViewRendererDropdownMenuPopupFrameDefault>();
        case PGUIComponentID::DropdownMenuPopup:
            return ptr_new<PViewRendererDropdownMenuPopupDefault>();
        case PGUIComponentID::GroupView:
            return ptr_new<PViewRendererGroupViewDefault>();
        case PGUIComponentID::ProgressBar:
            return ptr_new<PViewRendererProgressBarDefault>();
        case PGUIComponentID::TabView:
            return ptr_new<PViewRendererTabViewDefault>();
        case PGUIComponentID::TextBox:
            return ptr_new<PViewRendererTextBoxDefault>();
        default:
            return nullptr;
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PGUIStyle::SetRenderer(PGUIComponentID componentID, Ptr<const PViewRenderer> renderer)
{
    const size_t index = std::to_underlying(componentID);
    if (componentID == PGUIComponentID::None || index >= m_Renderers.size()) {
        PERROR_THROW_CODE(PErrorCode::INVAL);
    }
    m_Renderers[index] = std::move(renderer);
    m_ConfiguredRenderers[index] = true;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

Ptr<const PViewRenderer> PGUIStyle::GetRenderer(PGUIComponentID componentID) const
{
    const size_t index = std::to_underlying(componentID);
    if (componentID == PGUIComponentID::None || index >= m_Renderers.size()) {
        return nullptr;
    }
    Ptr<const PViewRenderer>& renderer = m_Renderers[index];
    if (renderer == nullptr)
    {
        if (!m_ConfiguredRenderers[index]) {
            CreateRenderer(componentID, ptr_raw_pointer_cast(m_Application));
        }
        if (renderer == nullptr) {
            renderer = CreateDefaultRenderer(componentID);
        }
    }
    return renderer;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PGUIStyle::CacheRenderer(PGUIComponentID componentID, Ptr<const PViewRenderer> renderer) const noexcept
{
    const size_t index = std::to_underlying(componentID);
    if (!m_ConfiguredRenderers[index])
    {
        m_Renderers[index] = std::move(renderer);
        m_ConfiguredRenderers[index] = true;
    }
}
