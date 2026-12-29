// This file is part of PadOS.
//
// Copyright (c) 2026 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////

#include <algorithm>
#include <array>
#include <utility>
#include <vector>

#include <gtest/gtest.h>
#include <ApplicationServer/Protocol.h>
#include <ApplicationServer/ViewIDAllocator.h>
#include <GUI/Style/GUIStyle.h>
#include <GUI/View.h>
#include <GUI/ViewFactoryContext.h>
#include <GUI/Widgets/ButtonGroup.h>
#include <GUI/Widgets/TextView.h>
#include <System/ExceptionHandling.h>

#include "GUITest.h"

class PViewApplicationTestView : public PView
{
public:
    using PView::PView;

    virtual void OnLayoutChanged() override
    {
        ++m_LayoutCount;
        PView::OnLayoutChanged();

        if (m_Replacement != nullptr)
        {
            const size_t layoutCount = m_LayoutCount;

            RemoveChild(GetChildAt(size_t(0)));
            AddChild(std::move(m_Replacement));
            EXPECT_EQ(m_LayoutCount, layoutCount);
        }
        if (m_InvalidateDuringLayout) {
            InvalidateLayout();
        }
    }

    virtual void OnLayoutUpdated() override
    {
        ++m_UpdateCount;
    }

    void DetachedFromScreen() override
    {
        ++m_DetachCount;
    }

    virtual void OnFlagsChanged(PViewFlags changedFlags) override
    {
        m_ChangedFlags |= changedFlags;
    }

    Ptr<PView>  m_Replacement;
    size_t      m_LayoutCount   = 0;
    size_t      m_UpdateCount   = 0;
    size_t      m_DetachCount   = 0;
    PViewFlags  m_ChangedFlags;

    bool m_InvalidateDuringLayout = false;
};

TEST(ViewApplication, ViewsStartWithoutDrawingOrBackgroundBrushes)
{
    RunGUITest([](PApplication&)
    {
        Ptr<PView> view = ptr_new<PView>("default_brushes");
        pugi::xml_document document;
        ASSERT_TRUE(document.load_string("<View name='xml_brushes'/>"));
        PViewFactoryContext context;
        Ptr<PView>          xmlView = ptr_new<PView>(context, document.first_child());
        Ptr<PView>          proxy   = ptr_new<PView>("proxy_brushes", PViewFlag::Eavesdropper | PViewFlag::WillDraw);

        proxy->SetFrame(PRect(0, 0, 32, 32));

        for (const Ptr<PView>& target : {view, xmlView, proxy})
        {
            EXPECT_FALSE(target->GetBackgroundBrush().IsValid());
            EXPECT_FALSE(target->GetBrush().IsValid());
        }
    });
}

TEST(ViewApplication, TextViewsPreserveTheirBackgroundWhenADrawingBrushIsSelected)
{
    RunGUITest([](PApplication& application)
    {
        const PBrush background = application.GetStandardBrush(PNamedColors::blue);
        const PBrush drawing = application.GetStandardBrush(PNamedColors::red);
        for (PTextViewFlags flags : {PTextViewFlags::zero, PTextViewFlags(PTextViewFlag::MultiLine)})
        {
            Ptr<PTextView> view = ptr_new<PTextView>("text_background", "Text on its own background", flags);
            view->SetFrame(PRect(0, 0, 100, 80));
            view->SetBackgroundBrush(background);
            view->SetBackgroundBrushOrigin(PPoint(3, 5));
            view->SetBrush(drawing);
            view->SetBrushOrigin(PPoint(7, 9));
            view->OnPaint(view->GetBounds());
            EXPECT_EQ(view->GetBackgroundBrush(), background);
            EXPECT_EQ(view->GetBackgroundBrushOrigin(), PPoint(3, 5));
            EXPECT_EQ(view->GetBrush(), drawing);
            EXPECT_EQ(view->GetDrawingBrushOrigin(), PPoint(7, 9));
        }
    });
}

TEST(ViewApplication, TextBackgroundOverridesPreserveSelectedBrushes)
{
    RunGUITest([](PApplication& application)
    {
        Ptr<PView> view = ptr_new<PView>("text_overrides", PViewFlag::WillDraw);
        view->SetFrame(PRect(0, 0, 120, 60));
        const PBrush background = application.GetStandardBrush(PNamedColors::blue);
        const PBrush drawing = application.GetStandardBrush(PNamedColors::red);
        const PBrush overrideBrush = application.GetStandardBrush(PNamedColors::green);
        view->SetBackgroundBrush(background);
        view->SetBrush(drawing);
        view->SetBackgroundBrushOrigin(PPoint(3, 5));
        view->SetBrushOrigin(PPoint(7, 9));
        view->Hide();
        ASSERT_TRUE(application.AddView(view, PViewDockType::RootLevelView));
        PScopeExit removeView([&application, &view] { application.RemoveView(view); });
        const PPoint baseline(2, view->GetFontHeight().ascender);
        for (const PBrush& brush : {PBrush::zero, overrideBrush})
        {
            view->MovePenTo(baseline);
            view->DrawString(brush, "Text");
            view->DrawString(brush, "Text", baseline);
            view->MovePenTo(baseline);
            view->DrawString(brush, "Text", 100.0f, false);
            view->DrawString(brush, "Text", baseline, 100.0f, false);
            view->DrawString(brush, "Text", baseline, view->GetBounds(), false);
        }
        view->DrawString("Text", baseline, view->GetBounds());
        application.Sync();
        EXPECT_EQ(view->GetBackgroundBrush(), background);
        EXPECT_EQ(view->GetBrush(), drawing);
        EXPECT_EQ(view->GetBackgroundBrushOrigin(), PPoint(3, 5));
        EXPECT_EQ(view->GetDrawingBrushOrigin(), PPoint(7, 9));
    });
}

TEST(ViewApplication, DetachedViewsUseTheCurrentApplicationForStylesAndBrushes)
{
    RunGUITest([](PApplication& application)
    {
        Ptr<PView> view = ptr_new<PView>("detached", PViewFlag::WillDraw);
        EXPECT_EQ(view->GetLooper(), nullptr);
        EXPECT_EQ(view->GetServerHandle(), INVALID_HANDLE);
        EXPECT_FALSE(view->HasFlags(PViewFlag::IsAttachedToScreen));
        EXPECT_EQ(view->GetApplication(), &application);
        EXPECT_EQ(view->GetStyle(), application.GetGUIStyle());
        EXPECT_EQ(view->GetStyle()->GetBrush(PGUIColorID::Background).GetApplication(), &application);
        EXPECT_EQ(view->GetStandardBrush(PStandardColorID::DefaultBackground), application.GetStandardBrush(PStandardColorID::DefaultBackground));
        EXPECT_EQ(view->GetStandardBrush(PNamedColors::white), application.GetStandardBrush(PNamedColors::white));
        view->SetBrush(PBrush(PColor(20, 40, 60), view->GetApplication()));
        view->SetBackgroundBrush(PBrush(PColor(60, 40, 20), view->GetApplication()));
        EXPECT_EQ(view->GetBrush().GetApplication(), &application);
        EXPECT_EQ(view->GetBackgroundBrush().GetApplication(), &application);
    });
}

