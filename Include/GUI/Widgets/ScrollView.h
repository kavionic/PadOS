// This file is part of PadOS.
//
// Copyright (c) 2020-2025 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////
// Created: 29.08.2020 00:30

#pragma once

#include <utility>

#include <GUI/View.h>
#include <GUI/ViewScroller.h>


class PScrollBar;

enum class PScrollBarMode : uint8_t
{
    None,
    Auto,
    AutoReserve,
    Always
};

class PScrollView : public PView, public PViewScroller
{
public:
    PScrollView(const PString& name = PString::zero, PViewFlags flags = PViewFlags::zero);
    PScrollView(PViewFactoryContext& context, const pugi::xml_node& xmlData);
    virtual ~PScrollView() override = default;

    void            SetScrollBarMode(POrientation orientation, PScrollBarMode mode);
    PScrollBarMode  GetScrollBarMode(POrientation orientation) const { return m_ScrollBars[std::to_underlying(orientation)].Mode; }
    void            SetScrollBarSteps(const PPoint& steps);
    PPoint          GetScrollBarSteps() const { return m_ScrollBarSteps; }
    void            SetScrollBarsEnabled(bool enabled);
    bool            AreScrollBarsEnabled() const { return m_ScrollBarsEnabled; }

    // From View:
    virtual void    OnLayoutChanged() override;
    virtual void    OnPointerDown(PPointerID pointerID, const PPoint& position, const PPointerEvent& event, PEventPhase phase) override;
    virtual void    OnPointerUp(PPointerID pointerID, const PPoint& position, const PPointerEvent& event, PEventPhase phase) override;
    virtual void    OnPointerMove(PPointerID pointerID, const PPoint& position, const PPointerEvent& event, PEventPhase phase) override;
    virtual PPoint  OnPointerWheel(PPointerID pointerID, const PPoint& position, const PPointerEvent& event, PEventPhase phase) override;
    virtual void    OnPointerCancel(PPointerID pointerID, const PPoint& position, const PPointerEvent& event, PEventPhase phase) override;
    virtual void    OnPointerCaptureLost(PPointerID pointerID, PPointerCaptureLostReason reason) override;
    virtual void    CalculatePreferredSize(PPoint* minSize, PPoint* maxSize, bool includeWidth, bool includeHeight) override;

    // From ViewScroller:
    virtual Ptr<PView>   SetScrolledView(Ptr<PView> view) override;

private:
    struct ScrollBarState
    {
        Ptr<PScrollBar> ScrollBar;
        PScrollBarMode  Mode    = PScrollBarMode::None;
        bool            Visible = true;
    };

    PRect   LayoutScrollBars(const PPoint& contentSize, const PRect& borders);
    void    SetScrollBarPresent(POrientation orientation, bool present);
    float   GetScrollBarThickness(POrientation orientation) const;
    void    LayoutScrollBar(POrientation orientation, const PRect& frame, float contentSize, float viewportSize);
    void    SlotContentSizeChanged();
    bool    CanScrollHorizontally() const;
    bool    CanScrollVertically() const;
    bool    ShouldCaptureScroll(const PPoint& position) const;
    bool    BeginPointerScrollTracking(PPointerID pointerID, const PPoint& position);
    void    EndPointerScrollTracking(PPointerID pointerID);

    ScrollBarState  m_ScrollBars[2];
    PPoint          m_ScrollBarSteps    = PPoint(32.0f, 32.0f);
    PPoint          m_HitPos;
    PPointerID      m_HitPointerID      = PInvalidPointerID;
    bool            m_ScrollBarsEnabled = true;
    bool            m_IsUpdatingLayout  = false;
};
