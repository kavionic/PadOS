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

PGUIElementAppearance PGUIStyle::GetElementAppearance(PGUIElementID element, PGUIElementStates state) const
{
    if (std::to_underlying(element) >= std::to_underlying(PGUIElementID::Count)) {
        PERROR_THROW_CODE(PErrorCode::INVAL);
    }
    static constexpr std::array<PGUIColorID, ELEMENT_STATES.size()> BACKGROUNDS = {
        PGUIColorID::BackgroundL1, PGUIColorID::BackgroundHovered, PGUIColorID::BackgroundPressed,
        PGUIColorID::BackgroundSelected, PGUIColorID::BackgroundSelectedHovered, PGUIColorID::BackgroundSelectedPressed
    };
    static constexpr std::array<PGUIColorID, ELEMENT_STATES.size()> FOREGROUNDS = {
        PGUIColorID::Foreground, PGUIColorID::ForegroundHovered, PGUIColorID::ForegroundPressed,
        PGUIColorID::ForegroundSelected, PGUIColorID::ForegroundSelectedHovered, PGUIColorID::ForegroundSelectedPressed
    };
    const size_t stateIndex = GetElementStateIndex(state);
    const PGUIColorID background = (element == PGUIElementID::Item && stateIndex == 0) ? PGUIColorID::BackgroundL2 : BACKGROUNDS[stateIndex];
    return {GetBrush(background), GetColor(FOREGROUNDS[stateIndex]), PRect(8.0f, 8.0f, 8.0f, 8.0f)};
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PGUIStyle::DrawElement(PView& target, PGUIElementID element, const PRect& updateRect, PGUIElementStates state) const
{
    const PRect bounds = target.GetBounds();
    const PRect damage = bounds & updateRect;
    if (!damage.IsValid()) {
        return;
    }
    target.SetBackgroundBrush(GetElementAppearance(element, state).Background);
    target.SetBackgroundBrushOrigin(bounds.TopLeft());
    target.EraseRect(damage);
    const PColor border = GetColor(PGUIColorID::ElementBorder);
    const std::array<PRect, 4> edges = {
        PRect(bounds.left, bounds.top, bounds.right, bounds.top + 1.0f),
        PRect(bounds.left, bounds.bottom - 1.0f, bounds.right, bounds.bottom),
        PRect(bounds.left, bounds.top + 1.0f, bounds.left + 1.0f, bounds.bottom - 1.0f),
        PRect(bounds.right - 1.0f, bounds.top + 1.0f, bounds.right, bounds.bottom - 1.0f)
    };
    for (const PRect& edge : edges)
    {
        const PRect clipped = edge & damage;
        if (clipped.IsValid()) {
            target.FillRect(clipped, border);
        }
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
    if (renderer == nullptr) {
        renderer = CreateDefaultRenderer(componentID);
    }
    return renderer;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

size_t PGUIStyle::GetElementStateIndex(PGUIElementStates state)
{
    const size_t selectionOffset = state.HasAny(PGUIElementState::Selected) ? 3 : 0;
    if (state.HasAny(PGUIElementState::Pressed)) {
        return selectionOffset + 2;
    } else if (state.HasAny(PGUIElementState::Hovered)) {
        return selectionOffset + 1;
    } else {
        return selectionOffset;
    }
}