TEST(ViewApplication, RegisteredViewsAndChildrenUseTheirApplicationsStyles)
{
    RunGUITest([](PApplication& application)
    {
        Ptr<PView>                      parent  = ptr_new<PView>("parent");
        Ptr<PViewApplicationTestView>   child   = ptr_new<PViewApplicationTestView>("child");
        ASSERT_TRUE(application.AddHandler(parent));
        PScopeExit removeParent([&application, &parent]() { application.RemoveHandler(parent); });
        parent->AddChild(child);
        EXPECT_EQ(parent->GetApplication(), &application);
        EXPECT_EQ(child->GetApplication(), &application);
        EXPECT_EQ(child->GetStyle(), application.GetGUIStyle());
        EXPECT_EQ(child->GetStyle()->GetBrush(PGUIColorID::Background).GetApplication(), &application);
        EXPECT_EQ(child->GetStandardBrush(PNamedColors::white), application.GetStandardBrush(PNamedColors::white));
        EXPECT_EQ(child->GetStandardBrush(PStandardColorID::DefaultBackground), application.GetStandardBrush(PStandardColorID::DefaultBackground));
        ASSERT_TRUE(application.AddHandler(child));
        PScopeExit removeChild([&application, &child]() { application.RemoveHandler(child); });
        EXPECT_EQ(child->GetApplication(), &application);
        application.RemoveHandler(child);
        removeChild.release();
        EXPECT_EQ(child->GetApplication(), &application);
        parent->RemoveChild(child);
        EXPECT_EQ(child->GetApplication(), &application);
        EXPECT_EQ(child->m_DetachCount, 0u);
    });
}

TEST(ViewApplication, DetachedChangesDoNotQueueLayoutFocusCaptureOrScreenDetach)
{
    RunGUITest([](PApplication& application)
    {
        Ptr<PViewApplicationTestView> parent = ptr_new<PViewApplicationTestView>("parent");
        Ptr<PViewApplicationTestView> child = ptr_new<PViewApplicationTestView>("child");
        ASSERT_TRUE(application.AddHandler(parent));
        PScopeExit removeParent([&application, &parent] { application.RemoveHandler(parent); });
        parent->AddChild(child);
        parent->SetFrame(PRect::FromSize(100.0f, 100.0f));
        child->SetFrame(PRect::FromSize(50.0f, 50.0f));
        parent->InvalidateLayout();
        child->InvalidateLayout();
        application.Idle();
        EXPECT_EQ(parent->m_LayoutCount, 0u);
        EXPECT_EQ(child->m_LayoutCount, 0u);
        child->SetKeyboardFocus();
        EXPECT_EQ(application.GetKeyboardFocus(), nullptr);
        EXPECT_FALSE(child->HasKeyboardFocus());
        EXPECT_FALSE(child->SetPointerCapture(GetTouchPointerID(0)));
        EXPECT_FALSE(child->HasPointerCapture(GetTouchPointerID(0)));
        parent->RemoveChild(child);
        EXPECT_EQ(child->m_DetachCount, 0u);
        const WeakPtr<PViewApplicationTestView> weakChild = child;
        child = nullptr;
        EXPECT_EQ(weakChild.Lock(), nullptr);
    });
}

TEST(ViewIDs, ReuseIsLocalToTheAllocatorAndChangesTheGeneration)
{
    PViewIDAllocator<int>   first;
    PViewIDAllocator<int>   second;

    int firstView   = 0;
    int secondView  = 0;

    const PViewID   original    = first.Allocate(&firstView);
    const PViewID   other       = second.Allocate(&secondView);

    EXPECT_EQ(original, other);
    EXPECT_EQ(first.Find(original), &firstView);
    EXPECT_EQ(second.Find(original), &secondView);
    first.Release(original);

    const PViewID replacement = first.Allocate(&firstView);

    EXPECT_EQ(view_id_index(original), view_id_index(replacement));
    EXPECT_NE(original, replacement);
    EXPECT_EQ(first.Find(original), nullptr);
    EXPECT_EQ(first.Find(replacement), &firstView);
    EXPECT_EQ(second.Find(other), &secondView);
}

TEST(ViewIDs, ABarrierOnlyReleasesTheBatchThatPrecededIt)
{
    PViewIDAllocator<int>   allocator;
    int                     view = 0;

    const auto exhaustSlot = [&allocator, &view]()
    {
        const PViewID   first   = allocator.Allocate(&view);
        PViewID         id      = first;

        while (!view_id_needs_barrier(id))
        {
            allocator.Release(id);
            id = allocator.Allocate(&view);
        }
        allocator.Release(id);

        return first;
    };

    const PViewID first = exhaustSlot();

    ASSERT_TRUE(allocator.NeedsBarrier());
    allocator.BeginBarrier();

    const PViewID second = exhaustSlot();

    EXPECT_NE(view_id_index(first), view_id_index(second));
    EXPECT_FALSE(allocator.NeedsBarrier());
    allocator.EndBarrier();
    ASSERT_TRUE(allocator.NeedsBarrier());
    EXPECT_EQ(allocator.Allocate(&view), first);
    EXPECT_EQ(allocator.Find(second), nullptr);
    allocator.BeginBarrier();
    allocator.EndBarrier();
    EXPECT_EQ(allocator.Allocate(&view), second);
    EXPECT_FALSE(allocator.NeedsBarrier());
}

TEST(ViewIDs, WindowReuseWaitsForTheMatchingManagerAcknowledgement)
{
    PViewIDAllocator<int>   windows;
    int                     window = 0;

    const PViewID   first   = windows.Allocate(&window);
    PViewID         id      = first;

    while (!view_id_needs_barrier(id))
    {
        windows.UnregisterWindow(id);
        id = windows.Allocate(&window);
    }
    windows.UnregisterWindow(id);
    EXPECT_EQ(windows.Find(id), nullptr);

    const PViewID other = windows.Allocate(&window);

    EXPECT_NE(view_id_index(other), view_id_index(id));
    windows.AcknowledgeWindow(id);
    EXPECT_EQ(windows.Allocate(&window), first);
    EXPECT_EQ(windows.Find(other), &window);
}

