// This file is part of PadOS.
//
// Copyright (c) 2026 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////

#include <gtest/gtest.h>

#include <GUI/ViewScroller.h>
#include <Utils/InertialScroller.h>

#include "GUITest.h"

TEST(InertialScroller, LayoutOffsetPreservesCoastingVelocityWithoutPublishing)
{
    RunGUITest([](PApplication&)
    {
        PInertialScroller scroller(PPoint(-100.0f, -200.0f));
        size_t notificationCount = 0;
        scroller.SignalUpdate.Connect([&notificationCount](const PPoint&, PInertialScroller*) { ++notificationCount; });
        scroller.ScrollTo(PPoint(-500.0f, -600.0f), PPoint(300.0f, 400.0f));
        const PPoint previousVelocity = scroller.GetVelocity();
        scroller.OffsetPosition(PPoint(20.0f, -80.0f));
        EXPECT_EQ(scroller.GetState(), PInertialScroller::State::Coasting);
        EXPECT_EQ(scroller.GetValue(), PPoint(-80.0f, -280.0f));
        EXPECT_EQ(scroller.GetVelocity(), previousVelocity);
        EXPECT_EQ(notificationCount, 0u);
    });
}

TEST(InertialScroller, LayoutOffsetDoesNotCountTowardsTheDragThreshold)
{
    RunGUITest([](PApplication&)
    {
        PInertialScroller scroller;
        scroller.SetStartScrollThreshold(10.0f);
        scroller.BeginDrag(PPoint(0.0f, -100.0f), PPoint(25.0f, 25.0f));
        scroller.OffsetPosition(PPoint(0.0f, -300.0f));
        scroller.AddUpdate(PPoint(25.0f, 29.0f));
        EXPECT_EQ(scroller.GetState(), PInertialScroller::State::WaitForThreshold);
        EXPECT_EQ(scroller.GetValue(), PPoint(0.0f, -400.0f));
        scroller.AddUpdate(PPoint(25.0f, 36.0f));
        EXPECT_EQ(scroller.GetState(), PInertialScroller::State::Dragging);
    });
}

TEST(InertialScroller, ProjectedOffsetUsesCurrentBoundsAndDragOverscroll)
{
    RunGUITest([](PApplication&)
    {
        PInertialScroller scroller;
        scroller.SetScrollBounds(0.0f, -500.0f, 0.0f, 0.0f);
        scroller.SetStartScrollThreshold(0.0f);
        scroller.BeginDrag(PPoint(0.0f, -500.0f), PPoint());
        scroller.OffsetPosition(PPoint(0.0f, -100.0f));
        EXPECT_EQ(scroller.GetScrollOffset(), PPoint(0.0f, -525.0f));
        scroller.SetScrollVBounds(-600.0f, 0.0f);
        EXPECT_EQ(scroller.GetScrollOffset(), PPoint(0.0f, -600.0f));
        scroller.OffsetPosition(PPoint(0.0f, -400.0f));
        EXPECT_EQ(scroller.GetScrollOffset(), PPoint(0.0f, -640.0f));
    });
}

class PScrollerLayoutTestView : public PView
{
public:
    PScrollerLayoutTestView() : PView("scroller_layout_test") {}

    virtual PPoint CalculateContentSize() const override { return m_ContentSize; }

    void SetPendingContentSize(const PPoint& size) { m_ContentSize = size; }

private:
    PPoint m_ContentSize;
};

TEST(ViewScroller, LayoutOffsetPublishesOneCorrectionAndKeepsFractionalAnchors)
{
    RunGUITest([](PApplication&)
    {
        Ptr<PScrollerLayoutTestView> view = ptr_new<PScrollerLayoutTestView>();
        view->SetFrame(PRect(0.0f, 0.0f, 100.0f, 100.0f));
        view->SetPendingContentSize(PPoint(100.0f, 1000.0f));
        PViewScroller scroller;
        scroller.SetScrolledView(view);
        view->ScrollTo(PPoint(0.0f, -400.25f));
        size_t notificationCount = 0;
        view->SignalViewScrolled.Connect([&notificationCount](const PPoint&, Ptr<PView>) { ++notificationCount; });

        view->SetPendingContentSize(PPoint(100.0f, 1050.5f));
        scroller.ApplyLayoutOffset(PPoint(0.0f, -50.5f));
        view->ContentSizeChanged();
        EXPECT_EQ(view->GetScrollOffset(), PPoint(0.0f, -450.75f));
        EXPECT_EQ(notificationCount, 1u);
        EXPECT_EQ(scroller.GetInertialScrollerState(), PInertialScroller::State::Idle);

        view->SetPendingContentSize(PPoint(100.0f, 1051.0f));
        scroller.ApplyLayoutOffset(PPoint(0.0f, -0.5f));
        view->ContentSizeChanged();
        EXPECT_EQ(view->GetScrollOffset(), PPoint(0.0f, -451.25f));
        EXPECT_EQ(notificationCount, 2u);
    });
}

