// This file is part of PadOS.
//
// Copyright (c) 2026 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////

#include <gtest/gtest.h>

#include <GUI/View.h>
#include <System/ExceptionHandling.h>
#include <Threads/ObjectWaitGroup.h>

#include "GUITest.h"

class PServerViewMoveTestView : public PView
{
public:
    PServerViewMoveTestView(const PRect& frame, PNamedColors color, PViewFlags flags = PViewFlags::zero)
        : PView("server_view_move", flags | PViewFlag::WillDraw), m_Color(color)
    {
        SetFrame(frame);
        SetBackgroundBrush(GetStandardBrush(color));
        SetHitMode(PViewHitMode::IgnoreRecursive);
    }

    virtual void OnPaint(const PRect& updateRect) override
    {
        m_PaintedBounds = (m_PaintCount == 0) ? updateRect : m_PaintedBounds | updateRect;
        ++m_PaintCount;
        FillRect(updateRect, m_Color);
    }

    size_t  GetPaintCount() const { return m_PaintCount; }
    PRect   GetPaintedBounds() const { return m_PaintedBounds; }
    void    ResetPaintCount() { m_PaintCount = 0; }

private:
    PRect           m_PaintedBounds;
    PNamedColors    m_Color;
    size_t          m_PaintCount = 0;
};

static void DrainServerViewMovePaints(PApplication& application)
{
    PObjectWaitGroup pendingMessages("server_view_move");
    ASSERT_TRUE(pendingMessages.AddObject(application.GetPort()));
    application.Idle();
    application.Sync();
    // EndUpdate can queue further paint requests, so synchronize after each dispatch pass.
    while (pendingMessages.WaitTimeout(TimeValNanos::zero))
    {
        ASSERT_TRUE(application.Tick());
        application.Sync();
    }
}

TEST(ServerView, DISABLED_SwappingSiblingsRepaintsOverwrittenSubtrees)
{
    RunGUITest([](PApplication& application)
    {
        for (const bool transparent : {false, true})
        {
            Ptr<PServerViewMoveTestView>    parent      = ptr_new<PServerViewMoveTestView>(PRect(0, 0, 64, 64), PNamedColors::white);
            Ptr<PServerViewMoveTestView>    first       = ptr_new<PServerViewMoveTestView>(PRect(0, 0, 40, 16), PNamedColors::red);
            Ptr<PServerViewMoveTestView>    overwritten = ptr_new<PServerViewMoveTestView>(
                PRect(0, 16, 40, 32),
                PNamedColors::blue,
                transparent ? PViewFlags(PViewFlag::Transparent) : PViewFlags::zero);
            Ptr<PServerViewMoveTestView>    grandchild  = ptr_new<PServerViewMoveTestView>(PRect(4, 2, 12, 10), PNamedColors::green);
            parent->AddChild(first);
            parent->AddChild(overwritten);
            overwritten->AddChild(grandchild);
            ASSERT_TRUE(application.AddView(parent, PViewDockType::RootLevelView));
            PScopeExit removeView([&application, &parent] { application.RemoveView(parent); });
            ASSERT_NO_FATAL_FAILURE(DrainServerViewMovePaints(application));
            ASSERT_GT(first->GetPaintCount(), 0u);
            ASSERT_GT(overwritten->GetPaintCount(), 0u);
            ASSERT_GT(grandchild->GetPaintCount(), 0u);
            for (const Ptr<PServerViewMoveTestView>& view : {parent, first, overwritten, grandchild}) {
                view->ResetPaintCount();
            }

            first->MoveTo(PPoint(0, 16));
            overwritten->MoveTo(PPoint(0, 0));
            grandchild->MoveTo(PPoint(20, 2));
            ASSERT_NO_FATAL_FAILURE(DrainServerViewMovePaints(application));

            EXPECT_EQ(first->GetPaintCount(), 0u);
            EXPECT_GT(overwritten->GetPaintCount(), 0u);
            EXPECT_GT(grandchild->GetPaintCount(), 0u);
            EXPECT_EQ(overwritten->GetPaintedBounds(), overwritten->GetBounds());
            EXPECT_EQ(grandchild->GetPaintedBounds(), grandchild->GetBounds());
            if (transparent) {
                EXPECT_GT(parent->GetPaintCount(), 0u);
            }
        }
    });
}