TEST(ViewApplication, ReattachingASubtreeBeforeFlushReplacesEveryServerID)
{
    RunGUITest([](PApplication& application)
    {
        Ptr<PView>  root    = ptr_new<PView>("root", PViewFlag::WillDraw);
        Ptr<PView>  layout  = ptr_new<PView>("layout");
        Ptr<PView>  child   = ptr_new<PView>("child", PViewFlag::WillDraw);

        root->SetFrame(PRect::FromSize(80, 60));
        root->Hide();
        root->AddChild(layout);
        layout->AddChild(child);
        ASSERT_TRUE(application.AddView(root, PViewDockType::RootLevelView));

        const PViewID       rootID      = root->GetServerHandle();
        const PViewID       childID     = child->GetServerHandle();
        const handler_id    handlerID   = child->GetHandle();

        ASSERT_NE(rootID, INVALID_HANDLE);
        ASSERT_NE(childID, INVALID_HANDLE);
        EXPECT_EQ(layout->GetServerHandle(), INVALID_HANDLE);
        ASSERT_TRUE(application.RemoveView(root));
        EXPECT_EQ(child->GetServerHandle(), INVALID_HANDLE);
        ASSERT_TRUE(application.AddView(root, PViewDockType::RootLevelView));
        PScopeExit removeRoot([&application, &root]() { application.RemoveView(root); });

        EXPECT_NE(root->GetServerHandle(), rootID);
        EXPECT_NE(child->GetServerHandle(), childID);
        EXPECT_EQ(child->GetParentServerHandle(), root->GetServerHandle());
        EXPECT_EQ(child->GetHandle(), handlerID);
        EXPECT_EQ(application.FindHandler(handlerID), child);
        EXPECT_EQ(application.FindView(childID), nullptr);
        EXPECT_EQ(application.FindView(child->GetServerHandle()), child);
        application.Sync();
    });
}

TEST(ViewApplication, AttachedLayoutOnlyChildrenDoNotNeedAServerHandle)
{
    RunGUITest([](PApplication& application)
    {
        Ptr<PView> root = ptr_new<PView>("root", PViewFlag::WillDraw);
        Ptr<PViewApplicationTestView> child = ptr_new<PViewApplicationTestView>("layout_only");
        root->SetFrame(PRect::FromSize(100.0f, 100.0f));
        root->AddChild(child);
        root->Hide();
        ASSERT_TRUE(application.AddView(root, PViewDockType::RootLevelView));
        PScopeExit removeRoot([&application, &root] { application.RemoveView(root); });
        EXPECT_TRUE(child->HasFlags(PViewFlag::IsAttachedToScreen));
        EXPECT_EQ(child->GetServerHandle(), INVALID_HANDLE);
        const size_t previousLayouts = child->m_LayoutCount;
        child->InvalidateLayout();
        application.Idle();
        EXPECT_GT(child->m_LayoutCount, previousLayouts);
        EXPECT_TRUE(child->RemoveThis());
        EXPECT_EQ(child->m_DetachCount, 1u);
        EXPECT_FALSE(child->HasFlags(PViewFlag::IsAttachedToScreen));
        EXPECT_EQ(child->GetLooper(), nullptr);
        EXPECT_EQ(child->GetApplication(), &application);
        EXPECT_EQ(child->GetStyle(), application.GetGUIStyle());
    });
}

TEST(ViewApplication, ChildLayoutIsBatchedUntilExplicitLayoutOrPointerDispatch)
{
    RunGUITest([](PApplication& application)
    {
        bool moved = false;

        Ptr<PViewApplicationTestView>   root    = ptr_new<PViewApplicationTestView>("root", PViewFlag::WillDraw);
        Ptr<PView>                      first   = ptr_new<PView>("first");
        Ptr<PView>                      second  = ptr_new<PView>("second");
        Ptr<PView>                      third   = ptr_new<PView>("third");

        root->SetFrame(PRect::FromSize(120.0f, 40.0f));
        root->MoveTo(PApplication::GetScreenFrame().BottomRight());
        root->SetLayoutNode(ptr_new<PHLayoutNode>());
        root->AddChild(first);
        first->VFPointerMove.Connect([&moved](PView*, PPointerID, const PPoint&, const PPointerEvent&, PEventPhase) { moved = true; });

        ASSERT_TRUE(application.AddView(root, PViewDockType::RootLevelView));

        PScopeExit removeRoot([&application, &root] { application.RemoveView(root); });

        ASSERT_EQ(first->Width(), 120.0f);

        const size_t initialLayouts = root->m_LayoutCount;

        second->PreferredSizeChanged();
        third->PreferredSizeChanged();
        root->AddChild(second);
        root->InsertChild(third, 1);
        application.Flush();
        application.Sync();

        EXPECT_EQ(root->m_LayoutCount, initialLayouts);
        EXPECT_EQ(first->Width(), 120.0f);

        application.LayoutViews();

        EXPECT_EQ(root->m_LayoutCount, initialLayouts + 1);
        EXPECT_EQ(first->Width(), 40.0f);

        root->RemoveChild(third);
        EXPECT_EQ(first->Width(), 40.0f);

        PPointerEvent mouse;

        mouse.EventType = PPointerEventType::Move;
        mouse.PointerID = PMousePointerID;
        mouse.ToolType = PMotionToolType::Mouse;
        mouse.SupportsHover = true;
        mouse.ScreenPosition = root->ConvertToScreen(PPoint(50, 20));
        root->HandlePointerEvent(mouse);

        EXPECT_TRUE(moved);
        EXPECT_EQ(first->Width(), 60.0f);
    });
}