TEST(ViewScroller, LayoutOffsetClampsOnceAgainstTheNewContentBounds)
{
    RunGUITest([](PApplication&)
    {
        Ptr<PScrollerLayoutTestView> view = ptr_new<PScrollerLayoutTestView>();
        view->SetFrame(PRect(0.0f, 0.0f, 100.0f, 100.0f));
        view->SetPendingContentSize(PPoint(100.0f, 1000.0f));
        PViewScroller scroller;
        scroller.SetScrolledView(view);
        view->ScrollTo(PPoint(0.0f, -800.0f));
        size_t notificationCount = 0;
        view->SignalViewScrolled.Connect([&notificationCount](const PPoint&, Ptr<PView>) { ++notificationCount; });

        view->SetPendingContentSize(PPoint(100.0f, 400.0f));
        scroller.ApplyLayoutOffset(PPoint(0.0f, 400.0f));
        view->ContentSizeChanged();
        EXPECT_EQ(view->GetScrollOffset(), PPoint(0.0f, -300.0f));
        EXPECT_EQ(notificationCount, 1u);

        view->SetPendingContentSize(PPoint(100.0f, 200.0f));
        scroller.ApplyLayoutOffset(PPoint());
        view->ContentSizeChanged();
        EXPECT_EQ(view->GetScrollOffset(), PPoint(0.0f, -100.0f));
        EXPECT_EQ(notificationCount, 2u);
    });
}

TEST(ViewScroller, ProgrammaticScrollingStopsMotionBeforeFurtherLayoutCorrections)
{
    RunGUITest([](PApplication&)
    {
        Ptr<PScrollerLayoutTestView> view = ptr_new<PScrollerLayoutTestView>();
        view->SetFrame(PRect(0.0f, 0.0f, 100.0f, 100.0f));
        view->SetPendingContentSize(PPoint(100.0f, 1000.0f));
        PViewScroller scroller;
        scroller.SetScrolledView(view);
        scroller.SetStartScrollThreshold(0.0f);
        scroller.BeginSwipe(PPoint());
        ASSERT_EQ(scroller.GetInertialScrollerState(), PInertialScroller::State::Dragging);

        scroller.ScrollScrolledViewTo(PPoint(0.0f, -200.0f));
        EXPECT_EQ(scroller.GetInertialScrollerState(), PInertialScroller::State::Idle);
        EXPECT_EQ(view->GetScrollOffset(), PPoint(0.0f, -200.0f));
        scroller.ApplyLayoutOffset(PPoint(0.0f, -25.0f));
        EXPECT_EQ(view->GetScrollOffset(), PPoint(0.0f, -225.0f));
    });
}

TEST(ViewScroller, ExternalScrollingStopsCoastingAndPreservesFractionalOffsets)
{
    RunGUITest([](PApplication&)
    {
        Ptr<PScrollerLayoutTestView> view = ptr_new<PScrollerLayoutTestView>();
        view->SetFrame(PRect(0.0f, 0.0f, 100.0f, 100.0f));
        view->SetPendingContentSize(PPoint(100.0f, 1000.0f));
        PViewScroller scroller;
        scroller.SetScrolledView(view);
        scroller.SetStartScrollThreshold(0.0f);
        scroller.BeginSwipe(PPoint());
        scroller.EndSwipe();
        ASSERT_EQ(scroller.GetInertialScrollerState(), PInertialScroller::State::Coasting);
        size_t notificationCount = 0;
        view->SignalViewScrolled.Connect([&notificationCount](const PPoint&, Ptr<PView>) { ++notificationCount; });

        view->ScrollTo(PPoint(0.0f, -200.25f));
        EXPECT_EQ(scroller.GetInertialScrollerState(), PInertialScroller::State::Idle);
        EXPECT_EQ(view->GetScrollOffset(), PPoint(0.0f, -200.25f));
        EXPECT_EQ(notificationCount, 1u);
        scroller.ApplyLayoutOffset(PPoint(0.0f, -25.5f));
        EXPECT_EQ(view->GetScrollOffset(), PPoint(0.0f, -225.75f));
        EXPECT_EQ(notificationCount, 2u);
    });
}

TEST(ViewScroller, LayoutCorrectionsKeepCoasting)
{
    RunGUITest([](PApplication&)
    {
        Ptr<PScrollerLayoutTestView> view = ptr_new<PScrollerLayoutTestView>();
        view->SetFrame(PRect(0.0f, 0.0f, 100.0f, 100.0f));
        view->SetPendingContentSize(PPoint(100.0f, 1000.0f));
        PViewScroller scroller;
        scroller.SetScrolledView(view);
        view->ScrollTo(PPoint(0.0f, -200.0f));
        scroller.SetStartScrollThreshold(0.0f);
        scroller.BeginSwipe(PPoint());
        scroller.EndSwipe();
        ASSERT_EQ(scroller.GetInertialScrollerState(), PInertialScroller::State::Coasting);

        scroller.ApplyLayoutOffset(PPoint(0.0f, -25.0f));
        EXPECT_EQ(view->GetScrollOffset(), PPoint(0.0f, -225.0f));
        EXPECT_EQ(scroller.GetInertialScrollerState(), PInertialScroller::State::Coasting);
        view->SetPendingContentSize(PPoint(100.0f, 1100.0f));
        view->ContentSizeChanged();
        EXPECT_EQ(view->GetScrollOffset(), PPoint(0.0f, -225.0f));
        EXPECT_EQ(scroller.GetInertialScrollerState(), PInertialScroller::State::Coasting);
    });
}
