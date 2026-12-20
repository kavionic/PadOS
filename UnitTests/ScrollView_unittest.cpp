// This file is part of PadOS.
//
// Copyright (c) 2026 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////

#include <gtest/gtest.h>

#include <GUI/ViewFactoryContext.h>
#include <GUI/Widgets/ScrollBar.h>
#include <GUI/Widgets/ScrollView.h>
#include <System/ExceptionHandling.h>

#include "GUITest.h"

class PScrollViewTestContent : public PView
{
public:
    PScrollViewTestContent() : PView("scroll_view_content") {}

    virtual PPoint CalculateContentSize() const override { return m_ContentSize; }

    void SetContentSize(const PPoint& size)
    {
        m_ContentSize = size;
        ContentSizeChanged();
    }

private:
    PPoint m_ContentSize;
};

TEST(ScrollView, DefaultModesLeaveScrollingAvailableWithoutScrollBars)
{
    RunGUITest([](PApplication&)
    {
        Ptr<PScrollView>            view    = ptr_new<PScrollView>();
        Ptr<PScrollViewTestContent> content = ptr_new<PScrollViewTestContent>();
        view->SetFrame(PRect(0.0f, 0.0f, 300.0f, 200.0f));
        content->SetContentSize(PPoint(1000.0f, 1000.0f));
        view->SetScrolledView(content);
        view->RefreshLayout(5, true);

        EXPECT_EQ(view->GetScrollBarMode(POrientation::Horizontal), PScrollBarMode::None);
        EXPECT_EQ(view->GetScrollBarMode(POrientation::Vertical), PScrollBarMode::None);
        EXPECT_EQ(content->GetHScrollBar(), nullptr);
        EXPECT_EQ(content->GetVScrollBar(), nullptr);
        EXPECT_EQ(content->GetFrame(), view->GetBounds());
        view->ScrollScrolledViewTo(PPoint(-40.0f, -80.0f));
        EXPECT_EQ(content->GetScrollOffset(), PPoint(-40.0f, -80.0f));
    });
}

TEST(ScrollView, XMLConfiguresEachAxisAndDefaultsToNoScrollBars)
{
    RunGUITest([](PApplication&)
    {
        pugi::xml_document  document;
        PViewFactoryContext context;
        ASSERT_TRUE(document.load_string("<ScrollView horizontal_scrollbar='auto_reserve' vertical_scrollbar='always'/>"));
        Ptr<PScrollView> reservedView = ptr_new<PScrollView>(context, document.first_child());
        EXPECT_EQ(reservedView->GetScrollBarMode(POrientation::Horizontal), PScrollBarMode::AutoReserve);
        EXPECT_EQ(reservedView->GetScrollBarMode(POrientation::Vertical), PScrollBarMode::Always);

        ASSERT_TRUE(document.load_string("<ScrollView horizontal_scrollbar='none' vertical_scrollbar='auto'/>"));
        Ptr<PScrollView> autoView = ptr_new<PScrollView>(context, document.first_child());
        EXPECT_EQ(autoView->GetScrollBarMode(POrientation::Horizontal), PScrollBarMode::None);
        EXPECT_EQ(autoView->GetScrollBarMode(POrientation::Vertical), PScrollBarMode::Auto);

        ASSERT_TRUE(document.load_string("<ScrollView horizontal_scrollbar=''/>"));
        Ptr<PScrollView> defaultView = ptr_new<PScrollView>(context, document.first_child());
        EXPECT_EQ(defaultView->GetScrollBarMode(POrientation::Horizontal), PScrollBarMode::None);
        EXPECT_EQ(defaultView->GetScrollBarMode(POrientation::Vertical), PScrollBarMode::None);
    });
}