TEST(ServerView, DISABLED_PartialSiblingOverwritesRepaintOnlyLostPixels)
{
    RunGUITest([](PApplication& application)
    {
        Ptr<PServerViewMoveTestView>    parent      = ptr_new<PServerViewMoveTestView>(PRect(0, 0, 64, 64), PNamedColors::white);
        Ptr<PServerViewMoveTestView>    first       = ptr_new<PServerViewMoveTestView>(PRect(0, 0, 40, 16), PNamedColors::red);
        Ptr<PServerViewMoveTestView>    overwritten = ptr_new<PServerViewMoveTestView>(PRect(0, 16, 40, 32), PNamedColors::blue);
        Ptr<PServerViewMoveTestView>    grandchild  = ptr_new<PServerViewMoveTestView>(PRect(4, 6, 12, 14), PNamedColors::green);
        parent->AddChild(first);
        parent->AddChild(overwritten);
        overwritten->AddChild(grandchild);
        ASSERT_TRUE(application.AddView(parent, PViewDockType::RootLevelView));
        PScopeExit removeView([&application, &parent] { application.RemoveView(parent); });
        ASSERT_NO_FATAL_FAILURE(DrainServerViewMovePaints(application));
        ASSERT_GT(first->GetPaintCount(), 0u);
        ASSERT_GT(overwritten->GetPaintCount(), 0u);
        ASSERT_GT(grandchild->GetPaintCount(), 0u);
        for (const Ptr<PServerViewMoveTestView>& view : {first, overwritten, grandchild}) {
            view->ResetPaintCount();
        }

        first->MoveTo(PPoint(0, 8));
        overwritten->MoveTo(PPoint(0, 0));
        grandchild->MoveTo(PPoint(4, 8));
        ASSERT_NO_FATAL_FAILURE(DrainServerViewMovePaints(application));

        EXPECT_EQ(first->GetPaintCount(), 0u);
        EXPECT_GT(overwritten->GetPaintCount(), 0u);
        EXPECT_GT(grandchild->GetPaintCount(), 0u);
        EXPECT_EQ(overwritten->GetPaintedBounds(), PRect(0, 0, 40, 8));
        EXPECT_EQ(grandchild->GetPaintedBounds(), PRect(0, 0, 8, 2));
    });
}

TEST(ServerView, DISABLED_OverwrittenPixelsReachMovingDescendantsOfStationaryViews)
{
    RunGUITest([](PApplication& application)
    {
        Ptr<PServerViewMoveTestView>    parent      = ptr_new<PServerViewMoveTestView>(PRect(0, 0, 128, 32), PNamedColors::white);
        Ptr<PServerViewMoveTestView>    stationary  = ptr_new<PServerViewMoveTestView>(PRect(0, 0, 100, 16), PNamedColors::red);
        Ptr<PServerViewMoveTestView>    moving      = ptr_new<PServerViewMoveTestView>(PRect(100, 0, 120, 16), PNamedColors::blue);
        Ptr<PServerViewMoveTestView>    grandchild  = ptr_new<PServerViewMoveTestView>(PRect(45, 4, 55, 12), PNamedColors::green);
        parent->AddChild(stationary);
        parent->AddChild(moving);
        stationary->AddChild(grandchild);
        ASSERT_TRUE(application.AddView(parent, PViewDockType::RootLevelView));
        PScopeExit removeView([&application, &parent] { application.RemoveView(parent); });
        ASSERT_NO_FATAL_FAILURE(DrainServerViewMovePaints(application));
        ASSERT_GT(stationary->GetPaintCount(), 0u);
        ASSERT_GT(moving->GetPaintCount(), 0u);
        ASSERT_GT(grandchild->GetPaintCount(), 0u);
        for (const Ptr<PServerViewMoveTestView>& view : {parent, stationary, moving, grandchild}) {
            view->ResetPaintCount();
        }

        moving->MoveTo(PPoint(40, 0));
        grandchild->MoveTo(PPoint(10, 4));
        ASSERT_NO_FATAL_FAILURE(DrainServerViewMovePaints(application));

        EXPECT_EQ(stationary->GetPaintCount(), 0u);
        EXPECT_EQ(moving->GetPaintCount(), 0u);
        EXPECT_GT(grandchild->GetPaintCount(), 0u);
        EXPECT_EQ(grandchild->GetPaintedBounds(), grandchild->GetBounds());
        EXPECT_EQ(parent->GetPaintedBounds(), PRect(100, 0, 120, 16));
    });
}

TEST(ServerView, DISABLED_TransparentSiblingSwapRepaintsOnlyTheLostBacking)
{
    RunGUITest([](PApplication& application)
    {
        Ptr<PServerViewMoveTestView>    parent      = ptr_new<PServerViewMoveTestView>(PRect(0, 0, 64, 64), PNamedColors::white);
        Ptr<PServerViewMoveTestView>    first       = ptr_new<PServerViewMoveTestView>(PRect(0, 0, 40, 16), PNamedColors::red, PViewFlag::Transparent);
        Ptr<PServerViewMoveTestView>    overwritten = ptr_new<PServerViewMoveTestView>(PRect(0, 16, 40, 32), PNamedColors::blue, PViewFlag::Transparent);
        parent->AddChild(first);
        parent->AddChild(overwritten);
        ASSERT_TRUE(application.AddView(parent, PViewDockType::RootLevelView));
        PScopeExit removeView([&application, &parent] { application.RemoveView(parent); });
        ASSERT_NO_FATAL_FAILURE(DrainServerViewMovePaints(application));
        ASSERT_GT(first->GetPaintCount(), 0u);
        ASSERT_GT(overwritten->GetPaintCount(), 0u);
        for (const Ptr<PServerViewMoveTestView>& view : {parent, first, overwritten}) {
            view->ResetPaintCount();
        }

        first->MoveTo(PPoint(0, 16));
        overwritten->MoveTo(PPoint(0, 0));
        ASSERT_NO_FATAL_FAILURE(DrainServerViewMovePaints(application));

        EXPECT_EQ(first->GetPaintCount(), 0u);
        EXPECT_GT(overwritten->GetPaintCount(), 0u);
        EXPECT_EQ(overwritten->GetPaintedBounds(), overwritten->GetBounds());
        EXPECT_EQ(parent->GetPaintedBounds(), PRect(0, 0, 40, 16));
    });
}

