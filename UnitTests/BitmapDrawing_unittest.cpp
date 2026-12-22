// This file is part of PadOS.
//
// Copyright (c) 2026 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////

#include <cstdint>

#include <GUI/Bitmap.h>
#include <GUI/View.h>
#include <Threads/EventTimer.h>

#include "GUITest.h"

namespace pados_tests_bitmap_drawing
{

static constexpr uint32_t BITMAP_FLAGS = PBitmap::ACCEPT_VIEWS | PBitmap::SHARE_FRAMEBUFFER;

class BitmapPaintView : public PView
{
public:
    BitmapPaintView(const PString& name, PColor color) : PView(name, PViewFlag::WillDraw), m_Color(color)
    {
        SetFrame(PRect(0, 0, 16, 16));
    }

    virtual void OnPaint(const PRect& updateRect) override
    {
        FillRect(updateRect, m_Color);
        ++m_PaintCount;
    }

    void    SetColor(PColor color) { m_Color = color; }
    size_t  GetPaintCount() const { return m_PaintCount; }

private:
    PColor  m_Color;
    size_t  m_PaintCount = 0;
};

static uint16_t read_pixel(const PBitmap& bitmap, size_t column, size_t row)
{
    const PBitmapRasterRO raster = bitmap.LockRaster();
    return reinterpret_cast<const uint16_t*>(raster.Get() + row * bitmap.GetBytesPerRow())[column];
}

static void wait_for_paints(PApplication& application, const BitmapPaintView& first, const BitmapPaintView& second, size_t count)
{
    PEventTimer deadline(TimeValNanos::FromMilliseconds(2000));
    ASSERT_TRUE(deadline.Start(true, &application));
    while (first.GetPaintCount() < count || second.GetPaintCount() < count)
    {
        ASSERT_TRUE(deadline.IsRunning());
        ASSERT_TRUE(application.Tick());
    }
    application.Sync();
}

TEST(BitmapDrawing, IndependentTargetsPaintOnlyInvalidatedPixels)
{
    RunGUITest([](PApplication& application)
    {
        const PColor    red(255, 0, 0);
        const PColor    blue(0, 0, 255);

        Ptr<PBitmap>            first       = ptr_new<PBitmap>(16, 16, PEColorSpace::RGB16, BITMAP_FLAGS);
        Ptr<PBitmap>            second      = ptr_new<PBitmap>(16, 16, PEColorSpace::RGB16, BITMAP_FLAGS);
        Ptr<BitmapPaintView>    firstView   = ptr_new<BitmapPaintView>("first", red);
        Ptr<BitmapPaintView>    secondView  = ptr_new<BitmapPaintView>("second", blue);

        ASSERT_TRUE(first->IsValid());
        ASSERT_TRUE(second->IsValid());
        first->AddChild(firstView);
        second->AddChild(secondView);
        application.Sync();
        ASSERT_NO_FATAL_FAILURE(wait_for_paints(application, *firstView, *secondView, 1));
        EXPECT_EQ(read_pixel(*first, 4, 4), red.GetColor16());
        EXPECT_EQ(read_pixel(*second, 4, 4), blue.GetColor16());

        firstView->SetColor(blue);
        secondView->SetColor(red);
        firstView->Invalidate(PRect(0, 0, 8, 8));
        secondView->Invalidate(PRect(8, 8, 16, 16));
        second->Flush();
        ASSERT_NO_FATAL_FAILURE(wait_for_paints(application, *firstView, *secondView, 2));
        EXPECT_EQ(read_pixel(*first, 4, 4), blue.GetColor16());
        EXPECT_EQ(read_pixel(*first, 12, 12), red.GetColor16());
        EXPECT_EQ(read_pixel(*second, 4, 4), blue.GetColor16());
        EXPECT_EQ(read_pixel(*second, 12, 12), red.GetColor16());
    });
}

TEST(BitmapDrawing, PaintSeesLayoutQueuedByTimer)
{
    RunGUITest([](PApplication& application)
    {
        PRect observedFrame;

        Ptr<PBitmap>    bitmap  = ptr_new<PBitmap>(16, 16, PEColorSpace::RGB16, BITMAP_FLAGS);
        Ptr<PView>      parent  = ptr_new<PView>("parent", PViewFlag::WillDraw);
        Ptr<PView>      child   = ptr_new<PView>("child");

        ASSERT_TRUE(bitmap->IsValid());
        parent->SetFrame(PRect::FromSize(16.0f, 16.0f));
        parent->SetLayoutNode(ptr_new<PLayoutNode>());
        parent->VFPaint.Connect([&observedFrame, child](PView*, const PRect&) { observedFrame = child->GetFrame(); });

        bitmap->AddChild(parent);
        application.LayoutViews();
        application.Sync();

        // Timers run after waiting for events and before dispatching the pending paint.
        PEventTimer timer;

        timer.SignalTrigged.Connect([parent, child](PEventTimer*) { parent->AddChild(child); });
        ASSERT_TRUE(timer.Start(true, &application));
        ASSERT_TRUE(application.Tick());

        EXPECT_EQ(observedFrame, parent->GetNormalizedBounds());
    });
}

TEST(BitmapDrawing, NestedViewsUseBitmapBoundsAndDetachWithTheirOwner)
{
    RunGUITest([](PApplication& application)
    {
        const int       offset = application.GetScreenIFrame().Width();
        const PColor    green(0, 255, 0);

        Ptr<PBitmap>    bitmap  = ptr_new<PBitmap>(offset + 16, 16, PEColorSpace::RGB16, BITMAP_FLAGS);
        Ptr<PView>      parent  = ptr_new<PView>("parent", PViewFlag::WillDraw);
        Ptr<PView>      child   = ptr_new<PView>("child", PViewFlag::WillDraw);

        ASSERT_TRUE(bitmap->IsValid());
        parent->SetFrame(PRect(float(offset), 0.0f, float(offset + 16), 16.0f));
        child->SetFrame(PRect(0, 0, 16, 16));
        parent->AddChild(child);
        bitmap->AddChild(parent);
        ASSERT_EQ(bitmap->FindView("child"), child);
        EXPECT_FALSE(bitmap->RemoveChild(child));
        EXPECT_FALSE(child->SetPointerCapture(GetTouchPointerID(0)));
        child->SetKeyboardFocus();
        EXPECT_FALSE(child->HasKeyboardFocus());

        child->FillRect(child->GetBounds(), PColor(0, 0, 0));
        child->SetFgColor(green);
        child->DrawLine(0, 1, 15, 1);
        child->FillTriangle(PPoint(0, 4), PPoint(14, 4), PPoint(0, 15));
        bitmap->Sync();
        EXPECT_EQ(read_pixel(*bitmap, offset + 5, 1), green.GetColor16());
        EXPECT_EQ(read_pixel(*bitmap, offset + 3, 7), green.GetColor16());

        ASSERT_TRUE(bitmap->RemoveChild(parent));
        EXPECT_EQ(bitmap->FindView("child"), nullptr);
        EXPECT_EQ(child->GetServerHandle(), INVALID_HANDLE);
        bitmap->AddChild(parent);
        ASSERT_NE(child->GetServerHandle(), INVALID_HANDLE);
        bitmap = nullptr;
        EXPECT_EQ(parent->GetParent(), nullptr);
        EXPECT_EQ(parent->GetLooper(), nullptr);
        EXPECT_EQ(child->GetServerHandle(), INVALID_HANDLE);
        application.Sync();
    });
}

} // namespace pados_tests_bitmap_drawing
