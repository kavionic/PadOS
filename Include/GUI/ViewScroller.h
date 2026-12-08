// This file is part of PadOS.
//
// Copyright (c) 2020-2025 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////
// Created: 29.08.2020 00:30

#pragma once

#include <GUI/View.h>
#include <Utils/InertialScroller.h>

class PViewScroller;


namespace osi
{

class ViewScrollerSignalTarget : public SignalTarget
{
public:
    ViewScrollerSignalTarget();

    void SetViewScroller(PViewScroller* viewScroller) { m_ViewScroller = viewScroller; }

    Ptr<PView>   SetScrolledView(Ptr<PView> view);
    Ptr<PView>   GetScrolledView() const { return m_ScrolledView.Lock(); }

    void BeginSwipe(const PPoint& position);
    void SwipeMove(const PPoint& position);
    void EndSwipe();
    PPoint ScrollBy(const PPoint& offset);
    void ApplyLayoutOffset(const PPoint& offset);

private:
    friend class ::PViewScroller;

    void    ScrollViewTo(PView& view, const PPoint& position);
    void    UpdateScroller();
    void    SlotInertialScrollUpdate(const PPoint& position);
    void    SlotViewScrolled(const PPoint& offset, Ptr<PView> view);

    PInertialScroller    m_InertialScroller;

    PViewScroller* m_ViewScroller;

    WeakPtr<PView>  m_ScrolledView;
    bool            m_IsSynchronizingScroll = false;
};

} // namespace osi

class PViewScroller
{
public:
    PViewScroller();

    static PViewScroller* GetViewScroller(PView* view);

    PInertialScroller::State GetInertialScrollerState() const { return m_Handler.m_InertialScroller.GetState(); }

    void  SetMaxHOverscroll(float value)    { m_Handler.m_InertialScroller.SetMaxHOverscroll(value); }
    float GetMaxHOverscroll() const         { return m_Handler.m_InertialScroller.GetMaxHOverscroll(); }

    void  SetMaxVOverscroll(float value)    { m_Handler.m_InertialScroller.SetMaxVOverscroll(value); }
    float GetMaxVOverscroll() const         { return m_Handler.m_InertialScroller.GetMaxVOverscroll(); }

    void  SetMaxOverscroll(float horizontal, float vertical) { m_Handler.m_InertialScroller.SetMaxOverscroll(horizontal, vertical); }

    void    SetStartScrollThreshold(float threshold) { m_Handler.m_InertialScroller.SetStartScrollThreshold(threshold); }
    float   GetStartScrollThreshold() const { return m_Handler.m_InertialScroller.GetStartScrollThreshold(); }

    void BeginSwipe(const PPoint& position)  { m_Handler.BeginSwipe(position); }
    void SwipeMove(const PPoint& position)   { m_Handler.SwipeMove(position); }
    void EndSwipe()                         { m_Handler.EndSwipe(); }

    void ScrollScrolledViewTo(const PPoint& position);

    // Call after updating content geometry, before ContentSizeChanged().
    void ApplyLayoutOffset(const PPoint& offset) { m_Handler.ApplyLayoutOffset(offset); }

    virtual Ptr<PView>   SetScrolledView(Ptr<PView> view) { return m_Handler.SetScrolledView(view); }
    Ptr<PView>           GetScrolledView() const           { return m_Handler.GetScrolledView(); }

protected:
    PPoint ScrollScrolledViewBy(const PPoint& offset) { return m_Handler.ScrollBy(offset); }

private:
    osi::ViewScrollerSignalTarget  m_Handler;
};
