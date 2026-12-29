// This file is part of PadOS.
//
// Copyright (c) 1999-2026 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////
// Created: 30.01.2014 23:46:08

#include "System/Platform.h"


#include <algorithm>

#include <stddef.h>
#include <stdio.h>
#include <string.h>

#include <pugixml.hpp>

#include <App/Application.h>
#include <GUI/Bitmap.h>
#include <GUI/NamedColors.h>
#include <GUI/Style/GUIStyle.h>
#include <GUI/Style/ViewStyle.h>
#include <GUI/View.h>
#include <GUI/Widgets/ScrollBar.h>
#include <Math/Misc.h>
#include <System/ExceptionHandling.h>
#include <Utils/Utils.h>
#include <Utils/XMLFactory.h>
#include <Utils/XMLObjectParser.h>


const std::map<PString, PViewFlags> PVIEW_FLAG_MAP
{
    DEFINE_FLAG_MAP_ENTRY(PViewFlag, FullUpdateOnResizeH),
    DEFINE_FLAG_MAP_ENTRY(PViewFlag, FullUpdateOnResizeV),
    DEFINE_FLAG_MAP_ENTRY(PViewFlag, FullUpdateOnResize),
    DEFINE_FLAG_MAP_ENTRY(PViewFlag, IgnoreWhenHidden),
    DEFINE_FLAG_MAP_ENTRY(PViewFlag, WillDraw),
    DEFINE_FLAG_MAP_ENTRY(PViewFlag, Transparent),
    DEFINE_FLAG_MAP_ENTRY(PViewFlag, ClearBackground),
    DEFINE_FLAG_MAP_ENTRY(PViewFlag, DrawOnChildren),
    DEFINE_FLAG_MAP_ENTRY(PViewFlag, Eavesdropper),
    DEFINE_FLAG_MAP_ENTRY(PViewFlag, IgnoreParentColorTransform),
    DEFINE_FLAG_MAP_ENTRY(PViewFlag, IgnoreParentDrawingBrushColorTransform),
    DEFINE_FLAG_MAP_ENTRY(PViewFlag, IgnoreParentBackgroundColorTransform)
};

static PColor g_DefaultColors[] =
{
    [int(PStandardColorID::None)]                    = PColor(0, 0, 0),
    [int(PStandardColorID::DefaultBackground)]       = PColor(PNamedColors::darkgray),
    [int(PStandardColorID::Shine)]                   = PColor(PNamedColors::white),
    [int(PStandardColorID::Shadow)]                  = PColor(PNamedColors::black),
    [int(PStandardColorID::WindowBorderActive)]      = PColor(PNamedColors::steelblue),
    [int(PStandardColorID::WindowBorderInactive)]    = PColor(PNamedColors::slategray),
    [int(PStandardColorID::ButtonBackground)]        = PColor(PNamedColors::darkgray),
    [int(PStandardColorID::ButtonBackgroundHover)]   = PColor(PNamedColors::lightgray),
    [int(PStandardColorID::ButtonLabelNormal)]       = PColor(PNamedColors::black),
    [int(PStandardColorID::ButtonLabelDisabled)]     = PColor(PNamedColors::gray),
    [int(PStandardColorID::MenuText)]                = PColor(PNamedColors::black),
    [int(PStandardColorID::MenuTextSelected)]        = PColor(PNamedColors::black),
    [int(PStandardColorID::MenuBackground)]          = PColor(PNamedColors::silver),
    [int(PStandardColorID::MenuBackgroundSelected)]  = PColor(PNamedColors::steelblue),
    [int(PStandardColorID::ScrollBarBackground)]     = PColor(PNamedColors::slategray),
    [int(PStandardColorID::ScrollBarKnob)]           = PColor(PNamedColors::darkgray),
    [int(PStandardColorID::SliderKnobNormal)]        = PColor(PNamedColors::lightslategray),
    [int(PStandardColorID::SliderKnobPressed)]       = PColor(PNamedColors::lightsteelblue),
    [int(PStandardColorID::SliderKnobShadow)]        = PColor(PNamedColors::darkgray),
    [int(PStandardColorID::SliderKnobDisabled)]      = PColor(PNamedColors::darkgray),
    [int(PStandardColorID::SliderTrackNormal)]       = PColor(PNamedColors::darkgray),
    [int(PStandardColorID::SliderTrackDisabled)]     = PColor(PNamedColors::darkgray),
    [int(PStandardColorID::ListViewTab)]             = PColor(PNamedColors::slategray),
    [int(PStandardColorID::ListViewTabText)]         = PColor(PNamedColors::white),
    [int(PStandardColorID::ListViewBackground)]      = PColor(PNamedColors::white),
    [int(PStandardColorID::ListViewSelection)]       = PColor(PNamedColors::black),
    [int(PStandardColorID::ListViewHighlight)]       = PColor(0, 50, 200),
    [int(PStandardColorID::DropdownMenuBackground)]  = PColor(PNamedColors::white),
    [int(PStandardColorID::DropdownMenuSelection)]   = PColor(PNamedColors::black),
    [int(PStandardColorID::DropdownMenuPressed)]     = PColor(0, 0, 200)
};

