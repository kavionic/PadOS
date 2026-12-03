// This file is part of PadOS.
//
// Copyright (c) 2026 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////

#include <cstring>
#include <vector>

#include <gtest/gtest.h>

#include <ApplicationServer/ViewProtocol.h>

TEST(ViewProtocol, PreservesEveryStateFieldAndOwnsVariableData)
{
    PViewFullState original;
    original.Name = "View with UTF-8 \xc3\x85 and a name longer than inline storage";
    original.DashPattern = {1.5f, 2.25f, 3.75f, 4.5f};
    original.DrawingRegion.m_Rects = {PIRect(1, 2, 30, 40), PIRect(50, 60, 70, 80)};
    original.ShapeRegion.m_Rects = {PIRect(3, 4, 31, 41), PIRect(51, 61, 71, 81)};
    original.Frame = PRect(11.5f, 12.5f, 150.5f, 180.5f);
    original.ScrollOffset = PPoint(-3.5f, 4.5f);
    original.PenPosition = PPoint(23.5f, 24.5f);
    original.BackgroundBrushOrigin = PPoint(5.5f, 6.5f);
    original.DrawingBrushOrigin = PPoint(7.5f, 8.5f);
    original.ColorTransform = PColorTransform({0.5f, 0.0f, 0.0f, 0.25f, 0.0f, 0.75f, 0.0f, 0.0f, 0.0f, 0.0f, 0.875f, 0.0f});
    original.DrawingBrushColorTransform = PColorTransform({0.25f, 0.0f, 0.0f, 0.0f, 0.0f, 0.5f, 0.0f, 0.125f, 0.0f, 0.0f, 0.75f, 0.0f});
    original.BackgroundColorTransform = PColorTransform({0.75f, 0.0f, 0.0f, 0.0f, 0.0f, 0.875f, 0.0f, 0.0f, 0.0f, 0.0f, 0.5f, 0.375f});
    original.BackgroundBrush.Scale = PPoint(1.25f, 1.5f);
    original.BackgroundBrush.Color = PColor(10, 20, 30, 40);
    original.BackgroundBrush.ImageID = 17;
    original.BackgroundBrush.Type = PBrushType::Image;
    original.BackgroundBrush.Style = PBrushStyle::TexturePattern;
    original.DrawingBrush.Scale = PPoint(1.75f, 2.5f);
    original.DrawingBrush.Color = PColor(50, 60, 70, 80);
    original.DrawingBrush.ImageID = 29;
    original.DrawingBrush.Type = PBrushType::Bitmap;
    original.DrawingBrush.Style = PBrushStyle::TexturePattern;
    original.Flags = PViewFlag::WillDraw | PViewFlag::ClearBackground | PViewFlag::IgnoreParentColorTransform;
    original.FgColor = PColor(90, 100, 110, 120);
    original.FontHandle = 31;
    original.PenWidth = 2.75f;
    original.MiterLimit = 6.5f;
    original.DashOffset = 3.25f;
    original.HitMode = PViewHitMode::IgnoreThis;
    original.FocusKeyboardMode = PFocusKeyboardMode::Numeric;
    original.DrawingMode = PDrawingMode::Blend;
    original.CapStyle = PCapStyle::Round;
    original.JointStyle = PJointStyle::Miter;
    original.IsVisible = false;
    original.HasDrawingRegion = true;
    original.HasShapeRegion = true;
    const PViewFullState expected = original;
    const size_t length = PArgumentPacker<PViewFullState>::GetSize(original);
    std::vector<uint8_t> buffer(length);
    ASSERT_EQ(PArgumentPacker<PViewFullState>::Write(original, buffer.data(), buffer.size()), ssize_t(length));
    original.Name.clear();
    original.DashPattern.clear();
    original.DrawingRegion.Clear();
    original.ShapeRegion.Clear();
    PViewFullState restored;
    ASSERT_EQ(PArgumentPacker<PViewFullState>::Read(buffer.data(), buffer.size(), &restored), ssize_t(length));
    std::memset(buffer.data(), 0, buffer.size());
    EXPECT_EQ(restored, expected);
}

TEST(ViewProtocol, DistinguishesAbsentAndEnabledEmptyRegions)
{
    for (const bool hasDrawingRegion : {false, true})
    {
        for (const bool hasShapeRegion : {false, true})
        {
            PViewFullState original;
            original.HasDrawingRegion = hasDrawingRegion;
            original.HasShapeRegion = hasShapeRegion;
            const size_t length = PArgumentPacker<PViewFullState>::GetSize(original);
            std::vector<uint8_t> buffer(length);
            ASSERT_EQ(PArgumentPacker<PViewFullState>::Write(original, buffer.data(), buffer.size()), ssize_t(length));
            PViewFullState restored;
            restored.HasDrawingRegion = !hasDrawingRegion;
            restored.HasShapeRegion = !hasShapeRegion;
            restored.DrawingRegion.Set(PIRect(1, 2, 3, 4));
            restored.ShapeRegion.Set(PIRect(5, 6, 7, 8));
            ASSERT_EQ(PArgumentPacker<PViewFullState>::Read(buffer.data(), buffer.size(), &restored), ssize_t(length));
            EXPECT_EQ(restored.HasDrawingRegion, hasDrawingRegion);
            EXPECT_EQ(restored.HasShapeRegion, hasShapeRegion);
            EXPECT_TRUE(restored.DrawingRegion.IsEmpty());
            EXPECT_TRUE(restored.ShapeRegion.IsEmpty());
        }
    }
}

TEST(ViewProtocol, RejectsTruncatedFieldsAndAlignmentPadding)
{
    PViewFullState original;
    original.Name = "view";
    original.DashPattern = {2.5f, 3.5f};
    const size_t length = PArgumentPacker<PViewFullState>::GetSize(original);
    std::vector<uint8_t> buffer(length);
    ASSERT_EQ(PArgumentPacker<PViewFullState>::Write(original, buffer.data(), buffer.size()), ssize_t(length));
    PViewFullState restored;
    EXPECT_EQ(PArgumentPacker<PViewFullState>::Read(buffer.data(), sizeof(uint32_t), &restored), -1);
    const size_t dashPatternOffset = align_argument_size(PArgumentPacker<PString>::GetSize(original.Name));
    EXPECT_EQ(PArgumentPacker<PViewFullState>::Read(buffer.data(), dashPatternOffset + sizeof(uint32_t) + sizeof(float), &restored), -1);
    EXPECT_EQ(PArgumentPacker<PViewFullState>::Read(buffer.data(), length - sizeof(uint32_t), &restored), -1);
    EXPECT_EQ(PArgumentPacker<PViewFullState>::Read(buffer.data(), length - 1, &restored), -1);
    EXPECT_EQ(PArgumentPacker<PViewFullState>::Write(original, buffer.data(), length - 1), -1);
}