TEST(ViewApplication, ParentLayoutPrecedesPendingDescendants)
{
    RunGUITest([](PApplication& application)
    {
        const Ptr<PView>                root    = ptr_new<PView>("root", PViewFlag::WillDraw);
        Ptr<PViewApplicationTestView>   parent  = ptr_new<PViewApplicationTestView>("first");
        Ptr<PViewApplicationTestView>   leaf    = ptr_new<PViewApplicationTestView>("second");

        // Arrange the hierarchy so address order would visit the leaf first.
        if (parent < leaf) {
            std::swap(parent, leaf);
        }
        root->Hide();
        root->SetFrame(PRect::FromSize(80.0f, 40.0f));
        root->SetLayoutNode(ptr_new<PLayoutNode>());
        parent->SetLayoutNode(ptr_new<PLayoutNode>());
        parent->AddChild(leaf);
        root->AddChild(parent);

        ASSERT_TRUE(application.AddView(root, PViewDockType::RootLevelView));

        PScopeExit removeRoot([&application, &root] { application.RemoveView(root); });

        ASSERT_EQ(leaf->Width(), 80.0f);

        const size_t initialLayouts = leaf->m_LayoutCount;

        leaf->InvalidateLayout();
        parent->InvalidateLayout();
        root->SetFrame(PRect::FromSize(100.0f, 40.0f));
        application.LayoutViews();

        EXPECT_EQ(leaf->Width(), 100.0f);
        EXPECT_EQ(leaf->m_LayoutCount, initialLayouts + 1);

        // This time the parent only becomes invalid when the root resizes it.
        leaf->InvalidateLayout();
        root->SetFrame(PRect::FromSize(120.0f, 40.0f));
        application.LayoutViews();

        EXPECT_EQ(leaf->Width(), 120.0f);
        EXPECT_EQ(leaf->m_LayoutCount, initialLayouts + 2);
    });
}

TEST(ViewApplication, LayoutPassLimitRequiresFreshInvalidation)
{
    RunGUITest([](PApplication& application)
    {
        Ptr<PViewApplicationTestView> root = ptr_new<PViewApplicationTestView>("intentional_layout_limit_test", PViewFlag::WillDraw);

        root->Hide();
        ASSERT_TRUE(application.AddView(root, PViewDockType::RootLevelView));

        PScopeExit removeRoot([&application, &root] { application.RemoveView(root); });

        const size_t    initialLayouts  = root->m_LayoutCount;
        const size_t    initialUpdates  = root->m_UpdateCount;

        root->m_InvalidateDuringLayout = true;
        root->InvalidateLayout();
        application.LayoutViews();

        EXPECT_EQ(root->m_LayoutCount, initialLayouts + 100);
        EXPECT_EQ(root->m_UpdateCount, initialUpdates + 1);

        root->m_InvalidateDuringLayout = false;
        application.Idle();

        EXPECT_EQ(root->m_LayoutCount, initialLayouts + 100);
        EXPECT_EQ(root->m_UpdateCount, initialUpdates + 1);

        root->InvalidateLayout();
        application.LayoutViews();

        EXPECT_EQ(root->m_LayoutCount, initialLayouts + 101);
        EXPECT_EQ(root->m_UpdateCount, initialUpdates + 2);
    });
}

TEST(ViewApplication, DetachmentCancelsQueuedAndActiveLayoutWork)
{
    RunGUITest([](PApplication& application)
    {
        Ptr<PViewApplicationTestView>   root    = ptr_new<PViewApplicationTestView>("root", PViewFlag::WillDraw);
        Ptr<PViewApplicationTestView>   child   = ptr_new<PViewApplicationTestView>("child");

        root->Hide();
        ASSERT_TRUE(application.AddView(root, PViewDockType::RootLevelView));

        PScopeExit removeRoot([&application, &root] { application.RemoveView(root); });

        child->InvalidateLayout();
        root->AddChild(child);
        root->RemoveChild(child);
        application.LayoutViews();

        EXPECT_EQ(child->m_LayoutCount, 0u);
        EXPECT_EQ(child->m_UpdateCount, 0u);

        root->AddChild(child);
        application.Idle();

        EXPECT_EQ(child->m_LayoutCount, 1u);
        EXPECT_EQ(child->m_UpdateCount, 1u);

        const Ptr<PView> replacement = ptr_new<PView>("replacement");

        root->m_Replacement = replacement;
        child->InvalidateLayout();
        root->InvalidateLayout();
        application.LayoutViews();

        EXPECT_EQ(child->GetParent(), nullptr);
        EXPECT_EQ(child->m_LayoutCount, 1u);
        EXPECT_EQ(child->m_UpdateCount, 1u);
        EXPECT_EQ(root->GetChildAt(size_t(0)), replacement);
    });
}

TEST(ViewApplication, ExplicitRectangleFillsPreserveDrawingState)
{
    RunGUITest([](PApplication& application)
    {
        Ptr<PView> view = ptr_new<PView>("rectangle_fills", PViewFlag::WillDraw);
        view->SetFrame(PRect::FromSize(64.0f, 64.0f));
        view->SetBackgroundBrush(PNamedColors::black);
        view->SetBrush(PNamedColors::red);
        view->SetBrushOrigin(PPoint(3.0f, 5.0f));
        view->SetFgColor(PNamedColors::white);
        view->SetPenWidth(3.0f);
        const PBrush drawingBrush = view->GetBrush();
        const PBrush backgroundBrush = view->GetBackgroundBrush();
        const PBrush explicitBrush(PColor(PNamedColors::blue), &application);
        const PBrush noFill(PBrushStyle::None, &application);
        view->Hide();
        ASSERT_TRUE(application.AddView(view, PViewDockType::RootLevelView));
        PScopeExit removeView([&application, &view] { application.RemoveView(view); });

        const PRect rect(8.0f, 8.0f, 56.0f, 56.0f);
        view->FillRect(rect, explicitBrush);
        view->FillRect(rect, PColor(10, 20, 30));
        view->FillRect(rect, PStandardColorID::DefaultBackground);
        view->FillRect(rect, PNamedColors::green);
        view->FillRect(rect, PBrush::zero);
        view->FillRect(rect, noFill);
        view->DrawRect(rect);
        application.Sync();

        EXPECT_EQ(view->GetBrush(), drawingBrush);
        EXPECT_EQ(view->GetBackgroundBrush(), backgroundBrush);
        EXPECT_EQ(view->GetDrawingBrushOrigin(), PPoint(3.0f, 5.0f));
        EXPECT_EQ(view->GetFgColor(), PColor(PNamedColors::white));
        EXPECT_EQ(view->GetPenWidth(), 3.0f);
    });
}