TEST(ScrollView, AutoCreatesCoupledBarsAndRemovesThemWhenTheContentFits)
{
    RunGUITest([](PApplication& application)
    {
        Ptr<PScrollView>            view    = ptr_new<PScrollView>();
        Ptr<PScrollViewTestContent> content = ptr_new<PScrollViewTestContent>();
        view->SetFrame(PRect(0.0f, 0.0f, 300.0f, 200.0f));
        view->MoveTo(PApplication::GetScreenFrame().BottomRight());
        view->SetScrollBarsEnabled(false);
        EXPECT_FALSE(view->AreScrollBarsEnabled());
        view->SetScrollBarMode(POrientation::Horizontal, PScrollBarMode::Auto);
        view->SetScrollBarMode(POrientation::Vertical, PScrollBarMode::Auto);
        content->SetContentSize(PPoint(300.0f, 201.0f));
        view->SetScrolledView(content);
        ASSERT_TRUE(application.AddView(view, PViewDockType::RootLevelView));
        PScopeExit removeView([&application, &view] { application.RemoveView(view); });
        view->RefreshLayout(5, true);

        ASSERT_NE(content->GetHScrollBar(), nullptr);
        ASSERT_NE(content->GetVScrollBar(), nullptr);
        EXPECT_FALSE(content->GetHScrollBar()->IsEnabled());
        EXPECT_FALSE(content->GetVScrollBar()->IsEnabled());
        EXPECT_TRUE(content->GetHScrollBar()->IsVisible());
        EXPECT_TRUE(content->GetVScrollBar()->IsVisible());
        EXPECT_EQ(content->GetFrame().right, content->GetVScrollBar()->GetFrame().left);
        EXPECT_EQ(content->GetFrame().bottom, content->GetHScrollBar()->GetFrame().top);
        EXPECT_EQ(content->GetHScrollBar()->GetFrame().right, content->GetVScrollBar()->GetFrame().left);
        const WeakPtr<PScrollBar>   horizontalBar(content->GetHScrollBar());
        const WeakPtr<PScrollBar>   verticalBar(content->GetVScrollBar());
        view->ScrollScrolledViewTo(PPoint(-10.0f, -10.0f));

        content->SetContentSize(PPoint(300.0f, 200.0f));
        view->RefreshLayout(5, true);
        EXPECT_EQ(content->GetHScrollBar(), nullptr);
        EXPECT_EQ(content->GetVScrollBar(), nullptr);
        EXPECT_EQ(horizontalBar.Lock(), nullptr);
        EXPECT_EQ(verticalBar.Lock(), nullptr);
        EXPECT_EQ(content->GetFrame(), view->GetBounds());
        EXPECT_EQ(content->GetScrollOffset(), PPoint());

        content->SetContentSize(PPoint(300.0f, 201.0f));
        view->RefreshLayout(5, true);
        ASSERT_NE(content->GetHScrollBar(), nullptr);
        ASSERT_NE(content->GetVScrollBar(), nullptr);
        EXPECT_FALSE(content->GetHScrollBar()->IsEnabled());
        EXPECT_FALSE(content->GetVScrollBar()->IsEnabled());
        view->SetScrollBarsEnabled(true);
        EXPECT_TRUE(view->AreScrollBarsEnabled());
        EXPECT_TRUE(content->GetHScrollBar()->IsEnabled());
        EXPECT_TRUE(content->GetVScrollBar()->IsEnabled());
    });
}

TEST(ScrollView, AutoReserveKeepsItsBarsAndViewportWhileVisibilityChanges)
{
    RunGUITest([](PApplication& application)
    {
        Ptr<PScrollView>            view    = ptr_new<PScrollView>();
        Ptr<PScrollViewTestContent> content = ptr_new<PScrollViewTestContent>();
        view->SetFrame(PRect(0.0f, 0.0f, 300.0f, 200.0f));
        view->MoveTo(PApplication::GetScreenFrame().BottomRight());
        view->SetScrollBarMode(POrientation::Horizontal, PScrollBarMode::AutoReserve);
        view->SetScrollBarMode(POrientation::Vertical, PScrollBarMode::AutoReserve);
        content->SetContentSize(PPoint(100.0f, 100.0f));
        view->SetScrolledView(content);
        ASSERT_TRUE(application.AddView(view, PViewDockType::RootLevelView));
        PScopeExit      removeView([&application, &view] { application.RemoveView(view); });
        Ptr<PScrollBar> horizontalBar   = content->GetHScrollBar();
        Ptr<PScrollBar> verticalBar     = content->GetVScrollBar();
        ASSERT_NE(horizontalBar, nullptr);
        ASSERT_NE(verticalBar, nullptr);
        const PPoint    preferredSize           = view->GetPreferredSize(PPrefSizeType::Smallest);
        const PPoint    contentPreferredSize    = content->GetPreferredSize(PPrefSizeType::Smallest);
        EXPECT_FLOAT_EQ(preferredSize.x, contentPreferredSize.x + verticalBar->GetPreferredSize(PPrefSizeType::Smallest).x);
        EXPECT_FLOAT_EQ(preferredSize.y, contentPreferredSize.y + horizontalBar->GetPreferredSize(PPrefSizeType::Smallest).y);
        view->RefreshLayout(5, true);

        EXPECT_FALSE(horizontalBar->IsVisible());
        EXPECT_FALSE(verticalBar->IsVisible());
        const PRect reservedFrame = content->GetFrame();
        EXPECT_EQ(reservedFrame.right, verticalBar->GetFrame().left);
        EXPECT_EQ(reservedFrame.bottom, horizontalBar->GetFrame().top);
        EXPECT_LT(reservedFrame.Width(), view->GetBounds().Width());
        EXPECT_LT(reservedFrame.Height(), view->GetBounds().Height());

        content->SetContentSize(PPoint(1000.0f, 1000.0f));
        view->RefreshLayout(5, true);
        EXPECT_EQ(content->GetHScrollBar(), horizontalBar);
        EXPECT_EQ(content->GetVScrollBar(), verticalBar);
        EXPECT_TRUE(horizontalBar->IsVisible());
        EXPECT_TRUE(verticalBar->IsVisible());
        EXPECT_EQ(content->GetFrame(), reservedFrame);

        content->SetContentSize(PPoint(100.0f, 100.0f));
        view->RefreshLayout(5, true);
        content->ContentSizeChanged();
        view->RefreshLayout(5, true);
        EXPECT_FALSE(horizontalBar->IsVisible());
        EXPECT_FALSE(verticalBar->IsVisible());
        EXPECT_EQ(content->GetFrame(), reservedFrame);

        view->SetScrollBarMode(POrientation::Horizontal, PScrollBarMode::Always);
        view->RefreshLayout(5, true);
        EXPECT_EQ(content->GetHScrollBar(), horizontalBar);
        EXPECT_TRUE(horizontalBar->IsVisible());
        EXPECT_FALSE(verticalBar->IsVisible());
        EXPECT_FLOAT_EQ(horizontalBar->GetProportion(), 1.0f);
        EXPECT_EQ(content->GetFrame(), reservedFrame);

        view->SetScrollBarMode(POrientation::Horizontal, PScrollBarMode::None);
        view->RefreshLayout(5, true);
        EXPECT_EQ(content->GetHScrollBar(), nullptr);
        EXPECT_EQ(horizontalBar->GetScrollTarget(), nullptr);
        EXPECT_EQ(horizontalBar->GetParent(), nullptr);
        EXPECT_EQ(content->GetVScrollBar(), verticalBar);
        EXPECT_EQ(content->GetFrame().Height(), view->GetBounds().Height());
        EXPECT_EQ(content->GetFrame().Width(), reservedFrame.Width());
    });
}

