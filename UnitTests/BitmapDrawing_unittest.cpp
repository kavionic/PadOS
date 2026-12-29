// This file is part of PadOS.
//
// Copyright (c) 2026 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////

#include <array>
#include <cstdint>

#include <GUI/Bitmap.h>
#include <GUI/Brush.h>
#include <GUI/ColorTransform.h>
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

template<typename TPredicate>
static void wait_for_paints(PApplication& application, TPredicate painted)
{
    PEventTimer deadline(TimeValNanos::FromMilliseconds(2000));

    ASSERT_TRUE(deadline.Start(true, &application));

    while (!painted())
    {
        ASSERT_TRUE(deadline.IsRunning());
        ASSERT_TRUE(application.Tick());
    }
    application.Sync();
}

static void wait_for_paints(PApplication& application, const BitmapPaintView& first, const BitmapPaintView& second, size_t count)
{
    wait_for_paints(application, [&first, &second, count] { return first.GetPaintCount() >= count && second.GetPaintCount() >= count; });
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

static constexpr PColorTransform SWAP_RED_GREEN(std::array<float, 12>{
    0.0f, 1.0f, 0.0f, 0.0f,
    1.0f, 0.0f, 0.0f, 0.0f,
    0.0f, 0.0f, 1.0f, 0.0f
});

static void draw_transform_row(PView& target, const PBrush& brush, float row)
{
    target.DrawLine(0, row, 3, row);
    target.FillRect(PRect(4, row, 8, row + 1), brush);
    target.EraseRect(PRect(8, row, 12, row + 1));
}

static void check_transform_row(const PBitmap& bitmap, size_t row, PColor foreground, PColor drawingBrush, PColor background)
{
    SCOPED_TRACE(row);
    EXPECT_EQ(read_pixel(bitmap, 1, row), foreground.GetColor16());
    EXPECT_EQ(read_pixel(bitmap, 5, row), drawingBrush.GetColor16());
    EXPECT_EQ(read_pixel(bitmap, 9, row), background.GetColor16());
}

TEST(BitmapDrawing, ColorTransformsApplyIndependentlyAndResetToIdentity)
{
    RunGUITest([](PApplication&)
    {
        const PColor    red(255, 0, 0);
        const PColor    green(0, 255, 0);
        const PBrush    brush(red);

        Ptr<PBitmap>    bitmap  = ptr_new<PBitmap>(12, 8, PEColorSpace::RGB16, BITMAP_FLAGS);
        Ptr<PView>      view    = ptr_new<PView>("view", PViewFlag::WillDraw);
        Ptr<PView>      preset  = ptr_new<PView>("preset", PViewFlag::WillDraw);

        ASSERT_TRUE(bitmap->IsValid());

        view->SetFrame(PRect(0, 0, 12, 7));
        view->SetFgColor(red);
        view->SetBackgroundBrush(brush);
        bitmap->AddChild(view);

        preset->SetFrame(PRect(0, 7, 12, 8));
        preset->SetFgColor(red);
        preset->SetColorTransform(SWAP_RED_GREEN);
        preset->SetBackgroundBrush(brush);
        preset->SetBackgroundColorTransform(SWAP_RED_GREEN);
        bitmap->AddChild(preset);

        draw_transform_row(*view, brush, 0);
        view->SetDrawingBrushColorTransform(SWAP_RED_GREEN);
        draw_transform_row(*view, brush, 1);
        view->SetColorTransform(SWAP_RED_GREEN);
        draw_transform_row(*view, brush, 2);
        view->SetBackgroundColorTransform(SWAP_RED_GREEN);
        draw_transform_row(*view, brush, 3);

        view->SetDrawingBrushColorTransform(PColorTransform::identity);
        draw_transform_row(*view, brush, 4);
        view->SetColorTransform(PColorTransform::identity);
        view->SetBackgroundColorTransform(PColorTransform::identity);
        draw_transform_row(*view, brush, 5);

        view->SetBackgroundColorTransform(SWAP_RED_GREEN);
        draw_transform_row(*view, brush, 6);
        draw_transform_row(*preset, brush, 0);
        bitmap->Sync();

        check_transform_row(*bitmap, 0, red, red, red);
        check_transform_row(*bitmap, 1, red, green, red);
        check_transform_row(*bitmap, 2, green, green, red);
        check_transform_row(*bitmap, 3, green, green, green);
        check_transform_row(*bitmap, 4, green, red, green);
        check_transform_row(*bitmap, 5, red, red, red);
        check_transform_row(*bitmap, 6, red, red, green);
        check_transform_row(*bitmap, 7, green, red, green);
    });
}

TEST(BitmapDrawing, InheritedTransformsFollowInPlaceEditsAndLocalOverrides)
{
    RunGUITest([](PApplication&)
    {
        const PColor    red(255, 0, 0);
        const PColor    green(0, 255, 0);
        const PColor    blue(0, 0, 255);

        const PColorTransform swapRedBlue(std::array<float, 12>{
            0.0f, 0.0f, 1.0f, 0.0f,
            0.0f, 1.0f, 0.0f, 0.0f,
            1.0f, 0.0f, 0.0f, 0.0f
        });

        Ptr<PBitmap>    bitmap  = ptr_new<PBitmap>(16, 7, PEColorSpace::RGB16, BITMAP_FLAGS);
        Ptr<PView>      parent  = ptr_new<PView>("parent");
        Ptr<PView>      branch  = ptr_new<PView>("branch");
        Ptr<PView>      leaf    = ptr_new<PView>("leaf", PViewFlag::WillDraw);
        Ptr<PView>      sibling = ptr_new<PView>("sibling", PViewFlag::WillDraw);

        ASSERT_TRUE(bitmap->IsValid());

        parent->SetFrame(PRect(0, 0, 16, 7));
        branch->SetFrame(PRect(0, 0, 8, 7));
        leaf->SetFrame(branch->GetBounds());
        sibling->SetFrame(PRect(8, 0, 16, 7));
        branch->AddChild(leaf);
        parent->AddChild(branch);
        parent->AddChild(sibling);
        bitmap->AddChild(parent);

        const auto drawRow = [&leaf, &sibling, red](float row)
        {
            const PRect rect(0, row, 8, row + 1);

            leaf->FillRect(rect, red);
            sibling->FillRect(rect, red);
        };

        drawRow(0);
        parent->SetColorTransform(SWAP_RED_GREEN);
        drawRow(1);
        parent->SetColorTransform(PColorTransform::identity);
        drawRow(2);

        parent->SetColorTransform(SWAP_RED_GREEN);
        branch->SetColorTransform(swapRedBlue);
        drawRow(3);
        parent->SetColorTransform(swapRedBlue);
        drawRow(4);

        branch->SetColorTransform(PColorTransform::identity);
        drawRow(5);
        parent->SetColorTransform(SWAP_RED_GREEN);
        drawRow(6);
        bitmap->Sync();

        const auto checkRow = [&bitmap](size_t row, PColor leafColor, PColor siblingColor)
        {
            SCOPED_TRACE(row);
            EXPECT_EQ(read_pixel(*bitmap, 4, row), leafColor.GetColor16());
            EXPECT_EQ(read_pixel(*bitmap, 12, row), siblingColor.GetColor16());
        };

        checkRow(0, red, red);
        checkRow(1, green, green);
        checkRow(2, red, red);
        checkRow(3, blue, green);
        checkRow(4, red, blue);
        checkRow(5, blue, blue);
        checkRow(6, green, green);
    });
}

TEST(BitmapDrawing, IgnoringAnIdentityTransformRebindsDescendantsBeforeTheParentChanges)
{
    RunGUITest([](PApplication&)
    {
        const PColor    red(255, 0, 0);
        const PColor    green(0, 255, 0);
        const PBrush    brush(red);

        Ptr<PBitmap>    bitmap  = ptr_new<PBitmap>(12, 5, PEColorSpace::RGB16, BITMAP_FLAGS);
        Ptr<PView>      parent  = ptr_new<PView>("parent");
        Ptr<PView>      filter  = ptr_new<PView>("filter");
        Ptr<PView>      leaf    = ptr_new<PView>("leaf", PViewFlag::WillDraw);

        ASSERT_TRUE(bitmap->IsValid());

        parent->SetFrame(PRect(0, 0, 12, 5));
        parent->SetColorTransform(SWAP_RED_GREEN);
        filter->SetFrame(parent->GetBounds());
        leaf->SetFrame(filter->GetBounds());
        leaf->SetFgColor(red);
        leaf->SetBackgroundBrush(brush);
        filter->AddChild(leaf);
        parent->AddChild(filter);
        bitmap->AddChild(parent);

        // An unchanged channel can still require a different source for future updates.
        filter->MergeFlags(PViewFlag::IgnoreParentBackgroundColorTransform);
        parent->SetBackgroundColorTransform(SWAP_RED_GREEN);
        EXPECT_TRUE(leaf->GetFullState().BackgroundColorTransform.IsIdentity());
        draw_transform_row(*leaf, brush, 0);

        parent->SetDrawingBrushColorTransform(SWAP_RED_GREEN);
        filter->MergeFlags(PViewFlag::IgnoreParentColorTransform);
        draw_transform_row(*leaf, brush, 1);

        filter->ClearFlags(PViewFlag::IgnoreParentBackgroundColorTransform);
        filter->MergeFlags(PViewFlag::IgnoreParentDrawingBrushColorTransform);
        draw_transform_row(*leaf, brush, 2);

        filter->MergeFlags(PVIEW_COLOR_TRANSFORM_INHERITANCE_FLAGS);
        draw_transform_row(*leaf, brush, 3);
        filter->ClearFlags(PVIEW_COLOR_TRANSFORM_INHERITANCE_FLAGS);
        draw_transform_row(*leaf, brush, 4);
        bitmap->Sync();

        check_transform_row(*bitmap, 0, green, red, red);
        check_transform_row(*bitmap, 1, red, green, red);
        check_transform_row(*bitmap, 2, red, red, green);
        check_transform_row(*bitmap, 3, red, red, red);
        check_transform_row(*bitmap, 4, green, green, green);
    });
}

TEST(BitmapDrawing, ReparentedDescendantsFollowTheNewParentWithAnEqualTransform)
{
    RunGUITest([](PApplication&)
    {
        const PColor    red(255, 0, 0);
        const PColor    green(0, 255, 0);

        Ptr<PBitmap>    bitmap  = ptr_new<PBitmap>(8, 2, PEColorSpace::RGB16, BITMAP_FLAGS);
        Ptr<PView>      first   = ptr_new<PView>("first");
        Ptr<PView>      second  = ptr_new<PView>("second");
        Ptr<PView>      branch  = ptr_new<PView>("branch");
        Ptr<PView>      leaf    = ptr_new<PView>("leaf", PViewFlag::WillDraw);

        ASSERT_TRUE(bitmap->IsValid());

        first->SetFrame(PRect(0, 0, 8, 2));
        second->SetFrame(first->GetBounds());
        first->SetColorTransform(SWAP_RED_GREEN);
        second->SetColorTransform(SWAP_RED_GREEN);
        branch->SetFrame(first->GetBounds());
        leaf->SetFrame(branch->GetBounds());
        branch->AddChild(leaf);
        first->AddChild(branch);
        bitmap->AddChild(first);
        bitmap->AddChild(second);

        first->RemoveChild(branch);
        second->AddChild(branch);
        first->SetColorTransform(PColorTransform::identity);
        EXPECT_EQ(leaf->GetFullState().ColorTransform, SWAP_RED_GREEN);
        leaf->FillRect(PRect(0, 0, 8, 1), red);

        second->SetColorTransform(PColorTransform::identity);
        EXPECT_TRUE(leaf->GetFullState().ColorTransform.IsIdentity());
        leaf->FillRect(PRect(0, 1, 8, 2), red);
        bitmap->Sync();

        EXPECT_EQ(read_pixel(*bitmap, 4, 0), green.GetColor16());
        EXPECT_EQ(read_pixel(*bitmap, 4, 1), red.GetColor16());
    });
}

TEST(BitmapDrawing, PartialInvalidationThenResizingASiblingPreservesClipping)
{
    RunGUITest([](PApplication&)
    {
        const PColor    red(255, 0, 0);
        const PColor    blue(0, 0, 255);

        Ptr<PBitmap>    bitmap      = ptr_new<PBitmap>(32, 16, PEColorSpace::RGB16, BITMAP_FLAGS);
        Ptr<PView>      background  = ptr_new<PView>("background", PViewFlag::WillDraw);
        Ptr<PView>      left        = ptr_new<PView>("left", PViewFlag::WillDraw);
        Ptr<PView>      right       = ptr_new<PView>("right", PViewFlag::WillDraw);

        ASSERT_TRUE(bitmap->IsValid());

        background->SetFrame(PRect(0, 0, 32, 16));
        left->SetFrame(PRect(0, 0, 8, 16));
        right->SetFrame(PRect(24, 0, 32, 16));
        bitmap->AddChild(background);
        bitmap->AddChild(left);
        background->FillRect(background->GetBounds(), red);
        bitmap->Sync();

        // Adding the right sibling invalidates the parent without touching the left sibling.
        bitmap->AddChild(right);
        left->SetFrame(PRect(0, 0, 12, 16));
        left->SetFrame(PRect(0, 0, 16, 16));

        left->FillRect(left->GetBounds(), blue);
        right->FillRect(right->GetBounds(), blue);
        background->FillRect(background->GetBounds(), red);
        bitmap->Sync();

        EXPECT_EQ(read_pixel(*bitmap, 14, 8), blue.GetColor16());
        EXPECT_EQ(read_pixel(*bitmap, 20, 8), red.GetColor16());
        EXPECT_EQ(read_pixel(*bitmap, 28, 8), blue.GetColor16());

        left->SetFrame(PRect(0, 0, 8, 16));
        background->FillRect(background->GetBounds(), red);
        bitmap->Sync();

        EXPECT_EQ(read_pixel(*bitmap, 4, 8), blue.GetColor16());
        EXPECT_EQ(read_pixel(*bitmap, 14, 8), red.GetColor16());
    });
}

TEST(BitmapDrawing, ZeroSizedViewPaintsWhenItGetsItsFirstValidFrame)
{
    RunGUITest([](PApplication& application)
    {
        const PColor red(255, 0, 0);

        Ptr<PBitmap>            bitmap  = ptr_new<PBitmap>(32, 16, PEColorSpace::RGB16, BITMAP_FLAGS);
        Ptr<BitmapPaintView>    view    = ptr_new<BitmapPaintView>("view", red);
        Ptr<BitmapPaintView>    marker  = ptr_new<BitmapPaintView>("marker", red);

        ASSERT_TRUE(bitmap->IsValid());
        view->SetFrame(PRect());
        marker->MoveTo(16, 0);
        bitmap->AddChild(view);
        bitmap->AddChild(marker);
        view->Invalidate();
        bitmap->Sync();

        // The marker's paint follows any paint queued for the zero-sized view.
        ASSERT_NO_FATAL_FAILURE(wait_for_paints(application, [&marker] { return marker->GetPaintCount() != 0; }));
        ASSERT_EQ(view->GetPaintCount(), 0u);

        view->SetFrame(PRect(0, 0, 16, 16));
        bitmap->Sync();

        ASSERT_NO_FATAL_FAILURE(wait_for_paints(application, [&view] { return view->GetPaintCount() != 0; }));
        EXPECT_EQ(read_pixel(*bitmap, 8, 8), red.GetColor16());
    });
}

TEST(BitmapDrawing, InitiallyZeroSizedParentPaintsWhenItsCoveringChildIsRemoved)
{
    RunGUITest([](PApplication& application)
    {
        const PColor    red(255, 0, 0);
        const PColor    blue(0, 0, 255);

        Ptr<PBitmap>            bitmap  = ptr_new<PBitmap>(16, 16, PEColorSpace::RGB16, BITMAP_FLAGS);
        Ptr<BitmapPaintView>    parent  = ptr_new<BitmapPaintView>("parent", red);
        Ptr<BitmapPaintView>    child   = ptr_new<BitmapPaintView>("child", blue);

        ASSERT_TRUE(bitmap->IsValid());
        parent->SetFrame(PRect());
        child->SetFrame(PRect());
        parent->AddChild(child);
        bitmap->AddChild(parent);

        parent->SetFrame(PRect(0, 0, 16, 16));
        child->SetFrame(parent->GetBounds());
        bitmap->Sync();

        ASSERT_NO_FATAL_FAILURE(wait_for_paints(application, [&child] { return child->GetPaintCount() != 0; }));
        ASSERT_EQ(parent->GetPaintCount(), 0u);
        EXPECT_EQ(read_pixel(*bitmap, 8, 8), blue.GetColor16());

        parent->RemoveChild(child);
        bitmap->Sync();

        ASSERT_NO_FATAL_FAILURE(wait_for_paints(application, [&parent] { return parent->GetPaintCount() != 0; }));
        EXPECT_EQ(read_pixel(*bitmap, 8, 8), red.GetColor16());
    });
}

TEST(BitmapDrawing, NewlyExposedPixelsAreMergedWithPendingPartialDamage)
{
    RunGUITest([](PApplication& application)
    {
        const PColor    red(255, 0, 0);
        const PColor    blue(0, 0, 255);

        Ptr<PBitmap>            bitmap  = ptr_new<PBitmap>(24, 16, PEColorSpace::RGB16, BITMAP_FLAGS);
        Ptr<BitmapPaintView>    view    = ptr_new<BitmapPaintView>("view", red);

        ASSERT_TRUE(bitmap->IsValid());
        view->SetFrame(PRect());
        bitmap->AddChild(view);

        // The first paint must cover the entire visible area despite the partial invalidation.
        view->SetFrame(PRect(0, 0, 16, 16));
        view->Invalidate(PRect(0, 0, 8, 16));
        bitmap->Sync();

        ASSERT_NO_FATAL_FAILURE(wait_for_paints(application, [&view] { return view->GetPaintCount() >= 1; }));
        EXPECT_EQ(read_pixel(*bitmap, 4, 8), red.GetColor16());
        EXPECT_EQ(read_pixel(*bitmap, 12, 8), red.GetColor16());

        // Only the invalidated left edge and the newly exposed right edge need repainting.
        view->SetColor(blue);
        view->Invalidate(PRect(0, 0, 8, 16));
        view->SetFrame(PRect(0, 0, 24, 16));
        bitmap->Sync();

        ASSERT_NO_FATAL_FAILURE(wait_for_paints(application, [&view] { return view->GetPaintCount() >= 2; }));
        EXPECT_EQ(read_pixel(*bitmap, 4, 8), blue.GetColor16());
        EXPECT_EQ(read_pixel(*bitmap, 12, 8), red.GetColor16());
        EXPECT_EQ(read_pixel(*bitmap, 20, 8), blue.GetColor16());
    });
}

TEST(BitmapDrawing, AddingAndRemovingTheOnlyOpaqueChildUpdatesParentClipping)
{
    RunGUITest([](PApplication& application)
    {
        const PColor    red(255, 0, 0);
        const PColor    green(0, 255, 0);
        const PColor    blue(0, 0, 255);

        Ptr<PBitmap>            bitmap  = ptr_new<PBitmap>(24, 16, PEColorSpace::RGB16, BITMAP_FLAGS);
        Ptr<BitmapPaintView>    parent  = ptr_new<BitmapPaintView>("parent", red);
        Ptr<BitmapPaintView>    child   = ptr_new<BitmapPaintView>("child", blue);

        ASSERT_TRUE(bitmap->IsValid());
        parent->SetFrame(PRect(0, 0, 24, 16));
        bitmap->AddChild(parent);
        bitmap->Sync();

        ASSERT_NO_FATAL_FAILURE(wait_for_paints(application, [&parent] { return parent->GetPaintCount() >= 1; }));
        EXPECT_EQ(read_pixel(*bitmap, 12, 8), red.GetColor16());

        child->MoveTo(8, 0);
        parent->AddChild(child);
        bitmap->Sync();

        ASSERT_NO_FATAL_FAILURE(wait_for_paints(application, [&child] { return child->GetPaintCount() >= 1; }));
        parent->FillRect(parent->GetBounds(), green);
        bitmap->Sync();

        EXPECT_EQ(read_pixel(*bitmap, 4, 8), green.GetColor16());
        EXPECT_EQ(read_pixel(*bitmap, 12, 8), blue.GetColor16());

        const size_t paintCount = parent->GetPaintCount();

        parent->RemoveChild(child);
        bitmap->Sync();

        ASSERT_NO_FATAL_FAILURE(wait_for_paints(application, [&parent, paintCount] { return parent->GetPaintCount() > paintCount; }));
        EXPECT_EQ(read_pixel(*bitmap, 4, 8), green.GetColor16());
        EXPECT_EQ(read_pixel(*bitmap, 12, 8), red.GetColor16());
    });
}

TEST(BitmapDrawing, TogglingDrawOnChildrenChangesParentClipping)
{
    RunGUITest([](PApplication&)
    {
        const PColor    red(255, 0, 0);
        const PColor    green(0, 255, 0);
        const PColor    blue(0, 0, 255);

        Ptr<PBitmap>    bitmap  = ptr_new<PBitmap>(24, 16, PEColorSpace::RGB16, BITMAP_FLAGS);
        Ptr<PView>      parent  = ptr_new<PView>("parent", PViewFlag::WillDraw);
        Ptr<PView>      child   = ptr_new<PView>("child", PViewFlag::WillDraw);

        ASSERT_TRUE(bitmap->IsValid());
        parent->SetFrame(PRect(0, 0, 24, 16));
        child->SetFrame(PRect(8, 0, 24, 16));
        parent->AddChild(child);
        bitmap->AddChild(parent);

        child->FillRect(child->GetBounds(), blue);
        parent->FillRect(parent->GetBounds(), red);
        bitmap->Sync();

        EXPECT_EQ(read_pixel(*bitmap, 12, 8), blue.GetColor16());

        parent->MergeFlags(PViewFlag::DrawOnChildren);
        parent->FillRect(parent->GetBounds(), green);
        bitmap->Sync();

        EXPECT_EQ(read_pixel(*bitmap, 4, 8), green.GetColor16());
        EXPECT_EQ(read_pixel(*bitmap, 12, 8), green.GetColor16());

        parent->ClearFlags(PViewFlag::DrawOnChildren);
        child->FillRect(child->GetBounds(), blue);
        parent->FillRect(parent->GetBounds(), red);
        bitmap->Sync();

        EXPECT_EQ(read_pixel(*bitmap, 4, 8), red.GetColor16());
        EXPECT_EQ(read_pixel(*bitmap, 12, 8), blue.GetColor16());
    });
}

TEST(BitmapDrawing, MovingOverlappingSiblingsRepaintsOnlyOverwrittenSourcePixels)
{
    RunGUITest([](PApplication& application)
    {
        const PColor    red(255, 0, 0);
        const PColor    green(0, 255, 0);
        const PColor    blue(0, 0, 255);

        Ptr<PBitmap>            bitmap  = ptr_new<PBitmap>(32, 16, PEColorSpace::RGB16, BITMAP_FLAGS);
        Ptr<BitmapPaintView>    first   = ptr_new<BitmapPaintView>("first", red);
        Ptr<BitmapPaintView>    second  = ptr_new<BitmapPaintView>("second", blue);

        ASSERT_TRUE(bitmap->IsValid());
        second->MoveTo(8, 0);
        bitmap->AddChild(first);
        bitmap->AddChild(second);
        bitmap->Sync();

        ASSERT_NO_FATAL_FAILURE(wait_for_paints(application, *first, *second, 1));
        EXPECT_EQ(read_pixel(*bitmap, 4, 8), red.GetColor16());
        EXPECT_EQ(read_pixel(*bitmap, 12, 8), blue.GetColor16());
        EXPECT_EQ(read_pixel(*bitmap, 20, 8), blue.GetColor16());

        // The first move overwrites the left half of the second view's source. Only repainted pixels turn green.
        second->SetColor(green);
        first->MoveTo(8, 0);
        second->MoveTo(16, 0);
        bitmap->Sync();

        ASSERT_NO_FATAL_FAILURE(wait_for_paints(application, [&second] { return second->GetPaintCount() >= 2; }));
        EXPECT_EQ(read_pixel(*bitmap, 12, 8), red.GetColor16());
        EXPECT_EQ(read_pixel(*bitmap, 20, 8), green.GetColor16());
        EXPECT_EQ(read_pixel(*bitmap, 28, 8), blue.GetColor16());
    });
}

TEST(BitmapDrawing, NewlyExposedChildRepaintsAfterMovingWithItsParent)
{
    RunGUITest([](PApplication& application)
    {
        const PColor    red(255, 0, 0);
        const PColor    blue(0, 0, 255);

        Ptr<PBitmap>            bitmap  = ptr_new<PBitmap>(48, 16, PEColorSpace::RGB16, BITMAP_FLAGS);
        Ptr<BitmapPaintView>    parent  = ptr_new<BitmapPaintView>("parent", red);
        Ptr<BitmapPaintView>    child   = ptr_new<BitmapPaintView>("child", blue);

        ASSERT_TRUE(bitmap->IsValid());
        parent->AddChild(child);
        bitmap->AddChild(parent);

        // Both views still lack clipping regions during the initial layout.
        parent->SetFrame(PRect(0, 0, 32, 16));
        child->MoveTo(16, 0);
        bitmap->Sync();

        ASSERT_NO_FATAL_FAILURE(wait_for_paints(application, *parent, *child, 1));
        EXPECT_EQ(read_pixel(*bitmap, 8, 8), red.GetColor16());
        EXPECT_EQ(read_pixel(*bitmap, 24, 8), blue.GetColor16());

        // Finish a region rebuild with the child completely outside its parent.
        child->MoveTo(32, 0);
        bitmap->Sync();

        ASSERT_NO_FATAL_FAILURE(wait_for_paints(application, [&parent] { return parent->GetPaintCount() >= 2; }));
        EXPECT_EQ(read_pixel(*bitmap, 24, 8), red.GetColor16());

        parent->MoveTo(8, 0);
        child->MoveTo(0, 0);
        bitmap->Sync();

        ASSERT_NO_FATAL_FAILURE(wait_for_paints(application, *parent, *child, 2));
        EXPECT_EQ(read_pixel(*bitmap, 12, 8), blue.GetColor16());
        EXPECT_EQ(read_pixel(*bitmap, 28, 8), red.GetColor16());
    });
}

TEST(BitmapDrawing, MovingChildResamplesInheritedTextureWhenItsParentAlsoMoves)
{
    RunGUITest([](PApplication& application)
    {
        const PColor    red(255, 0, 0);
        const PColor    blue(0, 0, 255);

        size_t paintCount = 0;

        Ptr<PBitmap>    texture = ptr_new<PBitmap>(2, 1, PEColorSpace::RGB16);
        Ptr<PBitmap>    bitmap  = ptr_new<PBitmap>(24, 8, PEColorSpace::RGB16, BITMAP_FLAGS);

        ASSERT_TRUE(texture->IsValid());
        ASSERT_TRUE(bitmap->IsValid());

        {
            const PBitmapRasterRW   raster  = texture->LockRaster();
            uint16_t*               pixels  = reinterpret_cast<uint16_t*>(raster.Get());

            pixels[0] = red.GetColor16();
            pixels[1] = blue.GetColor16();
        }
        Ptr<PView>  parent  = ptr_new<PView>("parent", PViewFlag::WillDraw);
        Ptr<PView>  child   = ptr_new<PView>("child", PViewFlag::WillDraw);

        parent->SetBackgroundBrush(PBrush(texture));
        parent->SetFrame(PRect(0, 0, 16, 8));
        child->SetFrame(PRect(2, 0, 10, 8));
        child->VFPaint.Connect([&paintCount](PView* view, const PRect& rect) { view->EraseRect(rect); ++paintCount; });

        parent->AddChild(child);
        bitmap->AddChild(parent);
        bitmap->Sync();

        ASSERT_NO_FATAL_FAILURE(wait_for_paints(application, [&paintCount] { return paintCount >= 1; }));
        EXPECT_EQ(read_pixel(*bitmap, 2, 4), red.GetColor16());
        EXPECT_EQ(read_pixel(*bitmap, 3, 4), blue.GetColor16());

        // The parent moves by whole tiles. The child shifts by half a tile within the parent.
        parent->MoveTo(4, 0);
        child->MoveTo(3, 0);
        bitmap->Sync();

        ASSERT_NO_FATAL_FAILURE(wait_for_paints(application, [&paintCount] { return paintCount >= 2; }));
        EXPECT_EQ(read_pixel(*bitmap, 7, 4), blue.GetColor16());
        EXPECT_EQ(read_pixel(*bitmap, 8, 4), red.GetColor16());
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

TEST(BitmapDrawing, QueuedPaintCannotReachANewAttachmentOfTheSameView)
{
    RunGUITest([](PApplication& application)
    {
        Ptr<PBitmap>            bitmap  = ptr_new<PBitmap>(32, 16, PEColorSpace::RGB16, BITMAP_FLAGS);
        Ptr<BitmapPaintView>    view    = ptr_new<BitmapPaintView>("reused", PColor(255, 0, 0));
        Ptr<BitmapPaintView>    marker  = ptr_new<BitmapPaintView>("marker", PColor(0, 255, 0));

        ASSERT_TRUE(bitmap->IsValid());
        bitmap->AddChild(view);
        bitmap->Sync();

        // Sync leaves the original paint in the event FIFO. A later paint on
        // another view tells us that the earlier event has been dispatched.
        const PViewID previous = view->GetServerHandle();

        ASSERT_TRUE(bitmap->RemoveChild(view));
        view->Hide();
        bitmap->AddChild(view);
        ASSERT_NE(view->GetServerHandle(), previous);
        marker->SetFrame(PRect(16, 0, 32, 16));
        bitmap->AddChild(marker);
        bitmap->Sync();

        PEventTimer deadline(TimeValNanos::FromMilliseconds(2000));

        ASSERT_TRUE(deadline.Start(true, &application));

        while (marker->GetPaintCount() == 0)
        {
            ASSERT_TRUE(deadline.IsRunning());
            ASSERT_TRUE(application.Tick());
        }
        EXPECT_EQ(view->GetPaintCount(), 0u);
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