TEST(ViewApplication, ExplicitLayoutRectangleFillsPreserveDrawingStateAndImageDefinitions)
{
    RunGUITest([](PApplication& application)
    {
        Ptr<PBitmap> bitmap = ptr_new<PBitmap>(2, 2, PEColorSpace::RGB32);
        {
            const PBitmapRasterRW raster = bitmap->LockRaster();
            uint32_t* pixels = reinterpret_cast<uint32_t*>(raster.Get());
            pixels[0] = PColor(PNamedColors::red).GetColor32();
            pixels[1] = PColor(PNamedColors::green).GetColor32();
            pixels[2] = PColor(PNamedColors::blue).GetColor32();
            pixels[3] = PColor(PNamedColors::white).GetColor32();
        }
        const PImage image(bitmap);
        const PImageDescription description = image.GetDescription();
        const PImageID imageID = image.GetImageID();
        const PBrush brush(image);
        Ptr<PView> view = ptr_new<PView>("rectangle_layouts", PViewFlag::WillDraw);
        view->SetFrame(PRect::FromSize(64.0f, 64.0f));
        view->SetBackgroundBrush(PNamedColors::black);
        view->SetBackgroundBrushOrigin(PPoint(7, 9));
        view->SetBrush(brush);
        view->SetBrushOrigin(PPoint(3, 5));
        const PBrush background = view->GetBackgroundBrush();
        view->Hide();
        ASSERT_TRUE(application.AddView(view, PViewDockType::RootLevelView));
        PScopeExit removeView([&application, &view] { application.RemoveView(view); });
        view->ScrollBy(PPoint(-3.5f, -5.25f));
        const Ptr<const PRegion> clip = ptr_new<PRegion>(PIRect(0, 0, 48, 48));
        view->SetDrawingRegion(clip);
        for (const PRect& frame : {PRect(8.25f, 9.5f, 32.75f, 35.5f), PRect(-2.5f, -1.75f, 18.5f, 20.25f)})
        {
            const PRect strip(frame.left, frame.top, frame.right, frame.top + 2.0f);
            view->FillRect(strip, brush, frame);
            view->FillRect(frame, brush);
            view->FillRect(strip, brush, frame);
            view->DrawRect(frame);
        }
        view->FillRect(view->GetBounds(), PBrush::zero, view->GetBounds());
        application.Sync();
        EXPECT_EQ(view->GetBrush(), brush);
        EXPECT_EQ(view->GetBackgroundBrush(), background);
        EXPECT_EQ(view->GetDrawingBrushOrigin(), PPoint(3, 5));
        EXPECT_EQ(view->GetBackgroundBrushOrigin(), PPoint(7, 9));
        EXPECT_EQ(view->GetDrawingRegion(), clip);
        EXPECT_EQ(image.GetDescription(), description);
        EXPECT_EQ(image.GetImageID(), imageID);
    });
}

TEST(ViewApplication, DrawingRegionsPreserveSnapshotsAcrossAttachmentAndScrolling)
{
    RunGUITest([](PApplication& application)
    {
        Ptr<PView> view = ptr_new<PView>("drawing_regions", PViewFlag::WillDraw);
        view->SetFrame(PRect::FromSize(64.0f, 64.0f));
        EXPECT_EQ(view->GetDrawingRegion(), nullptr);
        PRegion source(PIRect(4, 6, 40, 50));
        view->SetDrawingRegion(source);
        const Ptr<const PRegion> saved = view->GetDrawingRegion();
        ASSERT_NE(saved, nullptr);
        source.Clear();
        ASSERT_EQ(saved->m_Rects.size(), 1u);
        EXPECT_EQ(saved->m_Rects[0], PIRect(4, 6, 40, 50));
        view->Hide();
        ASSERT_TRUE(application.AddView(view, PViewDockType::RootLevelView));
        PScopeExit removeView([&application, &view] { application.RemoveView(view); });
        view->ScrollBy(PPoint(-7, -9));
        EXPECT_EQ(view->GetDrawingRegion(), saved);
        EXPECT_EQ(saved->m_Rects[0], PIRect(4, 6, 40, 50));
        view->FillRect(view->GetBounds(), PNamedColors::red);
        view->SetDrawingRegion(PRegion());
        ASSERT_NE(view->GetDrawingRegion(), nullptr);
        EXPECT_TRUE(view->GetDrawingRegion()->IsEmpty());
        view->FillRect(view->GetBounds(), PNamedColors::green);
        view->ClearDrawingRegion();
        EXPECT_EQ(view->GetDrawingRegion(), nullptr);
        view->FillRect(view->GetBounds(), PNamedColors::blue);
        view->SetDrawingRegion(saved);
        EXPECT_EQ(view->GetDrawingRegion(), saved);
        application.Sync();
    });
}

TEST(ViewApplication, ShapeRegionsPreserveSnapshotsAcrossAttachmentAndScrolling)
{
    RunGUITest([](PApplication& application)
    {
        Ptr<PView> view = ptr_new<PView>("shape_regions", PViewFlag::WillDraw);
        view->SetFrame(PRect::FromSize(64.0f, 64.0f));
        EXPECT_EQ(view->GetShapeRegion(), nullptr);
        PRegion source(PIRect(4, 6, 40, 50));
        view->SetShapeRegion(source);
        const Ptr<const PRegion> saved = view->GetShapeRegion();
        ASSERT_NE(saved, nullptr);
        source.Clear();
        ASSERT_EQ(saved->m_Rects.size(), 1u);
        EXPECT_EQ(saved->m_Rects[0], PIRect(4, 6, 40, 50));
        PViewFullState state = view->GetFullState();
        EXPECT_TRUE(state.HasShapeRegion);
        EXPECT_EQ(state.ShapeRegion, *saved);
        state.ShapeRegion.Clear();
        EXPECT_EQ(saved->GetClipCount(), 1);
        view->Hide();
        ASSERT_TRUE(application.AddView(view, PViewDockType::RootLevelView));
        PScopeExit removeView([&application, &view] { application.RemoveView(view); });
        view->ScrollBy(PPoint(-7, -9));
        EXPECT_EQ(view->GetShapeRegion(), saved);
        EXPECT_EQ(view->GetFullState().ShapeRegion, *saved);
        application.RemoveView(view);
        EXPECT_EQ(view->GetServerHandle(), INVALID_HANDLE);
        ASSERT_TRUE(application.AddView(view, PViewDockType::RootLevelView));
        EXPECT_EQ(view->GetShapeRegion(), saved);
        EXPECT_EQ(saved->m_Rects[0], PIRect(4, 6, 40, 50));
        view->SetShapeRegion(PRegion());
        ASSERT_NE(view->GetShapeRegion(), nullptr);
        state = view->GetFullState();
        EXPECT_TRUE(state.HasShapeRegion);
        EXPECT_TRUE(state.ShapeRegion.IsEmpty());
        view->ClearShapeRegion();
        EXPECT_EQ(view->GetShapeRegion(), nullptr);
        state = view->GetFullState();
        EXPECT_FALSE(state.HasShapeRegion);
        EXPECT_TRUE(state.ShapeRegion.IsEmpty());
        view->SetShapeRegion(saved);
        EXPECT_EQ(view->GetShapeRegion(), saved);
        application.Sync();
    });
}