TEST(ServerView, DISABLED_CrossSubtreeSwapsRepaintOnlyOverwrittenChildPixels)
{
    RunGUITest([](PApplication& application)
    {
        Ptr<PServerViewMoveTestView>    parent      = ptr_new<PServerViewMoveTestView>(PRect(0, 0, 64, 64), PNamedColors::white);
        Ptr<PServerViewMoveTestView>    lower       = ptr_new<PServerViewMoveTestView>(PRect(0, 0, 64, 64), PNamedColors::red);
        Ptr<PServerViewMoveTestView>    upper       = ptr_new<PServerViewMoveTestView>(PRect(0, 0, 64, 64), PNamedColors::blue, PViewFlag::Transparent);
        Ptr<PServerViewMoveTestView>    first       = ptr_new<PServerViewMoveTestView>(PRect(0, 0, 40, 16), PNamedColors::green);
        Ptr<PServerViewMoveTestView>    overwritten = ptr_new<PServerViewMoveTestView>(PRect(0, 16, 40, 32), PNamedColors::yellow);
        parent->AddChild(lower);
        parent->AddChild(upper);
        lower->AddChild(first);
        upper->AddChild(overwritten);
        ASSERT_TRUE(application.AddView(parent, PViewDockType::RootLevelView));
        PScopeExit removeView([&application, &parent] { application.RemoveView(parent); });
        ASSERT_NO_FATAL_FAILURE(DrainServerViewMovePaints(application));
        ASSERT_GT(lower->GetPaintCount(), 0u);
        ASSERT_GT(upper->GetPaintCount(), 0u);
        ASSERT_GT(first->GetPaintCount(), 0u);
        ASSERT_GT(overwritten->GetPaintCount(), 0u);
        for (const Ptr<PServerViewMoveTestView>& view : {parent, lower, upper, first, overwritten}) {
            view->ResetPaintCount();
        }

        first->MoveTo(PPoint(0, 16));
        overwritten->MoveTo(PPoint(0, 0));
        ASSERT_NO_FATAL_FAILURE(DrainServerViewMovePaints(application));

        EXPECT_EQ(parent->GetPaintCount(), 0u);
        EXPECT_EQ(lower->GetPaintCount(), 0u);
        EXPECT_EQ(first->GetPaintCount(), 0u);
        EXPECT_GT(overwritten->GetPaintCount(), 0u);
        EXPECT_GT(upper->GetPaintCount(), 0u);
        EXPECT_EQ(overwritten->GetPaintedBounds(), overwritten->GetBounds());
        EXPECT_EQ(upper->GetPaintedBounds(), PRect(0, 16, 40, 32));
    });
}

TEST(ServerView, DISABLED_NonoverlappingMovesReuseExistingPixels)
{
    RunGUITest([](PApplication& application)
    {
        Ptr<PServerViewMoveTestView>    parent  = ptr_new<PServerViewMoveTestView>(PRect(0, 0, 64, 64), PNamedColors::white);
        Ptr<PServerViewMoveTestView>    first   = ptr_new<PServerViewMoveTestView>(PRect(0, 0, 40, 16), PNamedColors::red);
        Ptr<PServerViewMoveTestView>    second  = ptr_new<PServerViewMoveTestView>(PRect(0, 16, 40, 32), PNamedColors::blue);
        parent->AddChild(first);
        parent->AddChild(second);
        ASSERT_TRUE(application.AddView(parent, PViewDockType::RootLevelView));
        PScopeExit removeView([&application, &parent] { application.RemoveView(parent); });
        ASSERT_NO_FATAL_FAILURE(DrainServerViewMovePaints(application));
        ASSERT_GT(first->GetPaintCount(), 0u);
        ASSERT_GT(second->GetPaintCount(), 0u);
        first->ResetPaintCount();
        second->ResetPaintCount();

        first->MoveTo(PPoint(0, 32));
        second->MoveTo(PPoint(0, 48));
        ASSERT_NO_FATAL_FAILURE(DrainServerViewMovePaints(application));

        EXPECT_EQ(first->GetPaintCount(), 0u);
        EXPECT_EQ(second->GetPaintCount(), 0u);
    });
}