///////////////////////////////////////////////////////////////////////////////
/// Get the value of one of the standard system colors.
/// \par Description:
///     Call this function to obtain one of the user-configurable
///     system colors. This should be used whenever possible instead
///     of hard-coding colors to make it possible for the user to
///     customize the look.
/// \param colorID One of the entries from the StandardColorID enum.
/// \return
///     The current color for the given system pen.
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PColor pget_standard_color(PStandardColorID colorID)
{
    uint32_t index = uint32_t(colorID);
    if (index < ARRAY_COUNT(g_DefaultColors)) {
        return g_DefaultColors[index];
    } else {
        return g_DefaultColors[int32_t(PStandardColorID::DefaultBackground)];
    }        
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void pset_standard_color(PStandardColorID colorID, PColor color)
{
    uint32_t index = uint32_t(colorID);
    if (index < ARRAY_COUNT(g_DefaultColors)) {
        g_DefaultColors[index] = color;
    }        
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

static PColor Tint(const PColor& color, float tint)
{
    int r = int( (float(color.GetRed()) * tint + 127.0f * (1.0f - tint)) );
    int g = int( (float(color.GetGreen()) * tint + 127.0f * (1.0f - tint)) );
    int b = int( (float(color.GetBlue()) * tint + 127.0f * (1.0f - tint)) );
    if ( r < 0 ) r = 0; else if (r > 255) r = 255;
    if ( g < 0 ) g = 0; else if (g > 255) g = 255;
    if ( b < 0 ) b = 0; else if (b > 255) b = 255;
    return PColor(uint8_t(r), uint8_t(g), uint8_t(b), color.GetAlpha());
}

uint32_t PView::s_InstanceCount = 0;

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

uint32_t PView::GetInstanceCount()
{
    return s_InstanceCount;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PView::PView(const PString& name, PViewFlags flags)
    : PEventHandler(name)
    , PViewBase(PRect(), PPoint(), flags, PViewHitMode::HitTest, 0, 1.0f)
{
    ++s_InstanceCount;
}

template< typename T>
static PSizeOverride GetSizeOverride(pugi::xml_attribute absoluteAttr, pugi::xml_attribute limitAttr, pugi::xml_attribute extendAttr, T& outValue)
{
    if (!absoluteAttr.empty() && p_xml_object_parser::parse(absoluteAttr.value(), outValue)) {
        return PSizeOverride::Always;
    } else if (!limitAttr.empty() && p_xml_object_parser::parse(limitAttr.value(), outValue)) {
        return PSizeOverride::Limit;
    } else if (!extendAttr.empty() && p_xml_object_parser::parse(extendAttr.value(), outValue)) {
        return PSizeOverride::Extend;
    }
    return PSizeOverride::None;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PView::PView(PViewFactoryContext& context, const pugi::xml_node& xmlData)
    : PEventHandler(xmlData.attribute("name").value())
    , PViewBase(
        PRect(),
        PPoint(),
        context.GetFlagsAttribute<PViewFlags>(xmlData, PVIEW_FLAG_MAP, "flags", PViewFlags::zero),
        context.GetAttribute(xmlData, "hit_mode", PViewHitMode::HitTest),
        0,
        1.0f)
{
    SetHAlignment(context.GetAttribute(xmlData, "h_alignment", PAlignment::Center));
    SetVAlignment(context.GetAttribute(xmlData, "v_alignment", PAlignment::Center));

	PPoint sizeOverride;
	PPoint sizeSmallestOverride;
    PPoint sizeGreatestOverride;
	PSizeOverride overrideType;
    PSizeOverride overrideTypeSmallestH;
	PSizeOverride overrideTypeGreatestH;
	PSizeOverride overrideTypeSmallestV;
	PSizeOverride overrideTypeGreatestV;

    overrideType = GetSizeOverride(context.GetAttribute(xmlData, "size"), context.GetAttribute(xmlData, "size_limit"), context.GetAttribute(xmlData, "size_extend"), sizeOverride);
    overrideTypeSmallestH = overrideTypeGreatestH = overrideTypeSmallestV = overrideTypeGreatestV = overrideType;
    sizeSmallestOverride = sizeGreatestOverride = sizeOverride;

    float value;
	overrideType = GetSizeOverride(context.GetAttribute(xmlData, "width"), context.GetAttribute(xmlData, "width_limit"), context.GetAttribute(xmlData, "width_extend"), value);
    if (overrideType != PSizeOverride::None) {
        sizeSmallestOverride.x = sizeGreatestOverride.x = value;
        overrideTypeSmallestH = overrideTypeGreatestH = overrideType;
    }
	overrideType = GetSizeOverride(context.GetAttribute(xmlData, "height"), context.GetAttribute(xmlData, "height_limit"), context.GetAttribute(xmlData, "height_extend"), value);
	if (overrideType != PSizeOverride::None) {
		sizeSmallestOverride.y = sizeGreatestOverride.y = value;
		overrideTypeSmallestV = overrideTypeGreatestV = overrideType;
	}

	overrideType = GetSizeOverride(context.GetAttribute(xmlData, "min_size"), context.GetAttribute(xmlData, "min_size_limit"), context.GetAttribute(xmlData, "min_size_extend"), sizeOverride);
    if (overrideType != PSizeOverride::None) {
        overrideTypeSmallestH = overrideTypeSmallestV = overrideType;
        sizeSmallestOverride = sizeOverride;
    }
	overrideType = GetSizeOverride(context.GetAttribute(xmlData, "min_width"), context.GetAttribute(xmlData, "min_width_limit"), context.GetAttribute(xmlData, "min_width_extend"), value);
	if (overrideType != PSizeOverride::None) {
		sizeSmallestOverride.x = value;
		overrideTypeSmallestH = overrideType;
	}
	overrideType = GetSizeOverride(context.GetAttribute(xmlData, "min_height"), context.GetAttribute(xmlData, "min_height_limit"), context.GetAttribute(xmlData, "min_height_extend"), value);
	if (overrideType != PSizeOverride::None) {
		sizeSmallestOverride.y = value;
		overrideTypeSmallestV = overrideType;
	}


	overrideType = GetSizeOverride(context.GetAttribute(xmlData, "max_size"), context.GetAttribute(xmlData, "max_size_limit"), context.GetAttribute(xmlData, "max_size_extend"), sizeOverride);
	if (overrideType != PSizeOverride::None) {
		overrideTypeGreatestH = overrideTypeGreatestV = overrideType;
		sizeGreatestOverride = sizeOverride;
	}
	overrideType = GetSizeOverride(context.GetAttribute(xmlData, "max_width"), context.GetAttribute(xmlData, "max_width_limit"), context.GetAttribute(xmlData, "max_width_extend"), value);
	if (overrideType != PSizeOverride::None) {
		sizeGreatestOverride.x = value;
		overrideTypeGreatestH = overrideType;
	}
	overrideType = GetSizeOverride(context.GetAttribute(xmlData, "max_height"), context.GetAttribute(xmlData, "max_height_limit"), context.GetAttribute(xmlData, "max_height_extend"), value);
	if (overrideType != PSizeOverride::None) {
		sizeGreatestOverride.y = value;
		overrideTypeGreatestV = overrideType;
	}

    if (overrideTypeSmallestH != PSizeOverride::None) {
		SetWidthOverride(PPrefSizeType::Smallest, overrideTypeSmallestH, sizeSmallestOverride.x);
    }
	if (overrideTypeGreatestH != PSizeOverride::None) {
		SetWidthOverride(PPrefSizeType::Greatest, overrideTypeGreatestH, sizeGreatestOverride.x);
	}
	if (overrideTypeSmallestV != PSizeOverride::None) {
		SetHeightOverride(PPrefSizeType::Smallest, overrideTypeSmallestV, sizeSmallestOverride.y);
	}
	if (overrideTypeGreatestV != PSizeOverride::None) {
		SetHeightOverride(PPrefSizeType::Greatest, overrideTypeGreatestV, sizeGreatestOverride.y);
	}
    m_Wheight = context.GetAttribute(xmlData, "layout_weight", 1.0f);
    SetLayoutNode(context.GetAttribute(xmlData, "layout", Ptr<PLayoutNode>()));
    m_Borders = context.GetAttribute(xmlData, "layout_borders", PRect(0.0f));

    PString widthGroupName = context.GetAttribute(xmlData, "width_group", PString::zero);
    PString heightGroupName = context.GetAttribute(xmlData, "height_group", PString::zero);

    if (!widthGroupName.empty())
    {
		auto i = context.m_WidthRings.find(widthGroupName);
		if (i != context.m_WidthRings.end()) {
			AddToWidthRing(i->second);
		} else {
            context.m_WidthRings[widthGroupName] = ptr_tmp_cast(this);
		}
    }

	if (!heightGroupName.empty())
	{
		auto i = context.m_HeightRings.find(heightGroupName);
		if (i != context.m_HeightRings.end()) {
			AddToHeightRing(i->second);
		} else {
            context.m_HeightRings[heightGroupName] = ptr_tmp_cast(this);
		}
	}

    ++s_InstanceCount;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PView::~PView()
{
    if (m_VScrollBar != nullptr) {
        m_VScrollBar->SetScrollTarget(nullptr);
    }
    if (m_HScrollBar != nullptr) {
        m_HScrollBar->SetScrollTarget(nullptr);
    }
    SetLayoutNode(nullptr);
    RemoveFromWidthRing();
    RemoveFromHeightRing();
       
    while(!m_ChildrenList.empty())
    {
        RemoveChild(m_ChildrenList.GetLast());
    }
    --s_InstanceCount;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PApplication* PView::GetApplication() const
{
    PLooper* const looper = GetLooper();
    if (looper != nullptr)
    {
        return static_cast<PApplication*>(looper);
    }
    else
    {
        const Ptr<const PView> parent = GetParent();
        if (parent != nullptr) {
            return parent->GetApplication();
        } else {
            return PApplication::GetCurrentApplication();
        }
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

const PGUIStyle* PView::GetStyle() const
{
    PApplication* application = GetApplication();
    return (application != nullptr) ? application->GetGUIStyle() : nullptr;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PViewID PView::GetParentServerHandle() const
{
    for (Ptr<const PView> i = GetParent(); i != nullptr; i = i->GetParent())
    {
        if (i->m_ServerCreationFailed || i->m_ServerHandle != INVALID_HANDLE) {
            return i->m_ServerHandle;
        }
    }
    return INVALID_HANDLE;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PViewFullState PView::GetFullState() const
{
    PApplication* application = GetApplication();
    assert(application != nullptr);
    assert(!application->IsRunning() || application->GetMutex().IsLocked());

    if (m_Font->GetApplication() != application) {
        PERROR_THROW_CODE_WHAT(PErrorCode::INVAL, "Font belongs to another application");
    }
    if ((m_BackgroundBrush.IsValid() && m_BackgroundBrush.GetApplication() != application)
        || (m_DrawingBrush.IsValid() && m_DrawingBrush.GetApplication() != application)) {
        PERROR_THROW_CODE_WHAT(PErrorCode::INVAL, "Brush belongs to another application");
    }
    const Ptr<ColorTransforms>& transforms = GetEffectiveColorTransforms();

    return PViewFullState{
        .Name                       = GetName(),
        .DashPattern                = m_DashPattern,
        .DrawingRegion              = (m_DrawingRegion != nullptr) ? *m_DrawingRegion : PRegion(),
        .ShapeRegion                = (m_ShapeRegion != nullptr) ? *m_ShapeRegion : PRegion(),
        .Frame                      = m_Frame + m_PositionOffset,
        .ScrollOffset               = m_ScrollOffset,
        .PenPosition                = m_PenPosition,
        .BackgroundBrushOrigin      = m_BackgroundBrushOrigin,
        .DrawingBrushOrigin         = m_DrawingBrushOrigin,
        .ColorTransform             = ReadTransform(transforms, &ColorTransforms::Foreground),
        .DrawingBrushColorTransform = ReadTransform(transforms, &ColorTransforms::DrawingBrush),
        .BackgroundColorTransform   = ReadTransform(transforms, &ColorTransforms::Background),
        .BackgroundBrush            = m_BackgroundBrush.GetServerData(),
        .DrawingBrush               = m_DrawingBrush.GetServerData(),
        .Flags                      = m_Flags,
        .FgColor                    = m_FgColor,
        .FontHandle                 = m_Font->GetHandle(),
        .PenWidth                   = m_PenWidth,
        .MiterLimit                 = m_MiterLimit,
        .DashOffset                 = m_DashOffset,
        .HitMode                    = m_HitMode,
        .FocusKeyboardMode          = m_FocusKeyboardMode,
        .DrawingMode                = m_DrawingMode,
        .CapStyle                   = m_CapStyle,
        .JointStyle                 = m_JointStyle,
        .IsVisible                  = IsVisible(),
        .HasDrawingRegion           = m_DrawingRegion != nullptr,
        .HasShapeRegion             = m_ShapeRegion != nullptr
    };
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

Ptr<PLayoutNode> PView::GetLayoutNode() const
{
    return m_LayoutNode;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PView::SetLayoutNode(Ptr<PLayoutNode> node)
{
    if (m_LayoutNode != nullptr) 
    {
        Ptr<PLayoutNode> layoutNode = m_LayoutNode;
        m_LayoutNode = nullptr;
        layoutNode->AttachedToView(nullptr);
    }
    m_LayoutNode = node;
    if (m_LayoutNode != nullptr) {
        m_LayoutNode->AttachedToView(this);
    }
    PreferredSizeChanged();
    InvalidateLayout();
}    

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PView::SetBorders(const PRect& border)
{
    m_Borders = border;
    Ptr<PView> parent = GetParent();
    if (parent != nullptr) {
        parent->InvalidateLayout();
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PRect PView::GetBorders() const
{
    return m_Borders;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

float PView::GetWheight() const
{
    return m_Wheight;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PView::SetWheight(float vWheight)
{
    m_Wheight = vWheight;
    Ptr<PView> parent = GetParent();
    if (parent != nullptr) {
        parent->InvalidateLayout();
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PView::SetHAlignment(PAlignment alignment)
{
    m_HAlign = alignment;
    Ptr<PView> parent = GetParent();
    if (parent != nullptr) {
        parent->InvalidateLayout();
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PView::SetVAlignment(PAlignment alignment)
{
    m_VAlign = alignment;
    Ptr<PView> parent = GetParent();
    if (parent != nullptr) {
        parent->InvalidateLayout();
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PAlignment PView::GetHAlignment() const
{
    return m_HAlign;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PAlignment PView::GetVAlignment() const
{
    return m_VAlign;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PView::SetWidthOverride(PPrefSizeType sizeType, PSizeOverride when, float size)
{
    if (sizeType == PPrefSizeType::Smallest || sizeType == PPrefSizeType::Greatest)
    {
        m_WidthOverride[int(sizeType)]     = size;
        m_WidthOverrideType[int(sizeType)] = when;
    }
    else if (sizeType == PPrefSizeType::All)
    {
        m_WidthOverride[int(PPrefSizeType::Smallest)]     = size;
        m_WidthOverrideType[int(PPrefSizeType::Smallest)] = when;
        
        m_WidthOverride[int(PPrefSizeType::Greatest)]     = size;
        m_WidthOverrideType[int(PPrefSizeType::Greatest)] = when;        
    }
    PreferredSizeChanged();
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PView::SetHeightOverride(PPrefSizeType sizeType, PSizeOverride when, float size)
{
    if (sizeType == PPrefSizeType::Smallest || sizeType == PPrefSizeType::Greatest)
    {
        m_HeightOverride[int(sizeType)]     = size;
        m_HeightOverrideType[int(sizeType)] = when;
    }
    else if (sizeType == PPrefSizeType::All)
    {
        m_HeightOverride[int(PPrefSizeType::Smallest)]     = size;
        m_HeightOverrideType[int(PPrefSizeType::Smallest)] = when;
        
        m_HeightOverride[int(PPrefSizeType::Greatest)]     = size;
        m_HeightOverrideType[int(PPrefSizeType::Greatest)] = when;        
    }
    PreferredSizeChanged();
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PView::AddToWidthRing(Ptr<PView> ring)
{
    if (m_WidthRing != nullptr) {
        RemoveFromWidthRing();
    }
    m_WidthRing = (ring->m_WidthRing != nullptr) ? ring->m_WidthRing : ptr_raw_pointer_cast(ring);
    ring->m_WidthRing = this;
    UpdateRingSize();
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PView::RemoveFromWidthRing()
{
    if (m_WidthRing != nullptr)
    {
        for (PView* i = m_WidthRing;; i = i->m_WidthRing)
        {
            if (i->m_WidthRing == this)
            {
                i->m_WidthRing = (m_WidthRing != i) ? m_WidthRing : nullptr;
                m_WidthRing = nullptr;
                UpdateRingSize();
                i->UpdateRingSize();
                break;
            }
        }
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PView::AddToHeightRing(Ptr<PView> ring)
{
    RemoveFromHeightRing();
    m_HeightRing = (ring->m_HeightRing != nullptr) ? ring->m_HeightRing : ptr_raw_pointer_cast(ring);
    ring->m_HeightRing = this;    
    UpdateRingSize();
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PView::RemoveFromHeightRing()
{
    if (m_HeightRing != nullptr)
    {
        for (PView* i = m_HeightRing;; i = i->m_HeightRing)
        {
            if (i->m_HeightRing == this)
            {
                i->m_HeightRing = (m_HeightRing != i) ? m_HeightRing : nullptr;
                m_HeightRing = nullptr;
                UpdateRingSize();
                i->UpdateRingSize();
                break;
            }
        }
    }    
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PView::InvalidateLayout()
{
    if (m_IsLayoutValid)
    {
        m_IsLayoutValid = false;
        if (HasFlags(PViewFlag::IsAttachedToScreen)) {
            GetApplication()->RegisterViewForLayout(ptr_tmp_cast(this));
        }
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PView::OnPointerDown(PPointerID pointerID, const PPoint& position, const PPointerEvent& pointerEvent, PEventPhase phase)
{
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PView::OnPointerUp(PPointerID pointerID, const PPoint& position, const PPointerEvent& pointerEvent, PEventPhase phase)
{
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PView::OnPointerMove(PPointerID pointerID, const PPoint& position, const PPointerEvent& pointerEvent, PEventPhase phase)
{
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PPoint PView::OnPointerWheel(PPointerID pointerID, const PPoint& position, const PPointerEvent& pointerEvent, PEventPhase phase)
{
    return pointerEvent.WheelDelta;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PView::OnPointerCancel(PPointerID pointerID, const PPoint& position, const PPointerEvent& pointerEvent, PEventPhase phase)
{
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PView::OnPointerLongPress(PPointerID pointerID, const PPoint& position, const PPointerEvent& pointerEvent, PEventPhase phase)
{
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PView::OnPointerTap(PPointerID pointerID, const PPoint& position, const PPointerEvent& pointerEvent, PEventPhase phase)
{
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PView::OnPointerEnter(PPointerID pointerID, const PPoint& position, const PPointerEvent& pointerEvent, PEventPhase phase)
{
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PView::OnPointerLeave(PPointerID pointerID, const PPoint& position, const PPointerEvent& pointerEvent, PEventPhase phase)
{
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PView::OnPointerOver(PPointerID pointerID, const PPoint& position, const PPointerEvent& pointerEvent, PEventPhase phase)
{
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PView::OnPointerOut(PPointerID pointerID, const PPoint& position, const PPointerEvent& pointerEvent, PEventPhase phase)
{
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PView::OnPointerCaptureGained(PPointerID pointerID)
{
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PView::OnPointerCaptureLost(PPointerID pointerID, PPointerCaptureLostReason reason)
{
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PView::OnKeyDown(PKeyCodes keyCode, const PString& text, const PKeyEvent& keyEvent)
{
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PView::OnKeyUp(PKeyCodes keyCode, const PString& text, const PKeyEvent& keyEvent)
{
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PView::OnLayoutChanged()
{
    if (m_LayoutNode != nullptr)
    {
        m_LayoutNode->Layout();
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PView::OnFrameMoved(const PPoint& delta)
{
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PView::OnFrameSized(const PPoint& delta)
{
    InvalidateLayout();
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void  PView::OnScreenFrameMoved(const PPoint& delta)
{
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PView::OnViewScrolled(const PPoint& delta)
{
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PView::OnFontChanged(Ptr<const PFont> newFont)
{
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PView::OnStyleChanged()
{
    PViewStyleBase* viewStyle = dynamic_cast<PViewStyleBase*>(this);
    if (viewStyle != nullptr) {
        viewStyle->HandleStyleChanged();
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PView::OnVisibilityChanged(bool visible)
{
    PViewStyleBase* viewStyle = dynamic_cast<PViewStyleBase*>(this);
    if (viewStyle != nullptr) {
        viewStyle->HandleVisibilityChanged(visible);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

bool PView::RefreshLayout(int32_t maxIterations, bool recursive)
{
    while (!m_IsLayoutValid && maxIterations-- > 0)
    {
        m_IsLayoutValid = true;
        OnLayoutChanged();

        if (recursive)
        {
            for (Ptr<PView> child : *this) {
                child->RefreshLayout(maxIterations, true);
            }
        }
    }
    return m_IsLayoutValid;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PView::CalculatePreferredSize(PPoint* minSize, PPoint* maxSize, bool includeWidth, bool includeHeight)
{
    if (m_LayoutNode != nullptr)
    {
        m_LayoutNode->CalculatePreferredSize(minSize, maxSize, includeWidth, includeHeight);
    }
    else
    {
        minSize->x = 0.0f;
        minSize->y = 0.0f;
        maxSize->x = LAYOUT_MAX_SIZE;
        maxSize->y = LAYOUT_MAX_SIZE;
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PPoint PView::CalculateContentSize() const
{
    return PPoint(0.0f, 0.0f);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PPoint PView::GetPreferredSize(PPrefSizeType sizeType) const
{
    return m_PreferredSizes[int(sizeType)];
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PPoint PView::GetContentSize() const
{
    if (VFCalculateContentSize.Empty()) {
        return CalculateContentSize();
    } else {
        return VFCalculateContentSize(this);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PView::PreferredSizeChanged()
{
    PPoint sizes[int(PPrefSizeType::Count)];
    
    bool includeWidth  = m_WidthOverrideType[int(PPrefSizeType::Smallest)] != PSizeOverride::Always || m_WidthOverrideType[int(PPrefSizeType::Greatest)] != PSizeOverride::Always;
    bool includeHeight = m_HeightOverrideType[int(PPrefSizeType::Smallest)] != PSizeOverride::Always || m_HeightOverrideType[int(PPrefSizeType::Greatest)] != PSizeOverride::Always;
    
    CalculatePreferredSize(&sizes[int(PPrefSizeType::Smallest)], &sizes[int(PPrefSizeType::Greatest)], includeWidth, includeHeight);
    
    for (int i = 0; i < int(PPrefSizeType::Count); ++i)
    {
        switch(m_WidthOverrideType[i])
        {
            case PSizeOverride::None: break;
            case PSizeOverride::Always:  sizes[i].x = m_WidthOverride[i]; break;
            case PSizeOverride::Extend:  sizes[i].x = std::max(sizes[i].x, m_WidthOverride[i]); break;
            case PSizeOverride::Limit:   sizes[i].x = std::min(sizes[i].x, m_WidthOverride[i]); break;
        }
        switch(m_HeightOverrideType[i])
        {
            case PSizeOverride::None: break;
            case PSizeOverride::Always:  sizes[i].y = m_HeightOverride[i]; break;
            case PSizeOverride::Extend:  sizes[i].y = std::max(sizes[i].y, m_HeightOverride[i]); break;
            case PSizeOverride::Limit:   sizes[i].y = std::min(sizes[i].y, m_HeightOverride[i]); break;
        }
        if (sizes[i].x > LAYOUT_MAX_SIZE) sizes[i].x = LAYOUT_MAX_SIZE;
        if (sizes[i].y > LAYOUT_MAX_SIZE) sizes[i].y = LAYOUT_MAX_SIZE;
    }
    
    if (sizes[int(PPrefSizeType::Greatest)].x < sizes[int(PPrefSizeType::Smallest)].x) sizes[int(PPrefSizeType::Greatest)].x = sizes[int(PPrefSizeType::Smallest)].x;
    if (sizes[int(PPrefSizeType::Greatest)].y < sizes[int(PPrefSizeType::Smallest)].y) sizes[int(PPrefSizeType::Greatest)].y = sizes[int(PPrefSizeType::Smallest)].y;

    if (sizes[int(PPrefSizeType::Smallest)] != m_LocalPrefSize[int(PPrefSizeType::Smallest)] || sizes[int(PPrefSizeType::Greatest)] != m_LocalPrefSize[int(PPrefSizeType::Greatest)])
    {
        m_LocalPrefSize[int(PPrefSizeType::Smallest)] = sizes[int(PPrefSizeType::Smallest)];
        m_LocalPrefSize[int(PPrefSizeType::Greatest)] = sizes[int(PPrefSizeType::Greatest)];
        
        UpdateRingSize();
        SignalPreferredSizeChanged(ptr_tmp_cast(this));
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PView::ContentSizeChanged()
{
    SignalContentSizeChanged(this);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PView::AddChild(Ptr<PView> child)
{
    LinkChild(child, INVALID_INDEX);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PView::InsertChild(Ptr<PView> child, size_t index)
{
    LinkChild(child, index);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PView::RemoveChild(Ptr<PView> child)
{
    if (child->GetParent() == this && child->GetLooper() != nullptr) {
        child->GetApplication()->AdvanceGUIStyleNotificationCursors(child);
    }
    UnlinkChild(child);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

bool PView::RemoveThis()
{
    Ptr<PView> parent = m_Parent.Lock();
    if (parent != nullptr)
    {
        parent->RemoveChild(ptr_tmp_cast(this));
        return true;
    }
    else if (HasFlags(PViewFlag::IsAttachedToScreen))
    {
        PApplication* app = GetApplication();
        if (app != nullptr)
        {
            app->RemoveView(ptr_tmp_cast(this));
            return true;
        }
    }
    return false;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

Ptr<PView> PView::GetChildAt(const PPoint& pos)
{
    for (Ptr<PView> child : p_reverse_ranged(*this))
    {
        if (child->GetFrame().DoIntersect(pos)) {
            return child;
        }
    }
    return nullptr;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

Ptr<PView> PView::GetChildAt(size_t index)
{
    if (index < m_ChildrenList.size()) {
        return *std::next(m_ChildrenList.begin(), index);
    } else {
        return nullptr;
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

Ptr<PScrollBar> PView::GetVScrollBar() const
{
    return ptr_tmp_cast(m_VScrollBar);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

Ptr<PScrollBar> PView::GetHScrollBar() const
{
    return ptr_tmp_cast(m_HScrollBar);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PView::Show(bool visible)
{
    const bool wasVisible = IsVisible();

    if (visible)
    {
        assert(m_HideCount > 0);
        m_HideCount--;
    }
    else
    {
        m_HideCount++;
    }
    const bool isVisible = IsVisible();
    if (isVisible != wasVisible)
    {
        if (m_ServerHandle != INVALID_HANDLE) {
            Post<ASViewShow>(isVisible);
        }
        for (Ptr<PView> child : *this) {
            child->Show(isVisible);
        }
        if (HasFlags(PViewFlag::IgnoreWhenHidden))
        {
            Ptr<PView> parent = GetParent();
            if (parent != nullptr) {
                parent->PreferredSizeChanged();
                parent->InvalidateLayout();
            }
        }
        InvalidatePointerHitTest();
        OnVisibilityChanged(isVisible);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

bool PView::IsVisible() const
{
    return m_HideCount == 0;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PView::SetHitMode(PViewHitMode mode)
{
    if (m_HitMode != mode)
    {
        m_HitMode = mode;
        Post<ASViewSetHitMode>(mode);
        InvalidatePointerHitTest();
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

bool PView::HitTest(const PPoint& position) const
{
    return GetBounds().DoIntersect(position);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PView::InvalidatePointerHitTest()
{
    if (HasFlags(PViewFlag::IsAttachedToScreen)) {
        GetApplication()->InvalidatePointerPaths();
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PView::EnableEventPhase(PEventPhase phase, bool enable)
{
    const uint8_t phaseMask = PEventPhaseMask(phase);
    if (enable) {
        m_EventPhaseMask |= phaseMask;
    } else {
        m_EventPhaseMask &= ~phaseMask;
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

bool PView::IsEventPhaseEnabled(PEventPhase phase) const
{
    return (m_EventPhaseMask & PEventPhaseMask(phase)) != 0;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

bool PView::SetPointerCapture(PPointerID pointerID, PPointerCaptureMode mode)
{
    PApplication* app = GetApplication();
    if (app != nullptr) {
        return app->SetPointerCapture(pointerID, ptr_tmp_cast(this), mode);
    }
    return false;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PView::ReleasePointerCapture(PPointerID pointerID)
{
    PApplication* app = GetApplication();
    if (app != nullptr) {
        app->ReleasePointerCapture(pointerID, ptr_tmp_cast(this), PPointerCaptureLostReason::Released);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

bool PView::HasPointerCapture(PPointerID pointerID) const
{
    const PApplication* app = GetApplication();
    return app != nullptr && app->GetPointerCaptureView(pointerID) == this;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PView::SetKeyboardFocus(bool focus)
{
    PApplication* app = GetApplication();
    if (m_ServerHandle != INVALID_HANDLE && app != nullptr) {
        app->SetKeyboardFocus(ptr_tmp_cast(this), focus, true);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

bool PView::HasKeyboardFocus() const
{
    const PApplication* app = GetApplication();
    return app != nullptr && app->GetKeyboardFocus() == this;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PView::SetFrame(const PRect& frame)
{
    SetFrameInternal(frame, true);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PView::ResizeBy(const PPoint& delta)
{
    SetFrame(PRect(m_Frame.left, m_Frame.top, m_Frame.right + delta.x, m_Frame.bottom + delta.y));
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PView::ResizeBy(float deltaW, float deltaH)
{
    SetFrame(PRect(m_Frame.left, m_Frame.top, m_Frame.right + deltaW, m_Frame.bottom + deltaH));
}

///////////////////////////////////////////////////////////////////////////////
/// Set a new absolute size for the view.
/// \par Description:
///     See ResizeTo(float,float)
/// \param size
///     New size (PPoint::x is width, PPoint::y is height).
/// \sa ResizeTo(float,float)
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PView::ResizeTo(const PPoint& size)
{
    SetFrame(PRect(m_Frame.left, m_Frame.top, m_Frame.left + size.x, m_Frame.top + size.y));
}

///////////////////////////////////////////////////////////////////////////////
///* Set a new absolute size for the view.
/// \par Description:
///	    Move the bottom/right corner of the view to give it
///	    the new size. The top/left corner will not be affected.
///	    This will cause FrameSized() to be called and any child
///	    views to be resized according to their resize flags if
///	    the new size differ from the previous.
/// \note
///	    Coordinates start in the middle of a pixel and all rectangles
///	    are inclusive so the real width and height in pixels will be
///	    1 larger than the value given in \p w and \p h.
/// \param w
///	    New width
/// \param h
///	    New height.
/// \return
/// \par Error codes:
/// \sa ResizeTo(const PPoint&), ResizeBy(), SetFrame()
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PView::ResizeTo(float w, float h)
{
    SetFrame(PRect(m_Frame.left, m_Frame.top, m_Frame.left + w, m_Frame.top + h));
}


///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PView::SetDrawingRegion(const PRegion& region)
{
    SetDrawingRegion(ptr_new<PRegion>(region));
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PView::SetDrawingRegion(Ptr<const PRegion> region)
{
    if (region != m_DrawingRegion)
    {
        m_DrawingRegion = std::move(region);
        if (m_DrawingRegion != nullptr) {
            Post<ASViewSetDrawRegion>(true, *m_DrawingRegion);
        } else {
            Post<ASViewSetDrawRegion>(false, PRegion());
        }
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PView::ClearDrawingRegion()
{
    SetDrawingRegion(nullptr);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PView::SetShapeRegion(const PRegion& region)
{
    SetShapeRegion(ptr_new<PRegion>(region));
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PView::SetShapeRegion(Ptr<const PRegion> region)
{
    if (region != m_ShapeRegion)
    {
        m_ShapeRegion = std::move(region);
        if (m_ShapeRegion != nullptr) {
            Post<ASViewSetShapeRegion>(true, *m_ShapeRegion);
        } else {
            Post<ASViewSetShapeRegion>(false, PRegion());
        }
        InvalidatePointerHitTest();
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PView::ClearShapeRegion()
{
    SetShapeRegion(nullptr);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PView::Invalidate(const PRect& rect)
{
    if (m_ServerHandle != INVALID_HANDLE) {
        Post<ASViewInvalidate>(PIRect(rect));
    } else if (!HasFlags(PViewFlag::WillDraw)) {
        p_system_log<PLogSeverity::ERROR>(LogCategoryGUITK, "{}: Called on client-only view {}[{}].", __PRETTY_FUNCTION__, typeid(*this).name(), GetName());
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PView::Invalidate(bool recursive)
{
    if (m_ServerHandle != INVALID_HANDLE)
    {
        Post<ASViewInvalidateFull>(recursive);
    }
    else if (!HasFlags(PViewFlag::WillDraw))
    {
        if (recursive)
        {
            for (Ptr<PView> child : m_ChildrenList) {
                child->Invalidate(true);
            }
        }
        else
        {
            p_system_log<PLogSeverity::ERROR>(LogCategoryGUITK, "{}: Called on client-only view {}[{}].", __PRETTY_FUNCTION__, typeid(*this).name(), GetName());
        }
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PView::SetFocusKeyboardMode(PFocusKeyboardMode mode)
{
    if (mode != m_FocusKeyboardMode)
    {
        m_FocusKeyboardMode = mode;
        Post<ASViewSetFocusKeyboardMode>(m_FocusKeyboardMode);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PView::SetDrawingMode(PDrawingMode mode)
{
    if (mode != m_DrawingMode)
    {
        m_DrawingMode = mode;
        Post<ASViewSetDrawingMode>(m_DrawingMode);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PDrawingMode PView::GetDrawingMode() const
{
    return m_DrawingMode;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PView::SetFont(Ptr<const PFont> font)
{
    if (font == nullptr) {
        PERROR_THROW_CODE(PErrorCode::INVAL);
    }
    PApplication* application = GetApplication();
    if (application != nullptr)
    {
        if (font->GetApplication() != application) {
            PERROR_THROW_CODE_WHAT(PErrorCode::INVAL, "Font belongs to another application");
        }
        if (m_ServerHandle != INVALID_HANDLE) {
            application->Post<ASViewSetFont>(m_ServerHandle, font->GetHandle());
        }
    }
    m_Font = font;
    OnFontChanged(font);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////
    
Ptr<const PFont> PView::GetFont() const
{
    return m_Font;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PView::HandlePointerEvent(const PPointerEvent& pointerEvent)
{
    PApplication* app = GetApplication();
    if (m_ServerHandle == INVALID_HANDLE || app == nullptr) {
        return;
    }

    app->LayoutViews();

    const Ptr<const PApplication::PointerPath> path = app->UpdateEffectivePointerPath(ptr_tmp_cast(this), pointerEvent);
    if (path == nullptr) {
        return;
    }

    switch (pointerEvent.EventType)
    {
        case PPointerEventType::Invalid:
            break;

        case PPointerEventType::Down:
            HandlePointerDown(pointerEvent, path->Views.front());
            break;

        case PPointerEventType::Up:
        case PPointerEventType::Move:
        case PPointerEventType::Wheel:
        case PPointerEventType::Cancel:
        case PPointerEventType::LongPress:
        case PPointerEventType::Tap:
            path->Views.front()->DispatchPointerEvent(pointerEvent, path->Views, true);
            break;

        case PPointerEventType::Enter:
        case PPointerEventType::Leave:
        case PPointerEventType::Over:
        case PPointerEventType::Out:
            break;
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PView::SetColorTransform(const PColorTransform& transform)
{
    SetLocalColorTransform(PViewFlag::IgnoreParentColorTransform, &ColorTransforms::Foreground, transform);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PView::SetDrawingBrushColorTransform(const PColorTransform& transform)
{
    SetLocalColorTransform(PViewFlag::IgnoreParentDrawingBrushColorTransform, &ColorTransforms::DrawingBrush, transform);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PView::SetBackgroundColorTransform(const PColorTransform& transform)
{
    SetLocalColorTransform(PViewFlag::IgnoreParentBackgroundColorTransform, &ColorTransforms::Background, transform);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PBrush PView::GetStandardBrush(PStandardColorID color) const
{
    PApplication* application = GetApplication();
    if (application == nullptr) {
        PERROR_THROW_CODE(PErrorCode::NOENT);
    }
    return application->GetStandardBrush(color);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PBrush PView::GetStandardBrush(PNamedColors color) const
{
    PApplication* application = GetApplication();
    if (application == nullptr) {
        PERROR_THROW_CODE(PErrorCode::NOENT);
    }
    return application->GetStandardBrush(color);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PView::SetBackgroundBrush(const PBrush& brush)
{
    PApplication* application = GetApplication();
    if (brush.IsValid() && application != nullptr && brush.GetApplication() != application) {
        PERROR_THROW_CODE(PErrorCode::INVAL);
    }
    if (m_BackgroundBrush != brush)
    {
        Post<ASViewSetBackgroundBrush>(GetServerBrushData(brush));
        m_BackgroundBrush = brush;
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PView::SetBackgroundBrush(PGUIColorID color)
{
    const PGUIStyle* style = GetStyle();
    if (style == nullptr) {
        PERROR_THROW_CODE(PErrorCode::NOENT);
    }
    SetBackgroundBrush(style->GetBrush(color));
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PView::SetBrush(const PBrush& brush)
{
    PApplication* application = GetApplication();
    if (brush.IsValid() && application != nullptr && brush.GetApplication() != application) {
        PERROR_THROW_CODE(PErrorCode::INVAL);
    }
    if (m_DrawingBrush != brush)
    {
        Post<ASViewSetBrush>(GetServerBrushData(brush));
        m_DrawingBrush = brush;
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PView::SetBackgroundBrushOrigin(const PPoint& origin)
{
    if (!PMath::is_finite(origin.x) || !PMath::is_finite(origin.y)) {
        PERROR_THROW_CODE(PErrorCode::INVAL);
    }
    if (m_BackgroundBrushOrigin != origin)
    {
        m_BackgroundBrushOrigin = origin;
        Post<ASViewSetBackgroundBrushOrigin>(origin);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PView::SetBrushOrigin(const PPoint& origin)
{
    if (!PMath::is_finite(origin.x) || !PMath::is_finite(origin.y)) {
        PERROR_THROW_CODE(PErrorCode::INVAL);
    }
    if (m_DrawingBrushOrigin != origin)
    {
        m_DrawingBrushOrigin = origin;
        Post<ASViewSetBrushOrigin>(origin);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PView::FillRect(const PRect& rect, const PBrush& brush)
{
    if (brush.IsValid()) {
        Post<ASViewFillRectBrush>(rect, GetServerBrushData(brush));
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PView::FillRect(const PRect& rect, const PBrush& brush, const PRect& brushFrame)
{
    if (brush.IsValid()) {
        Post<ASViewFillRectBrushFrame>(rect, GetServerBrushData(brush), brushFrame);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PView::EraseRect(const PRect& rect)
{
    Post<ASViewEraseRect>(rect);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PView::HandlePointerDown(const PPointerEvent& pointerEvent, Ptr<PView> targetView)
{
    PApplication* app = GetApplication();
    const PPointerID pointerID = pointerEvent.PointerID;
    if (targetView != nullptr)
    {
        const bool implicitCapture =
            !pointerEvent.SupportsHover
            && app != nullptr
            && app->HasConfirmedPointerCapture(pointerID);
        if (implicitCapture && app->GetPointerCaptureView(pointerID) == nullptr) {
            app->SetPointerCapture(
                pointerID, targetView, PPointerCaptureMode::Preemptible);
        }
        targetView->DispatchPointerEvent(pointerEvent);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PView::FillTriangleFan(std::span<const PPoint> points)
{
    BeginTriangles(PTriangleMode::Fan, points.size());
    for (const PPoint& point : points) {
        AddTriangle(point);
    }
    EndTriangles();
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PView::FillTriangleStrip(std::span<const PPoint> points)
{
    BeginTriangles(PTriangleMode::Strip, points.size());
    for (const PPoint& point : points) {
        AddTriangle(point);
    }
    EndTriangles();
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PView::DrawPolyline(std::span<const PPoint> points)
{
    Post<ASViewBeginPolyline>();
    for (const PPoint& point : points) {
        Post<ASViewAddPolylinePoint>(point);
    }
    Post<ASViewEndPolyline>();
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PView::DrawString(const PString& string, const PPoint& pos, const PRect& background, bool allowPartialCharacter)
{
    DrawString(PBrush::zero, string, pos, background, allowPartialCharacter);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PView::DrawString(const PBrush& backgroundBrush, const PString& string, const PPoint& pos, const PRect& background, bool allowPartialCharacter)
{
    const PIRect    backgroundFrame(background + m_ScrollOffset);
    const PIRect    frame = backgroundFrame & PIRect(GetNormalizedBounds());
    if (!frame.IsValid()) {
        return;
    }

    if (m_Font == nullptr || GetDrawingMode() != PDrawingMode::Copy
        || m_Font->GetDescription().Rotation != 0.0f || m_Font->GetDescription().Shear != 90.0f)
    {
        FillTextBackground(background, backgroundBrush);
        DrawString(backgroundBrush, string, pos);
        return;
    }

    const PFontHeight height = m_Font->GetHeight();
    const PIPoint baseline(pos + m_ScrollOffset);
    // Match the server's integer baseline and the renderer's pixel-center coverage.
    const int top = std::clamp(baseline.y + int(ceilf(-height.ascender - 0.5f)), frame.top, frame.bottom);
    const int bottom = std::clamp(baseline.y + int(ceilf(height.descender - 0.5f)), frame.top, frame.bottom);
    const int left = std::clamp(baseline.x, frame.left, frame.right);
    // FillRect truncates its scrolled coordinates. Encode nonnegative pixel edges
    // inside their integer bins so floating-point roundoff cannot shift an edge.
    const PPoint fillOffset = PPoint(0.5f, 0.5f) - m_ScrollOffset;

    if (top >= bottom || left >= frame.right)
    {
        FillTextBackground(background, backgroundBrush);
    }
    else
    {
        if (top > frame.top) {
            FillTextBackground(PRect(PIRect(frame.left, frame.top, frame.right, top)) + fillOffset, backgroundBrush);
        }
        if (left > frame.left) {
            FillTextBackground(PRect(PIRect(frame.left, top, left, bottom)) + fillOffset, backgroundBrush);
        }
        if (bottom < frame.bottom) {
            FillTextBackground(PRect(PIRect(frame.left, bottom, frame.right, frame.bottom)) + fillOffset, backgroundBrush);
        }
    }
    // Viewport clipping must not change which characters fit inside the background rectangle.
    DrawString(backgroundBrush, string, pos, float(backgroundFrame.right - baseline.x), allowPartialCharacter);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PView::ScrollBy(const PPoint& offset)
{
    if (offset.x == 0.0f && offset.y == 0.0f) {
        return;
    }

    m_ScrollOffset += offset;
    UpdatePosition(PView::UpdatePositionNotifyServer::IfChanged);
    Post<ASViewScrollBy>(offset);
    InvalidatePointerHitTest();

    if (offset.x != 0 && m_HScrollBar != nullptr) {
        m_HScrollBar->SetValue(-m_ScrollOffset.x);
    }
    if (offset.y != 0 && m_VScrollBar != nullptr) {
        m_VScrollBar->SetValue(-m_ScrollOffset.y);
    }
    OnViewScrolled(offset);
    SignalViewScrolled(offset, ptr_tmp_cast(this));

    m_SyncOnNextPaint = true;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PView::CopyRect(const PRect& srcRect, const PPoint& dstPos)
{
    if (m_BeginPainCount != 0) {
        m_SyncOnNextPaint = true;
    }
    Post<ASViewCopyRect>(srcRect, dstPos);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PView::DrawBitmap(Ptr<const PBitmap> bitmap, const PRect& srcRect, const PPoint& dstPos)
{
    Post<ASViewDrawBitmap>(bitmap->m_Handle, srcRect, dstPos);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PView::DrawBitmap(Ptr<const PBitmap> bitmap, const PRect& srcRect, const PRect& dstRect)
{
    Post<ASViewDrawScaledBitmap>(bitmap->m_Handle, srcRect, dstRect);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PView::DrawFrame( const PRect& rect, uint32_t syleFlags)
{
    PRect frame(rect);
    frame.Floor();
    bool sunken = false;

    if (((syleFlags & FRAME_RAISED) == 0) && (syleFlags & (FRAME_RECESSED))) {
        sunken = true;
    }

    PColor fgColor = pget_standard_color(PStandardColorID::Shine);
    PColor bgColor = pget_standard_color(PStandardColorID::Shadow);

    if (syleFlags & FRAME_DISABLED) {
        fgColor = Tint(fgColor, 0.6f);
        bgColor = Tint(bgColor, 0.4f);
    }
    PColor fgShadowColor = Tint(fgColor, 0.6f);
    PColor bgShadowColor = Tint(bgColor, 0.5f);
  
    if (syleFlags & FRAME_FLAT)
    {
        SetFgColor(sunken ? bgColor : fgColor);
        MovePenTo(frame.left, frame.bottom - 1.0f);
        DrawLine(PPoint( frame.left, frame.top));
        DrawLine(PPoint(frame.right - 1.0f, frame.top));
        DrawLine(PPoint(frame.right - 1.0f, frame.bottom - 1.0f));
        DrawLine(PPoint(frame.left, frame.bottom - 1.0f));
    }
    else
    {
        if (syleFlags & FRAME_THIN) {
            SetFgColor(sunken ? bgColor : fgColor);
        } else {
            SetFgColor(sunken ? bgColor : fgShadowColor);
        }

        MovePenTo(frame.left, frame.bottom - 1.0f);
        DrawLine(PPoint(frame.left, frame.top));
        DrawLine(PPoint(frame.right - 1.0f, frame.top));

        if (syleFlags & FRAME_THIN) {
            SetFgColor(sunken ? fgColor : bgColor);
        } else {
            SetFgColor(sunken ? fgColor : bgShadowColor);
        }
        DrawLine(PPoint(frame.right - 1.0f, frame.bottom - 1.0f));
        DrawLine(PPoint(frame.left, frame.bottom - 1.0f));


        if ((syleFlags & FRAME_THIN) == 0)
        {
            if (syleFlags & FRAME_ETCHED)
            {
                SetFgColor(sunken ? bgColor : fgColor);

                MovePenTo(frame.left + 1.0f, frame.bottom - 2.0f);

                DrawLine(PPoint(frame.left + 1.0f, frame.top + 1.0f));
                DrawLine(PPoint(frame.right - 2.0f, frame.top + 1.0f));

                SetFgColor(sunken ? fgColor : bgColor);

                DrawLine(PPoint(frame.right - 2.0f, frame.bottom - 2.0f));
                DrawLine(PPoint(frame.left + 1.0f, frame.bottom - 2.0f));
            }
            else
            {
                SetFgColor(sunken ? bgShadowColor : fgColor);

                MovePenTo(frame.left + 1.0f, frame.bottom - 2.0f);

                DrawLine(PPoint(frame.left + 1.0f, frame.top + 1.0f));
                DrawLine(PPoint(frame.right - 2.0f, frame.top + 1.0f));

                SetFgColor(sunken ? fgShadowColor : bgColor);

                DrawLine(PPoint(frame.right - 2.0f, frame.bottom - 2.0f));
                DrawLine(PPoint(frame.left + 1.0f, frame.bottom - 2.0f));
            }
            if ((syleFlags & FRAME_TRANSPARENT) == 0) {
                EraseRect(PRect(frame.left + 2.0f, frame.top + 2.0f, frame.right - 2.0f, frame.bottom - 2.0f));
            }
        }
        else
        {
            if ((syleFlags & FRAME_TRANSPARENT) == 0) {
                EraseRect(PRect(frame.left + 1.0f, frame.top + 1.0f, frame.right - 1.0f, frame.bottom - 1.0f));
            }
        }
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PView::DrawFrame(const PRect& frame, PGUIFrameStyle frameStyle, PGUIFrameMode mode)
{
    const PGUIStyle* style = GetStyle();
    if (style == nullptr) {
        PERROR_THROW_CODE(PErrorCode::NOENT);
    }
    style->DrawFrame(*this, frame, frameStyle, mode);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PRect PView::GetFrameInsets(PGUIFrameStyle frameStyle, PGUIFrameMode mode) const
{
    const PGUIStyle* style = GetStyle();
    if (style == nullptr) {
        PERROR_THROW_CODE(PErrorCode::NOENT);
    }
    return style->GetFrameInsets(frameStyle, mode);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PFontHeight PView::GetFontHeight() const
{
    if (m_Font != nullptr)
    {
        return m_Font->GetHeight();
    }
    else
    {
        PFontHeight height;
        height.ascender  = 0.0f;
        height.descender = 0.0f;
        height.line_gap  = 0.0f;
        return height;
    }    
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

float PView::GetStringWidth(const char* string, size_t length) const
{
    if (m_Font != nullptr) {
        return m_Font->GetStringWidth(string, length);
    } else {
        return 0.0f;
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PView::Flush()
{
    PApplication* app = GetApplication();
    if (app != nullptr) {
        app->Flush();
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PView::Sync()
{
    PApplication* app = GetApplication();
    if (app != nullptr) {
        app->Sync();
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

Ptr<const PFont> PView::GetInitialFont()
{
    PApplication* application = PApplication::GetCurrentApplication();

    if (application == nullptr) {
        PERROR_THROW_CODE(PErrorCode::NOENT);
    }
    return application->GetStandardFont(PFontID::e_FontLarge);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PView::HandleFlagsChanged(PViewFlags changedFlags)
{
    if (!HasFlags(PViewFlag::Eavesdropper) && !changedFlags.HasAny(PViewFlag::Eavesdropper))
    {
        Post<ASViewSetFlags>(GetFlags());
        if (changedFlags.HasAny(PVIEW_COLOR_TRANSFORM_INHERITANCE_FLAGS))
        {
            const Ptr<PView> parent = GetParent();

            if (parent != nullptr) {
                BindColorTransforms(parent->GetEffectiveColorTransforms(), changedFlags & PVIEW_COLOR_TRANSFORM_INHERITANCE_FLAGS);
            }
        }
    }
    if (changedFlags.HasAny(PViewFlag::IgnoreWhenHidden) && !IsVisible())
    {
        const Ptr<PView> parent = GetParent();
        if (parent != nullptr)
        {
            parent->PreferredSizeChanged();
            parent->InvalidateLayout();
        }
    }
    OnFlagsChanged(changedFlags);
}

///////////////////////////////////////////////////////////////////////////////
/// The IgnoreParent bits also identify channels in a change mask. A local
/// writer knows which value changed before descendants see the in-place edit.
///////////////////////////////////////////////////////////////////////////////

void PView::SetLocalColorTransform(PViewFlag channel, ColorTransformMember member, const PColorTransform& transform)
{
    const bool  first       = m_LocalColorTransforms == nullptr;
    const bool  inherited   = m_ColorTransformSource == ColorTransformSource::Inherited;

    if (first)
    {
        if (transform.IsIdentity()) {
            return;
        }
        Ptr<ColorTransforms> local = ptr_new<ColorTransforms>();

        if (inherited) {
            BeginComposingColorTransforms();
        }
        m_LocalColorTransforms = std::move(local);
    }
    else if ((*m_LocalColorTransforms).*member == transform)
    {
        return;
    }
    (*m_LocalColorTransforms).*member = transform;

    if (HasFlags(PViewFlag::Eavesdropper)) {
        return;
    }
    if (m_ColorTransformSource == ColorTransformSource::Local)
    {
        PropagateColorTransforms(channel, first);
    }
    else
    {
        const Ptr<PView> parent = GetParent();

        UpdateComposedColorTransforms(parent->GetEffectiveColorTransforms(), channel, inherited);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// Only an unfiltered child without local storage can follow a whole group.
/// Even an ignored identity transform could change in place later.
///////////////////////////////////////////////////////////////////////////////

void PView::BindColorTransforms(const Ptr<ColorTransforms>& parent, PViewFlags affected)
{
    if (m_ColorTransformSource == ColorTransformSource::Composed)
    {
        UpdateComposedColorTransforms(parent, affected, false);
    }
    else if (parent == nullptr || HasFlagsAll(PVIEW_COLOR_TRANSFORM_INHERITANCE_FLAGS))
    {
        SetColorTransformSource(ColorTransformSource::Local, nullptr);
    }
    else if (m_LocalColorTransforms == nullptr && !HasFlags(PVIEW_COLOR_TRANSFORM_INHERITANCE_FLAGS))
    {
        SetColorTransformSource(ColorTransformSource::Inherited, parent);
    }
    else
    {
        BeginComposingColorTransforms();
        UpdateComposedColorTransforms(parent, affected, true);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// Rebind descendants even when the new group currently produces identical
/// colors. The previous owner can subsequently change its group in place.
///////////////////////////////////////////////////////////////////////////////

void PView::SetColorTransformSource(ColorTransformSource source, Ptr<ColorTransforms> transforms)
{
    if (m_ColorTransformSource == source && m_EffectiveColorTransforms == transforms) {
        return;
    }
    const Ptr<ColorTransforms>& previous    = GetEffectiveColorTransforms();
    const Ptr<ColorTransforms>& next        = (source == ColorTransformSource::Local) ? m_LocalColorTransforms : transforms;

    PViewFlags changed;

    if (ReadTransform(previous, &ColorTransforms::Foreground) != ReadTransform(next, &ColorTransforms::Foreground)) {
        changed |= PViewFlag::IgnoreParentColorTransform;
    }
    if (ReadTransform(previous, &ColorTransforms::DrawingBrush) != ReadTransform(next, &ColorTransforms::DrawingBrush)) {
        changed |= PViewFlag::IgnoreParentDrawingBrushColorTransform;
    }
    if (ReadTransform(previous, &ColorTransforms::Background) != ReadTransform(next, &ColorTransforms::Background)) {
        changed |= PViewFlag::IgnoreParentBackgroundColorTransform;
    }
    m_ColorTransformSource = source;
    m_EffectiveColorTransforms = std::move(transforms);
    PropagateColorTransforms(changed, true);
}

///////////////////////////////////////////////////////////////////////////////
/// Start with the previous output so that unmodified channels need no
/// recalculation and changed channels can be compared before publishing.
///////////////////////////////////////////////////////////////////////////////

void PView::BeginComposingColorTransforms()
{
    const Ptr<ColorTransforms>& previous    = GetEffectiveColorTransforms();
    Ptr<ColorTransforms>        composed    = ptr_new<ColorTransforms>();

    if (previous != nullptr)
    {
        composed->Foreground = previous->Foreground;
        composed->DrawingBrush = previous->DrawingBrush;
        composed->Background = previous->Background;
    }
    m_EffectiveColorTransforms = std::move(composed);
    m_ColorTransformSource = ColorTransformSource::Composed;
}

///////////////////////////////////////////////////////////////////////////////
/// A composed group belongs to this view for the rest of the attachment.
/// Descendants can read it but only its owner updates its matrices.
///////////////////////////////////////////////////////////////////////////////

void PView::UpdateComposedColorTransforms(const Ptr<ColorTransforms>& parent, PViewFlags affected, bool sourceChanged)
{
    PViewFlags changed;

    const auto update = [this, &parent, &changed](PViewFlag channel, ColorTransformMember member)
    {
        const PColorTransform&  local       = ReadTransform(m_LocalColorTransforms, member);
        const PColorTransform&  inherited   = HasFlags(channel) ? PColorTransform::identity : ReadTransform(parent, member);
        PColorTransform&        effective   = (*m_EffectiveColorTransforms).*member;

        const auto assign = [&effective, &changed, channel](const PColorTransform& value)
        {
            if (effective != value)
            {
                effective = value;
                changed |= channel;
            }
        };

        if (inherited.IsIdentity()) {
            assign(local);
        } else if (local.IsIdentity()) {
            assign(inherited);
        } else {
            assign(inherited * local);
        }
    };

    if (affected.Has(PViewFlag::IgnoreParentColorTransform)) {
        update(PViewFlag::IgnoreParentColorTransform, &ColorTransforms::Foreground);
    }
    if (affected.Has(PViewFlag::IgnoreParentDrawingBrushColorTransform)) {
        update(PViewFlag::IgnoreParentDrawingBrushColorTransform, &ColorTransforms::DrawingBrush);
    }
    if (affected.Has(PViewFlag::IgnoreParentBackgroundColorTransform)) {
        update(PViewFlag::IgnoreParentBackgroundColorTransform, &ColorTransforms::Background);
    }
    PropagateColorTransforms(changed, sourceChanged);
}

///////////////////////////////////////////////////////////////////////////////
/// Inherited groups already contain the new values. Forward the owner's mask
/// without comparing a matrix with itself or acquiring another reference.
///////////////////////////////////////////////////////////////////////////////

void PView::PropagateColorTransforms(PViewFlags changed, bool sourceChanged)
{
    if (changed.Empty() && !sourceChanged) {
        return;
    }
    const Ptr<ColorTransforms>& transforms = GetEffectiveColorTransforms();

    if (changed.Has(PViewFlag::IgnoreParentColorTransform)) {
        Post<ASViewSetColorTransform>(ReadTransform(transforms, &ColorTransforms::Foreground));
    }
    if (changed.Has(PViewFlag::IgnoreParentDrawingBrushColorTransform)) {
        Post<ASViewSetDrawingBrushColorTransform>(ReadTransform(transforms, &ColorTransforms::DrawingBrush));
    }
    if (changed.Has(PViewFlag::IgnoreParentBackgroundColorTransform)) {
        Post<ASViewSetBackgroundColorTransform>(ReadTransform(transforms, &ColorTransforms::Background));
    }
    for (const Ptr<PView>& child : m_ChildrenList)
    {
        if (child->HasFlags(PViewFlag::Eavesdropper)) {
            continue;
        }
        if (child->m_ColorTransformSource == ColorTransformSource::Inherited)
        {
            if (sourceChanged)
            {
                child->m_EffectiveColorTransforms = transforms;
                child->m_ColorTransformSource = (transforms != nullptr) ? ColorTransformSource::Inherited : ColorTransformSource::Local;
            }
            child->PropagateColorTransforms(changed, sourceChanged);
        }
        else if (child->m_ColorTransformSource == ColorTransformSource::Composed)
        {
            const PViewFlags affected = changed & ~child->m_Flags;

            if (!affected.Empty()) {
                child->UpdateComposedColorTransforms(transforms, affected, false);
            }
        }
        else if (sourceChanged && transforms != nullptr)
        {
            child->BindColorTransforms(transforms, changed);
        }
    }
}

///////////////////////////////////////////////////////////////////////////////
/// Called from ViewBase::LinkChild() to tell the view that it has been
/// attached to a parent.
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PView::HandleAddedToParent(Ptr<PView> parent, size_t index)
{
    const Ptr<ColorTransforms>& transforms = parent->GetEffectiveColorTransforms();

    if (transforms != nullptr && !HasFlags(PViewFlag::Eavesdropper)) {
        BindColorTransforms(transforms, PVIEW_COLOR_TRANSFORM_INHERITANCE_FLAGS);
    }
    UpdatePosition(PView::UpdatePositionNotifyServer::IfChanged);
    if (!parent->IsVisible()) {
        Show(false);
    }
    if (parent->HasFlags(PViewFlag::IsAttachedToScreen))
    {
        parent->InvalidateLayout();

        PApplication* app = parent->GetApplication();

        if (app != nullptr)
        {
            HandlePreAttachToScreen(app);

            if (!HasFlags(PViewFlag::Eavesdropper)) {
                app->AddChildView(parent, ptr_tmp_cast(this), index);
            } else {
                app->InvalidatePointerPaths();
            }
            HandleAttachedToScreen(app);
        }
    }
    OnAttachedToParent(parent);
}

///////////////////////////////////////////////////////////////////////////////
/// Called from ViewBase::UnlinkChild() to tell the view that it has been
/// detached from the parent.
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////
    
void PView::HandleRemovedFromParent(Ptr<PView> parent)
{
    if (m_ColorTransformSource != ColorTransformSource::Local) {
        SetColorTransformSource(ColorTransformSource::Local, nullptr);
    }
    if (!parent->IsVisible()) {
        Show(true);
    }
    if (parent->HasFlags(PViewFlag::IsAttachedToScreen)) {
        parent->InvalidateLayout();
    }
    OnDetachedFromParent(parent);
    if (HasFlags(PViewFlag::Eavesdropper))
    {
        if (HasFlags(PViewFlag::IsAttachedToScreen)) {
            GetApplication()->InvalidatePointerPaths();
        }
    }
    else
    {
        if (HasFlags(PViewFlag::IsAttachedToScreen)) {
            GetApplication()->RemoveView(ptr_tmp_cast(this));
        }
        UpdatePosition(PView::UpdatePositionNotifyServer::IfChanged);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PView::HandlePreAttachToScreen(PApplication* app)
{
    MergeFlags(PViewFlag::IsAttachedToScreen);
    app->AddHandler(ptr_tmp_cast(this));
    AttachedToScreen();

    OnStyleChanged();
    NotifyStyleScreenAttachmentChanged(true);
    PreferredSizeChanged();

    for (Ptr<PView> child : m_ChildrenList) {
        child->HandlePreAttachToScreen(app);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PView::HandleAttachedToScreen(PApplication* app)
{
    for (Ptr<PView> child : m_ChildrenList) {
        child->HandleAttachedToScreen(app);
    }
    if (!m_IsLayoutValid) {
        app->RegisterViewForLayout(ptr_tmp_cast(this));
    }
    AllAttachedToScreen();
}

///////////////////////////////////////////////////////////////////////////////
/// Called from Application::RemoveView() to tell the view that it has been
/// detached from the screen.
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PView::HandleDetachedFromScreen()
{
    NotifyStyleScreenAttachmentChanged(false);
    DetachedFromScreen();
    for (Ptr<PView> child : m_ChildrenList) {
        child->HandleDetachedFromScreen();
    }
    AllDetachedFromScreen();
}    

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PView::NotifyStyleScreenAttachmentChanged(bool attached)
{
    PViewStyleBase* viewStyle = dynamic_cast<PViewStyleBase*>(this);
    if (viewStyle != nullptr) {
        viewStyle->HandleScreenAttachmentChanged(attached);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PView::HandlePaint(const PRect& updateRect)
{
    const PRect frame = updateRect;
    if (m_BeginPainCount++ == 0) {
        Post<ASViewBeginUpdate>();
    }
    if (VFPaint.Empty()) {
        OnPaint(frame);
    } else {
        VFPaint(this, frame);
    }
    if (--m_BeginPainCount == 0) {
        Post<ASViewEndUpdate>();
    }        
    if (m_SyncOnNextPaint)
    {
        m_SyncOnNextPaint = false;
        Sync();
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PBrushData PView::GetServerBrushData(const PBrush& brush) const
{
    if (m_ServerHandle == INVALID_HANDLE) {
        return PBrush::zero.GetServerData();
    }
    if (brush.IsValid())
    {
        PApplication* owner = brush.GetApplication();
        if (owner == nullptr) {
            PERROR_THROW_CODE(PErrorCode::NOENT);
        }
        PApplication* application = GetApplication();
        if (application != nullptr && application != owner) {
            PERROR_THROW_CODE(PErrorCode::INVAL);
        }
    }
    return brush.GetServerData();
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PView::FillTextBackground(const PRect& rect, const PBrush& backgroundBrush)
{
    if (backgroundBrush.IsValid() && backgroundBrush.GetStyle() != PBrushStyle::None) {
        FillRect(rect, backgroundBrush);
    } else {
        EraseRect(rect);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PView::UpdateRingSize()
{
    if (m_WidthRing == nullptr && m_HeightRing == nullptr)
    {
        if (m_LocalPrefSize[int(PPrefSizeType::Smallest)] != m_PreferredSizes[int(PPrefSizeType::Smallest)] || m_LocalPrefSize[int(PPrefSizeType::Greatest)] != m_PreferredSizes[int(PPrefSizeType::Greatest)])
        {
            m_PreferredSizes[int(PPrefSizeType::Smallest)] = m_LocalPrefSize[int(PPrefSizeType::Smallest)];
            m_PreferredSizes[int(PPrefSizeType::Greatest)] = m_LocalPrefSize[int(PPrefSizeType::Greatest)];

            SignalPreferredSizeChanged(ptr_tmp_cast(this));
            Ptr<PView> parent = GetParent();
            if (parent != nullptr)
            {
                parent->PreferredSizeChanged();
                parent->InvalidateLayout();
            }          
        }
    }
    else
    {
        PPoint ringSizes[int(PPrefSizeType::Count)];
        //// Calculate ring with. ////
        if (m_WidthRing == nullptr)
        {
            for (int i = 0; i < int(PPrefSizeType::Count); ++i) {
                ringSizes[i].x = m_LocalPrefSize[i].x;
            }
        }
        else
        {
            PView* member = this;
            do
            {
                for (int i = 0; i < int(PPrefSizeType::Count); ++i)
                {
                    if (member->m_LocalPrefSize[i].x > ringSizes[i].x) ringSizes[i].x = member->m_LocalPrefSize[i].x;
                }
                member = member->m_WidthRing;
            } while (member != this);
        }
        //// Calculate ring height. ////
        if (m_HeightRing == nullptr)
        {
            for (int i = 0; i < int(PPrefSizeType::Count); ++i) {
                ringSizes[i].y = m_LocalPrefSize[i].y;
            }
        }
        else
        {
            PView* member = this;
            do
            {
                for (int i = 0; i < int(PPrefSizeType::Count); ++i)
                {
                    if (member->m_LocalPrefSize[i].y > ringSizes[i].y) ringSizes[i].y = member->m_LocalPrefSize[i].y;
                }
                member = member->m_HeightRing;
            } while (member != this);
        }

        std::set<Ptr<PView>> modifiedViews;

        if (m_WidthRing != nullptr)
        {
            PView* member = this;
            do
            {
                bool modified = false;
                for (int i = 0; i < int(PPrefSizeType::Count); ++i)
                {
                    if (ringSizes[i].x != member->m_PreferredSizes[i].x)
                    {
                        modified = true;
                        member->m_PreferredSizes[i].x = ringSizes[i].x;
                    }
                }
                if (modified) {
                    modifiedViews.insert(ptr_tmp_cast(member));
                }
                member = member->m_WidthRing;
            } while (member != this);
        }
        else
        {
            bool modified = false;
            for (int i = 0; i < int(PPrefSizeType::Count); ++i)
            {
                if (m_LocalPrefSize[i].x != m_PreferredSizes[i].x)
                {
                    modified = true;
                    m_PreferredSizes[i].x = m_LocalPrefSize[i].x;
                }
            }
            if (modified) {
                modifiedViews.insert(ptr_tmp_cast(this));
            }
        }

        if (m_HeightRing != nullptr)
        {
            PView* member = this;
            do
            {
                bool modified = false;
                for (int i = 0; i < int(PPrefSizeType::Count); ++i)
                {
                    if (ringSizes[i].y != member->m_PreferredSizes[i].y)
                    {
                        modified = true;
                        member->m_PreferredSizes[i].y = ringSizes[i].y;
                    }
                }
                if (modified) {
                    modifiedViews.insert(ptr_tmp_cast(member));
                }
                member = member->m_HeightRing;
            } while (member != this);
        }
        else
        {
            bool modified = false;
            for (int i = 0; i < int(PPrefSizeType::Count); ++i)
            {
                if (m_LocalPrefSize[i].y != m_PreferredSizes[i].y)
                {
                    modified = true;
                    m_PreferredSizes[i].y = m_LocalPrefSize[i].y;
                }
            }
            if (modified) {
                modifiedViews.insert(ptr_tmp_cast(this));
            }
        }

        std::set<Ptr<PView>> notifiedParents;
        for (Ptr<PView> modifiedView : modifiedViews)
        {
            modifiedView->SignalPreferredSizeChanged(modifiedView);
            Ptr<PView> parent = modifiedView->GetParent();
            if (parent != nullptr) {
                notifiedParents.insert(parent);
            }
        }
        modifiedViews.clear();

        for (Ptr<PView> modifiedParent : notifiedParents)
        {
            modifiedParent->PreferredSizeChanged();
            modifiedParent->InvalidateLayout();
        }
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PView::SetVScrollBar(PScrollBar* scrollBar)
{
    m_VScrollBar = scrollBar;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PView::SetHScrollBar(PScrollBar* scrollBar)
{
    m_HScrollBar = scrollBar;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PView::SetFrameInternal(const PRect& frame, bool notifyServer)
{
    if (frame == m_Frame) {
        return;
    }
    const PPoint deltaSize = frame.Size() - m_Frame.Size();
    const PPoint deltaPos = frame.TopLeft() - m_Frame.TopLeft();

    m_Frame = frame;

    UpdatePosition(notifyServer ? PView::UpdatePositionNotifyServer::Always : PView::UpdatePositionNotifyServer::Never);
    if (deltaSize != PPoint(0.0f, 0.0f) || deltaPos != PPoint(0.0f, 0.0f)) {
        InvalidatePointerHitTest();
    }
    if (deltaSize != PPoint(0.0f, 0.0f))
    {
        OnFrameSized(deltaSize);
        SignalFrameSized(deltaSize, ptr_tmp_cast(this));
    }
    if (deltaPos != PPoint(0.0f, 0.0f))
    {
        OnFrameMoved(deltaPos);
        SignalFrameMoved(deltaPos, ptr_tmp_cast(this));
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PView::UpdatePosition(UpdatePositionNotifyServer notifyMode)
{
    PPoint newOffset;
    PPoint newScreenPos;
    {
        Ptr<PView> parent = m_Parent.Lock();
        if (parent != nullptr && !parent->HasFlags(PViewFlag::WillDraw)) {
            newOffset = parent->m_PositionOffset + parent->m_Frame.TopLeft();
        } else {
            newOffset = PPoint(0.0f, 0.0f);
        }
        if (parent == nullptr) {
            newScreenPos = (m_ServerHandle == INVALID_HANDLE) ? m_Frame.TopLeft() : m_ScreenPos;
        } else {
            newScreenPos = parent->m_ScreenPos + parent->m_ScrollOffset + m_Frame.TopLeft();
        }
    }
    if (notifyMode == PView::UpdatePositionNotifyServer::Always || (notifyMode == PView::UpdatePositionNotifyServer::IfChanged && newOffset != m_PositionOffset))
    {
        m_PositionOffset = newOffset;
        if (m_ServerHandle != INVALID_HANDLE) {
            Post<ASViewSetFrame>(m_Frame + m_PositionOffset);
        }
    }
    PPoint deltaScreenPos = m_ScreenPos - newScreenPos;
    m_ScreenPos = newScreenPos;

    for (Ptr<PView> child : m_ChildrenList) {
        child->UpdatePosition((notifyMode == PView::UpdatePositionNotifyServer::Never) ? PView::UpdatePositionNotifyServer::Never : PView::UpdatePositionNotifyServer::IfChanged);
    }
    if (deltaScreenPos.x != 0.0f || deltaScreenPos.y != 0.0f) {
        OnScreenFrameMoved(deltaScreenPos);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

Ptr<PView> PView::FindPointerTarget(const PPoint& position)
{
    if (m_ServerCreationFailed || !IsVisible() || m_HitMode == PViewHitMode::IgnoreRecursive || !HitTest(position)) {
        return nullptr;
    }
    if (m_ShapeRegion != nullptr)
    {
        const PPoint normalizedPosition = position + m_ScrollOffset;
        if (!std::any_of(
            m_ShapeRegion->m_Rects.begin(),
            m_ShapeRegion->m_Rects.end(),
            [normalizedPosition](const PIRect& rect) { return PRect(rect).DoIntersect(normalizedPosition); })) {
            return nullptr;
        }
    }

    for (Ptr<PView> child : p_reverse_ranged(m_ChildrenList))
    {
        Ptr<PView> targetView = child->FindPointerTarget(child->ConvertFromParent(position));
        if (targetView != nullptr) {
            return targetView;
        }
    }
    return (m_HitMode == PViewHitMode::HitTest) ? ptr_tmp_cast(this) : nullptr;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PView::PointerEventPath PView::BuildPointerEventPath()
{
    PointerEventPath path;
    for (Ptr<PView> view = ptr_tmp_cast(this); view != nullptr; view = view->GetParent()) {
        path.push_back(view);
    }
    return path;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PView::DispatchPointerBoundaryEvents(const PPointerEvent& pointerEvent, PointerEventPathSpan previousPath, PointerEventPathSpan targetPath)
{
    // Paths are ordered from target to root, so the common suffix contains
    // ancestors that the pointer did not leave or enter.
    size_t sharedAncestorCount = 0;
    while (sharedAncestorCount < previousPath.size() && sharedAncestorCount < targetPath.size()
        && previousPath[previousPath.size() - sharedAncestorCount - 1] == targetPath[targetPath.size() - sharedAncestorCount - 1])
    {
        sharedAncestorCount++;
    }

    const size_t exitedViewCount = previousPath.size() - sharedAncestorCount;
    const size_t enteredViewCount = targetPath.size() - sharedAncestorCount;
    const Ptr<PView> previousTarget = previousPath.empty() ? nullptr : previousPath.front();
    const Ptr<PView> target = targetPath.empty() ? nullptr : targetPath.front();

    if (previousTarget != target && previousTarget != nullptr)
    {
        PPointerEvent outEvent = pointerEvent;
        outEvent.EventType = PPointerEventType::Out;
        previousPath.front()->DispatchPointerEvent(outEvent, previousPath, true);
    }

    if (!previousPath.empty())
    {
        for (size_t index = 0; index < exitedViewCount; ++index)
        {
            const PointerEventPathSpan  leavePath   = previousPath.subspan(index);
            PPointerEvent               leaveEvent  = pointerEvent;
            leaveEvent.EventType = PPointerEventType::Leave;
            leavePath.front()->DispatchPointerEvent(leaveEvent, leavePath, false);
        }
    }

    if (previousTarget != target && target != nullptr)
    {
        PPointerEvent overEvent = pointerEvent;
        overEvent.EventType = PPointerEventType::Over;
        targetPath.front()->DispatchPointerEvent(overEvent, targetPath, true);
    }

    if (!targetPath.empty())
    {
        for (size_t index = enteredViewCount; index > 0; --index)
        {
            const PointerEventPathSpan  enterPath   = targetPath.subspan(index - 1);
            PPointerEvent               enterEvent  = pointerEvent;
            enterEvent.EventType = PPointerEventType::Enter;
            enterPath.front()->DispatchPointerEvent(enterEvent, enterPath, false);
        }
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PView::DispatchPointerEvent(const PPointerEvent& pointerEvent)
{
    DispatchPointerEvent(pointerEvent, BuildPointerEventPath(), true);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PView::DispatchPointerEvent(const PPointerEvent& pointerEvent, PointerEventPathSpan path, bool bubbles)
{
    if (path.empty()) {
        return;
    }

    PPointerEvent dispatchedEvent = pointerEvent;

    for (size_t index = path.size(); index > 1; --index) {
        path[index - 1]->DispatchPointerEventPhase(dispatchedEvent, PEventPhase::Capture);
    }

    path.front()->DispatchPointerEventPhase(dispatchedEvent, PEventPhase::Target);

    if (bubbles)
    {
        for (size_t index = 1; index < path.size(); ++index) {
            path[index]->DispatchPointerEventPhase(dispatchedEvent, PEventPhase::Bubble);
        }
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PView::DispatchPointerEventPhase(PPointerEvent& pointerEvent, PEventPhase phase)
{
    if (!IsEventPhaseEnabled(phase)) {
        return;
    }

    pointerEvent.ViewPosition = ConvertFromScreen(pointerEvent.ScreenPosition);

    switch (pointerEvent.EventType)
    {
        case PPointerEventType::Invalid:
            break;

        case PPointerEventType::Down:
            DispatchPointerDown(pointerEvent.PointerID, pointerEvent, phase);
            break;

        case PPointerEventType::Up:
            DispatchPointerUp(pointerEvent.PointerID, pointerEvent, phase);
            break;

        case PPointerEventType::Move:
            DispatchPointerMove(pointerEvent.PointerID, pointerEvent, phase);
            break;

        case PPointerEventType::Wheel:
            DispatchPointerWheel(pointerEvent.PointerID, pointerEvent, phase);
            break;

        case PPointerEventType::Cancel:
            DispatchPointerCancel(pointerEvent.PointerID, pointerEvent, phase);
            break;

        case PPointerEventType::LongPress:
            DispatchPointerLongPress(pointerEvent.PointerID, pointerEvent, phase);
            break;

        case PPointerEventType::Tap:
            DispatchPointerTap(pointerEvent.PointerID, pointerEvent, phase);
            break;

        case PPointerEventType::Enter:
            DispatchPointerEnter(pointerEvent.PointerID, pointerEvent, phase);
            break;

        case PPointerEventType::Leave:
            DispatchPointerLeave(pointerEvent.PointerID, pointerEvent, phase);
            break;

        case PPointerEventType::Over:
            DispatchPointerOver(pointerEvent.PointerID, pointerEvent, phase);
            break;

        case PPointerEventType::Out:
            DispatchPointerOut(pointerEvent.PointerID, pointerEvent, phase);
            break;
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PView::DispatchPointerDown(PPointerID pointerID, const PPointerEvent& pointerEvent, PEventPhase phase)
{
    if (VFPointerDown.Empty()) {
        OnPointerDown(pointerID, pointerEvent.ViewPosition, pointerEvent, phase);
    } else {
        VFPointerDown(this, pointerID, pointerEvent.ViewPosition, pointerEvent, phase);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PView::DispatchPointerUp(PPointerID pointerID, const PPointerEvent& pointerEvent, PEventPhase phase)
{
    if (VFPointerUp.Empty()) {
        OnPointerUp(pointerID, pointerEvent.ViewPosition, pointerEvent, phase);
    } else {
        VFPointerUp(this, pointerID, pointerEvent.ViewPosition, pointerEvent, phase);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PView::DispatchPointerMove(PPointerID pointerID, const PPointerEvent& pointerEvent, PEventPhase phase)
{
    if (VFPointerMove.Empty()) {
        OnPointerMove(pointerID, pointerEvent.ViewPosition, pointerEvent, phase);
    } else {
        VFPointerMove(this, pointerID, pointerEvent.ViewPosition, pointerEvent, phase);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PView::DispatchPointerWheel(PPointerID pointerID, PPointerEvent& pointerEvent, PEventPhase phase)
{
    if (VFPointerWheel.Empty()) {
        pointerEvent.WheelDelta = OnPointerWheel(pointerID, pointerEvent.ViewPosition, pointerEvent, phase);
    } else {
        pointerEvent.WheelDelta = VFPointerWheel(this, pointerID, pointerEvent.ViewPosition, pointerEvent, phase);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PView::DispatchPointerCancel(PPointerID pointerID, const PPointerEvent& pointerEvent, PEventPhase phase)
{
    if (VFPointerCancel.Empty()) {
        OnPointerCancel(pointerID, pointerEvent.ViewPosition, pointerEvent, phase);
    } else {
        VFPointerCancel(this, pointerID, pointerEvent.ViewPosition, pointerEvent, phase);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PView::DispatchPointerLongPress(PPointerID pointerID, const PPointerEvent& pointerEvent, PEventPhase phase)
{
    if (VFPointerLongPress.Empty()) {
        OnPointerLongPress(pointerID, pointerEvent.ViewPosition, pointerEvent, phase);
    } else {
        VFPointerLongPress(this, pointerID, pointerEvent.ViewPosition, pointerEvent, phase);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PView::DispatchPointerTap(PPointerID pointerID, const PPointerEvent& pointerEvent, PEventPhase phase)
{
    if (VFPointerTap.Empty()) {
        OnPointerTap(pointerID, pointerEvent.ViewPosition, pointerEvent, phase);
    } else {
        VFPointerTap(this, pointerID, pointerEvent.ViewPosition, pointerEvent, phase);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PView::DispatchPointerEnter(PPointerID pointerID, const PPointerEvent& pointerEvent, PEventPhase phase)
{
    if (VFPointerEnter.Empty()) {
        OnPointerEnter(pointerID, pointerEvent.ViewPosition, pointerEvent, phase);
    } else {
        VFPointerEnter(this, pointerID, pointerEvent.ViewPosition, pointerEvent, phase);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PView::DispatchPointerLeave(PPointerID pointerID, const PPointerEvent& pointerEvent, PEventPhase phase)
{
    if (VFPointerLeave.Empty()) {
        OnPointerLeave(pointerID, pointerEvent.ViewPosition, pointerEvent, phase);
    } else {
        VFPointerLeave(this, pointerID, pointerEvent.ViewPosition, pointerEvent, phase);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PView::DispatchPointerOver(PPointerID pointerID, const PPointerEvent& pointerEvent, PEventPhase phase)
{
    if (VFPointerOver.Empty()) {
        OnPointerOver(pointerID, pointerEvent.ViewPosition, pointerEvent, phase);
    } else {
        VFPointerOver(this, pointerID, pointerEvent.ViewPosition, pointerEvent, phase);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PView::DispatchPointerOut(PPointerID pointerID, const PPointerEvent& pointerEvent, PEventPhase phase)
{
    if (VFPointerOut.Empty()) {
        OnPointerOut(pointerID, pointerEvent.ViewPosition, pointerEvent, phase);
    } else {
        VFPointerOut(this, pointerID, pointerEvent.ViewPosition, pointerEvent, phase);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PView::HandleKeyboardEvent(const PKeyEvent& keyEvent, const PString& text)
{
    switch (keyEvent.EventID)
    {
        case PInputEventID::KeyDown:
            DispatchKeyDown(keyEvent.KeyCode, text, keyEvent);
            break;

        case PInputEventID::KeyUp:
            DispatchKeyUp(keyEvent.KeyCode, text, keyEvent);
            break;

        default:
            break;
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PView::DispatchKeyDown(PKeyCodes keyCode, const PString& text, const PKeyEvent& keyEvent)
{
    if (VFKeyDown.Empty()) {
        OnKeyDown(keyCode, text, keyEvent);
    } else {
        VFKeyDown(this, keyCode, text, keyEvent);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PView::DispatchKeyUp(PKeyCodes keyCode, const PString& text, const PKeyEvent& keyEvent)
{
    if (VFKeyUp.Empty()) {
        OnKeyUp(keyCode, text, keyEvent);
    } else {
        VFKeyUp(this, keyCode, text, keyEvent);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PView::HandleFrameChanged(const PRect& frame)
{
    SetFrameInternal(frame, false);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PView::HandleScreenPositionChanged(const PPoint& screenPosition)
{
    if (screenPosition != m_ScreenPos)
    {
        const PPoint deltaScreenPos = m_ScreenPos - screenPosition;
        m_ScreenPos = screenPosition;

        for (Ptr<PView> child : m_ChildrenList) {
            child->UpdatePosition(PView::UpdatePositionNotifyServer::Never);
        }
        InvalidatePointerHitTest();
        OnScreenFrameMoved(deltaScreenPos);
    }
}