TEST(ViewApplication, ShapeHolesExcludeDescendantsAndRefreshHoverAfterScrolling)
{
    RunGUITest([](PApplication& application)
    {
        PView* movedTarget = nullptr;
        PView* enteredTarget = nullptr;
        PView* exitedTarget = nullptr;
        Ptr<PView> root = ptr_new<PView>("shape_pointer_root", PViewFlag::WillDraw);
        Ptr<PView> back = ptr_new<PView>("shape_pointer_back", PViewFlag::WillDraw);
        Ptr<PView> front = ptr_new<PView>("shape_pointer_front", PViewFlag::WillDraw);
        Ptr<PView> child = ptr_new<PView>("shape_pointer_child", PViewFlag::WillDraw);
        root->SetFrame(PRect::FromSize(64.0f, 64.0f));
        root->MoveTo(PApplication::GetScreenFrame().BottomRight());
        back->SetFrame(PRect(8, 8, 56, 56));
        front->SetFrame(back->GetFrame());
        child->SetFrame(PRect(0, 0, 128, 48));
        front->SetShapeRegion(PRegion(PIRect(0, 0, 24, 48)));
        front->AddChild(child);
        root->AddChild(back);
        root->AddChild(front);
        for (const Ptr<PView>& view : {back, child})
        {
            view->VFPointerMove.Connect([&movedTarget](PView* target, PPointerID, const PPoint&, const PPointerEvent&, PEventPhase phase)
            {
                if (phase == PEventPhase::Target) {
                    movedTarget = target;
                }
            });
            view->VFPointerOver.Connect([&enteredTarget](PView* target, PPointerID, const PPoint&, const PPointerEvent&, PEventPhase phase)
            {
                if (phase == PEventPhase::Target) {
                    enteredTarget = target;
                }
            });
            view->VFPointerOut.Connect([&exitedTarget](PView* target, PPointerID, const PPoint&, const PPointerEvent&, PEventPhase phase)
            {
                if (phase == PEventPhase::Target) {
                    exitedTarget = target;
                }
            });
        }
        ASSERT_TRUE(application.AddView(root, PViewDockType::RootLevelView));
        PScopeExit removeView([&application, &root] { application.RemoveView(root); });
        application.Idle();
        PPointerEvent mouse;
        mouse.EventType = PPointerEventType::Move;
        mouse.PointerID = PMousePointerID;
        mouse.ToolType = PMotionToolType::Mouse;
        mouse.SupportsHover = true;
        for (const bool scrolled : {false, true})
        {
            if (scrolled) {
                front->ScrollBy(PPoint(-32, 0));
            }
            movedTarget = nullptr;
            mouse.ScreenPosition = root->ConvertToScreen(PPoint(16, 24));
            root->HandlePointerEvent(mouse);
            EXPECT_EQ(child, movedTarget);
            movedTarget = nullptr;
            mouse.ScreenPosition = root->ConvertToScreen(PPoint(48, 24));
            root->HandlePointerEvent(mouse);
            EXPECT_EQ(back, movedTarget);
        }
        mouse.ScreenPosition = root->ConvertToScreen(PPoint(16, 24));
        root->HandlePointerEvent(mouse);
        enteredTarget = nullptr;
        exitedTarget = nullptr;
        front->SetShapeRegion(PRegion());
        application.Idle();
        EXPECT_EQ(child, exitedTarget);
        EXPECT_EQ(back, enteredTarget);
        enteredTarget = nullptr;
        exitedTarget = nullptr;
        front->ClearShapeRegion();
        application.Idle();
        EXPECT_EQ(back, exitedTarget);
        EXPECT_EQ(child, enteredTarget);
        movedTarget = nullptr;
        mouse.ScreenPosition = root->ConvertToScreen(PPoint(48, 24));
        root->HandlePointerEvent(mouse);
        EXPECT_EQ(child, movedTarget);
        application.Sync();
    });
}

TEST(ViewApplication, CaptureDuringRepeatedMovementKeepsTheCurrentDispatchPath)
{
    RunGUITest([](PApplication& application)
    {
        Ptr<PView>  root    = ptr_new<PView>("capture_root", PViewFlag::WillDraw);
        Ptr<PView>  child   = ptr_new<PView>("capture_child", PViewFlag::WillDraw);

        root->SetFrame(PRect::FromSize(64.0f, 64.0f));
        root->MoveTo(PApplication::GetScreenFrame().BottomRight());
        child->SetFrame(PRect(8, 8, 56, 56));
        root->AddChild(child);
        root->EnableEventPhase(PEventPhase::Capture, true);
        root->EnableEventPhase(PEventPhase::Bubble, true);

        std::vector<PEventPhase>    phases;
        PView*                      target  = nullptr;
        bool                        capture = false;

        for (const Ptr<PView>& view : {root, child})
        {
            view->VFPointerMove.Connect([&phases, &target, &capture](PView* owner, PPointerID pointerID, const PPoint&, const PPointerEvent&, PEventPhase phase)
            {
                phases.push_back(phase);
                if (phase == PEventPhase::Capture && capture) {
                    EXPECT_TRUE(owner->SetPointerCapture(pointerID));
                } else if (phase == PEventPhase::Target) {
                    target = owner;
                }
            });
        }

        ASSERT_TRUE(application.AddView(root, PViewDockType::RootLevelView));
        PScopeExit removeRoot([&application, &root] { application.RemoveView(root); });
        application.Idle();

        PPointerEvent mouse;
        mouse.EventType = PPointerEventType::Move;
        mouse.PointerID = PMousePointerID;
        mouse.ToolType = PMotionToolType::Mouse;
        mouse.SupportsHover = true;
        mouse.ScreenPosition = root->ConvertToScreen(PPoint(16, 16));
        root->HandlePointerEvent(mouse);
        ASSERT_EQ(child, target);

        phases.clear();
        target = nullptr;
        capture = true;
        mouse.ScreenPosition = root->ConvertToScreen(PPoint(17, 16));
        root->HandlePointerEvent(mouse);
        EXPECT_EQ(child, target);
        EXPECT_EQ(phases, (std::vector<PEventPhase>{PEventPhase::Capture, PEventPhase::Target, PEventPhase::Bubble}));
        ASSERT_TRUE(root->HasPointerCapture(mouse.PointerID));

        phases.clear();
        mouse.ScreenPosition = root->ConvertToScreen(PPoint(18, 16));
        root->HandlePointerEvent(mouse);
        EXPECT_EQ(root, target);
        EXPECT_EQ(phases, (std::vector<PEventPhase>{PEventPhase::Target}));
        root->ReleasePointerCapture(mouse.PointerID);
    });
}