TEST(ScrollView, AlwaysBarsFollowTheTargetAndDetachFromReplacedContent)
{
    RunGUITest([](PApplication&)
    {
        Ptr<PScrollView>            view            = ptr_new<PScrollView>();
        Ptr<PScrollViewTestContent> firstContent    = ptr_new<PScrollViewTestContent>();
        view->SetFrame(PRect(0.0f, 0.0f, 300.0f, 200.0f));
        view->SetScrollBarMode(POrientation::Horizontal, PScrollBarMode::Always);
        view->SetScrollBarMode(POrientation::Vertical, PScrollBarMode::Always);
        view->SetScrollBarSteps(PPoint(17.0f, 29.0f));
        firstContent->SetContentSize(PPoint(1000.0f, 1000.0f));
        view->SetScrolledView(firstContent);
        view->RefreshLayout(5, true);
        Ptr<PScrollBar> horizontalBar   = firstContent->GetHScrollBar();
        Ptr<PScrollBar> verticalBar     = firstContent->GetVScrollBar();
        ASSERT_NE(horizontalBar, nullptr);
        ASSERT_NE(verticalBar, nullptr);
        float   smallStep;
        float   bigStep;
        horizontalBar->GetSteps(&smallStep, &bigStep);
        EXPECT_FLOAT_EQ(smallStep, 17.0f);
        verticalBar->GetSteps(&smallStep, &bigStep);
        EXPECT_FLOAT_EQ(smallStep, 29.0f);
        horizontalBar->SetValue(42.0f);
        EXPECT_EQ(firstContent->GetScrollOffset(), PPoint(-42.0f, 0.0f));
        firstContent->ScrollTo(PPoint(-80.0f, -90.0f));
        EXPECT_FLOAT_EQ(horizontalBar->GetValue(), 80.0f);
        EXPECT_FLOAT_EQ(verticalBar->GetValue(), 90.0f);

        Ptr<PScrollViewTestContent> secondContent = ptr_new<PScrollViewTestContent>();
        secondContent->SetContentSize(PPoint(1000.0f, 1000.0f));
        secondContent->ScrollTo(PPoint(-31.0f, -47.0f));
        view->SetScrolledView(secondContent);
        view->RefreshLayout(5, true);
        EXPECT_EQ(firstContent->GetHScrollBar(), nullptr);
        EXPECT_EQ(firstContent->GetVScrollBar(), nullptr);
        EXPECT_EQ(secondContent->GetHScrollBar(), horizontalBar);
        EXPECT_EQ(secondContent->GetVScrollBar(), verticalBar);
        EXPECT_EQ(horizontalBar->GetScrollTarget(), secondContent);
        EXPECT_EQ(verticalBar->GetScrollTarget(), secondContent);
        EXPECT_EQ(secondContent->GetScrollOffset(), PPoint(-31.0f, -47.0f));
        EXPECT_FLOAT_EQ(horizontalBar->GetValue(), 31.0f);
        EXPECT_FLOAT_EQ(verticalBar->GetValue(), 47.0f);

        secondContent->SetContentSize(PPoint(100.0f, 100.0f));
        view->RefreshLayout(5, true);
        EXPECT_TRUE(horizontalBar->IsVisible());
        EXPECT_TRUE(verticalBar->IsVisible());
        EXPECT_FLOAT_EQ(horizontalBar->GetProportion(), 1.0f);
        EXPECT_FLOAT_EQ(verticalBar->GetProportion(), 1.0f);
        view->SetScrolledView(nullptr);
        EXPECT_EQ(horizontalBar->GetScrollTarget(), nullptr);
        EXPECT_EQ(verticalBar->GetScrollTarget(), nullptr);
        EXPECT_EQ(secondContent->GetHScrollBar(), nullptr);
        EXPECT_EQ(secondContent->GetVScrollBar(), nullptr);
    });
}