TEST(ViewApplication, ColorTransformsRemainLocalAcrossAttachmentAndReparenting)
{
    RunGUITest([](PApplication& application)
    {
        const PColorTransform parentTransform(std::array<float, 12>{
            0.5f, 0.0f, 0.0f, 0.0f,
            0.0f, 0.5f, 0.0f, 0.0f,
            0.0f, 0.0f, 0.5f, 0.0f
        });
        const PColorTransform childTransform(std::array<float, 12>{
            1.0f, 0.0f, 0.0f, 0.25f,
            0.0f, 1.0f, 0.0f, 0.0f,
            0.0f, 0.0f, 1.0f, 0.0f
        });
        Ptr<PView> root = ptr_new<PView>("transform_root", PViewFlag::WillDraw);
        Ptr<PView> firstParent = ptr_new<PView>("first_layout_parent");
        Ptr<PView> secondParent = ptr_new<PView>("second_layout_parent");
        Ptr<PViewApplicationTestView> child = ptr_new<PViewApplicationTestView>("transform_child", PViewFlag::WillDraw);
        EXPECT_TRUE(child->GetColorTransform().IsIdentity());
        EXPECT_TRUE(child->GetDrawingBrushColorTransform().IsIdentity());
        EXPECT_TRUE(child->GetBackgroundColorTransform().IsIdentity());
        root->SetFrame(PRect::FromSize(80.0f, 80.0f));
        child->SetFrame(PRect::FromSize(40.0f, 40.0f));
        firstParent->SetColorTransform(parentTransform);
        firstParent->SetDrawingBrushColorTransform(parentTransform);
        secondParent->SetBackgroundColorTransform(parentTransform);
        child->SetColorTransform(childTransform);
        child->SetDrawingBrushColorTransform(childTransform);
        child->SetBackgroundColorTransform(childTransform);
        root->AddChild(firstParent);
        root->AddChild(secondParent);
        firstParent->AddChild(child);
        root->Hide();
        ASSERT_TRUE(application.AddView(root, PViewDockType::RootLevelView));
        PScopeExit removeRoot([&application, &root] { application.RemoveView(root); });
        EXPECT_EQ(firstParent->GetServerHandle(), INVALID_HANDLE);
        EXPECT_EQ(secondParent->GetServerHandle(), INVALID_HANDLE);
        ASSERT_NE(child->GetServerHandle(), INVALID_HANDLE);
        EXPECT_EQ(child->GetColorTransform(), childTransform);
        EXPECT_EQ(child->GetDrawingBrushColorTransform(), childTransform);
        EXPECT_EQ(child->GetBackgroundColorTransform(), childTransform);

        firstParent->SetColorTransform(childTransform);
        firstParent->SetDrawingBrushColorTransform(childTransform);
        firstParent->MergeFlags(PViewFlag::IgnoreParentBackgroundColorTransform);
        child->MergeFlags(PViewFlag::IgnoreParentColorTransform | PViewFlag::IgnoreParentDrawingBrushColorTransform);
        application.Sync();
        EXPECT_TRUE(child->m_ChangedFlags.HasAll(PViewFlag::IgnoreParentColorTransform | PViewFlag::IgnoreParentDrawingBrushColorTransform));
        EXPECT_EQ(child->GetColorTransform(), childTransform);
        EXPECT_EQ(child->GetDrawingBrushColorTransform(), childTransform);
        EXPECT_EQ(child->GetBackgroundColorTransform(), childTransform);

        firstParent->RemoveChild(child);
        EXPECT_EQ(child->GetServerHandle(), INVALID_HANDLE);
        secondParent->AddChild(child);
        ASSERT_NE(child->GetServerHandle(), INVALID_HANDLE);
        child->ClearFlags(PViewFlag::IgnoreParentColorTransform | PViewFlag::IgnoreParentDrawingBrushColorTransform);
        child->MergeFlags(PViewFlag::IgnoreParentBackgroundColorTransform);
        secondParent->SetDrawingBrushColorTransform(parentTransform);
        secondParent->SetBackgroundColorTransform(childTransform);
        application.Sync();
        EXPECT_EQ(child->GetColorTransform(), childTransform);
        EXPECT_EQ(child->GetDrawingBrushColorTransform(), childTransform);
        EXPECT_EQ(child->GetBackgroundColorTransform(), childTransform);
        EXPECT_TRUE(child->m_ChangedFlags.HasAll(PVIEW_COLOR_TRANSFORM_INHERITANCE_FLAGS));
    });
}

TEST(ViewApplication, XMLColorTransformInheritanceFlagsAreIndependent)
{
    RunGUITest([](PApplication&)
    {
        PViewFactoryContext context;
        pugi::xml_document document;
        ASSERT_TRUE(document.load_string("<View flags='IgnoreParentColorTransform'/>"));
        Ptr<PView> drawing = ptr_new<PView>(context, document.first_child());
        EXPECT_TRUE(drawing->HasFlags(PViewFlag::IgnoreParentColorTransform));
        EXPECT_FALSE(drawing->HasFlags(PViewFlag::IgnoreParentDrawingBrushColorTransform));
        EXPECT_FALSE(drawing->HasFlags(PViewFlag::IgnoreParentBackgroundColorTransform));
        ASSERT_TRUE(document.load_string("<View flags='IgnoreParentDrawingBrushColorTransform'/>"));
        Ptr<PView> brush = ptr_new<PView>(context, document.first_child());
        EXPECT_FALSE(brush->HasFlags(PViewFlag::IgnoreParentColorTransform));
        EXPECT_TRUE(brush->HasFlags(PViewFlag::IgnoreParentDrawingBrushColorTransform));
        EXPECT_FALSE(brush->HasFlags(PViewFlag::IgnoreParentBackgroundColorTransform));
        ASSERT_TRUE(document.load_string("<View flags='IgnoreParentBackgroundColorTransform'/>"));
        Ptr<PView> background = ptr_new<PView>(context, document.first_child());
        EXPECT_FALSE(background->HasFlags(PViewFlag::IgnoreParentColorTransform));
        EXPECT_FALSE(background->HasFlags(PViewFlag::IgnoreParentDrawingBrushColorTransform));
        EXPECT_TRUE(background->HasFlags(PViewFlag::IgnoreParentBackgroundColorTransform));
    });
}

TEST(ViewApplication, FullStatePreservesDetachedPenVisibilityAndDrawingRegion)
{
    RunGUITest([](PApplication&)
    {
        Ptr<PView> view = ptr_new<PView>("full_state", PViewFlag::WillDraw);
        EXPECT_TRUE(view->GetFullState().IsVisible);
        view->MovePenTo(PPoint(13.5f, 27.25f));
        view->Hide();
        view->Hide();
        PRegion region(PIRect(4, 6, 40, 50));
        view->SetDrawingRegion(region);
        PViewFullState state = view->GetFullState();
        EXPECT_EQ(state.PenPosition, PPoint(13.5f, 27.25f));
        EXPECT_FALSE(state.IsVisible);
        EXPECT_TRUE(state.HasDrawingRegion);
        ASSERT_EQ(state.DrawingRegion.GetClipCount(), 1);
        EXPECT_EQ(state.DrawingRegion.m_Rects[0], PIRect(4, 6, 40, 50));
        state.DrawingRegion.Clear();
        EXPECT_EQ(view->GetDrawingRegion()->m_Rects.size(), 1u);
        const PViewFullState saved = view->GetFullState();
        view->SetDrawingRegion(PRegion());
        state = view->GetFullState();
        EXPECT_TRUE(state.HasDrawingRegion);
        EXPECT_TRUE(state.DrawingRegion.IsEmpty());
        EXPECT_EQ(saved.DrawingRegion.GetClipCount(), 1);
        view->ClearDrawingRegion();
        state = view->GetFullState();
        EXPECT_FALSE(state.HasDrawingRegion);
        EXPECT_TRUE(state.DrawingRegion.IsEmpty());
        view->Show();
        EXPECT_FALSE(view->IsVisible());
        EXPECT_FALSE(view->GetFullState().IsVisible);
        view->Show();
        EXPECT_TRUE(view->IsVisible());
        EXPECT_TRUE(view->GetFullState().IsVisible);
    });
}

TEST(ViewApplication, FullStateCreationFallsBackToSeparateRegions)
{
    RunGUITest([](PApplication& application)
    {
        PRegion region;

        const size_t    drawingOverhead = PAppserverInvoker<ASViewSetDrawRegion>::GetSize(INVALID_HANDLE, true, region);
        const size_t    shapeOverhead   = PAppserverInvoker<ASViewSetShapeRegion>::GetSize(INVALID_HANDLE, true, region);
        const size_t    rectangleCount  = (PAPPSERVER_MSG_PAYLOAD_SIZE - std::max(drawingOverhead, shapeOverhead)) / sizeof(PIRect);
        region.m_Rects.reserve(rectangleCount);
        for (size_t index = 0; index < rectangleCount; ++index)
        {
            const int32_t left = int32_t(index * 2);
            region.m_Rects.emplace_back(left, 0, left + 1, 1);
        }
        const Ptr<const PRegion> saved = ptr_new<PRegion>(region);
        for (const bool hasDrawingRegion : {false, true})
        {
            for (const bool hasShapeRegion : {false, true})
            {
                if (!hasDrawingRegion && !hasShapeRegion) {
                    continue;
                }
                Ptr<PView> view = ptr_new<PView>("full_state_region_fallback", PViewFlag::WillDraw);
                view->SetFrame(PRect::FromSize(float(rectangleCount * 2), 64.0f));
                view->Hide();
                if (hasDrawingRegion) {
                    view->SetDrawingRegion(saved);
                }
                if (hasShapeRegion) {
                    view->SetShapeRegion(saved);
                }
                PViewFullState state = view->GetFullState();
                const auto createSize = [&state]()
                {
                    return PAppserverInvoker<ASCreateView>::GetSize(INVALID_HANDLE, INVALID_HANDLE, PViewDockType::RootLevelView, INVALID_INDEX, state);
                };
                ASSERT_GT(createSize(), PAPPSERVER_MSG_PAYLOAD_SIZE);
                ASSERT_LE(PAppserverInvoker<ASViewSetDrawRegion>::GetSize(INVALID_HANDLE, true, state.DrawingRegion), PAPPSERVER_MSG_PAYLOAD_SIZE);
                ASSERT_LE(PAppserverInvoker<ASViewSetShapeRegion>::GetSize(INVALID_HANDLE, true, state.ShapeRegion), PAPPSERVER_MSG_PAYLOAD_SIZE);
                state.DrawingRegion.Clear();
                state.HasDrawingRegion = false;
                state.ShapeRegion.Clear();
                state.HasShapeRegion = false;
                ASSERT_LE(createSize(), PAPPSERVER_MSG_PAYLOAD_SIZE);
                PScopeExit removeView([&application, &view] { application.RemoveView(view); });
                ASSERT_TRUE(application.AddView(view, PViewDockType::RootLevelView));
                ASSERT_NE(view->GetServerHandle(), INVALID_HANDLE);
                view->FillRect(view->GetBounds(), PNamedColors::red);
                application.Sync();
                EXPECT_EQ(view->GetDrawingRegion(), hasDrawingRegion ? saved : nullptr);
                EXPECT_EQ(view->GetShapeRegion(), hasShapeRegion ? saved : nullptr);
                EXPECT_EQ(saved->m_Rects, region.m_Rects);
            }
        }
    });
}

TEST(ViewApplication, OversizedFullStateOrRegionFailsBeforeServerCreation)
{
    RunGUITest([](PApplication& application)
    {
        enum class OversizedField
        {
            Name,
            DrawingRegion,
            ShapeRegion
        };
        for (const OversizedField field : {OversizedField::Name, OversizedField::DrawingRegion, OversizedField::ShapeRegion})
        {
            PString name = "oversized_full_state";
            if (field == OversizedField::Name) {
                name.resize(PAPPSERVER_MSG_BUFFER_SIZE, 'x');
            }
            Ptr<PView> view = ptr_new<PView>(name, PViewFlag::WillDraw);
            view->SetFrame(PRect::FromSize(64.0f, 64.0f));
            view->Hide();
            if (field != OversizedField::Name)
            {
                PRegion region;
                region.m_Rects.resize(PAPPSERVER_MSG_BUFFER_SIZE / sizeof(PIRect));
                if (field == OversizedField::DrawingRegion) {
                    view->SetDrawingRegion(region);
                } else {
                    view->SetShapeRegion(region);
                }
            }
            PScopeExit removeView([&application, &view] { application.RemoveView(view); });
            PErrorCode error = PErrorCode::Success;
            try
            {
                application.AddView(view, PViewDockType::RootLevelView);
            }
            PERROR_CATCH([&error](PErrorCode result) { error = result; });
            EXPECT_EQ(error, PErrorCode::OVERFLOW);
            EXPECT_EQ(view->GetServerHandle(), INVALID_HANDLE);
        }
    });
}
