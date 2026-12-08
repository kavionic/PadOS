// This file is part of PadOS.
//
// Copyright (c) 2026 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////

#include <cmath>
#include <limits>
#include <vector>

#include <gtest/gtest.h>

#include <GUI/Widgets/MVCRowLayout.h>


namespace pados_tests_mvc_row_layout
{

static void CheckVariableGeometry(const PMVCRowLayout& layout, const std::vector<float>& heights, float fallbackHeight)
{
    ASSERT_EQ(layout.GetItemCount(), heights.size());

    double measuredHeight = 0.0;
    size_t measuredCount = 0;

    for (float height : heights)
    {
        if (height > 0.0f)
        {
            measuredHeight += height;
            ++measuredCount;
        }
    }

    const float estimatedHeight = (measuredCount != 0) ? float(measuredHeight / double(measuredCount)) : fallbackHeight;
    EXPECT_FLOAT_EQ(layout.GetEstimatedHeight(), estimatedHeight);

    double position = 0.0;
    for (size_t i = 0; i < heights.size(); ++i)
    {
        const float height = (heights[i] > 0.0f) ? heights[i] : estimatedHeight;
        EXPECT_FLOAT_EQ(layout.GetItemHeight(i), height);
        EXPECT_EQ(layout.IsItemMeasured(i), heights[i] > 0.0f);
        EXPECT_FLOAT_EQ(layout.GetItemPosition(i), float(position));
        EXPECT_EQ(layout.GetItemIndexAtPosition(layout.GetItemPosition(i)), i);
        EXPECT_EQ(layout.GetItemIndexAtPosition(float(position + height * 0.5f)), i);

        if (i + 1 < heights.size() && layout.GetItemSpacing() > 0.0f) {
            EXPECT_EQ(layout.GetItemIndexAtPosition(float(position + height + layout.GetItemSpacing() * 0.5f)), i);
        }
        position += double(height) + layout.GetItemSpacing();
    }

    const float contentHeight = heights.empty() ? 0.0f : float(position - layout.GetItemSpacing());
    EXPECT_FLOAT_EQ(layout.GetContentHeight(), contentHeight);
    EXPECT_EQ(layout.GetItemIndexAtPosition(-1.0f), size_t(-1));
    EXPECT_EQ(layout.GetItemIndexAtPosition(contentHeight), size_t(-1));
    EXPECT_EQ(layout.GetItemIndexAtPosition(std::numeric_limits<float>::quiet_NaN()), size_t(-1));
}

TEST(MVCRowLayout, UniformGeometryAndModeChanges)
{
    PMVCRowLayout layout;
    EXPECT_EQ(layout.GetItemIndexAtPosition(0.0f), size_t(-1));
    EXPECT_FLOAT_EQ(layout.GetContentHeight(), 0.0f);
    layout.SetUniformHeight(18.0f);
    layout.SetItemSpacing(3.0f);

    for (size_t i = 0; i < 10000; ++i) {
        layout.InsertItem(i);
    }

    EXPECT_FLOAT_EQ(layout.GetContentHeight(), 209997.0f);
    for (size_t i = 0; i < layout.GetItemCount(); ++i)
    {
        EXPECT_FLOAT_EQ(layout.GetItemHeight(i), 18.0f);
        EXPECT_FLOAT_EQ(layout.GetItemPosition(i), float(i * 21));
        EXPECT_EQ(layout.GetItemIndexAtPosition(float(i * 21)), i);
        EXPECT_TRUE(layout.IsItemMeasured(i));
    }

    layout.SetUniformHeight(18.35f);
    layout.SetItemSpacing(3.1f);
    for (size_t i = 0; i < layout.GetItemCount(); ++i) {
        EXPECT_EQ(layout.GetItemIndexAtPosition(layout.GetItemPosition(i)), i);
    }

    layout.SetItemSpacing(3.0f);
    layout.SetItemHeight(100, 30.0f);
    layout.SetUniformHeight(0.0f);
    EXPECT_TRUE(layout.IsItemMeasured(100));
    EXPECT_FALSE(layout.IsItemMeasured(0));
    EXPECT_FLOAT_EQ(layout.GetItemHeight(0), 30.0f);
    EXPECT_FLOAT_EQ(layout.GetContentHeight(), 329997.0f);
}

TEST(MVCRowLayout, SampledAverageAndChunkBoundaries)
{
    PMVCRowLayout layout;
    std::vector<float> heights;
    layout.SetEstimatedHeight(17.25f);
    layout.SetItemSpacing(2.5f);

    for (size_t i = 0; i < 1025; ++i)
    {
        layout.InsertItem(i);
        heights.push_back(0.0f);

        if (i % 31 == 0)
        {
            heights[i] = 12.25f + float(i % 7) * 3.5f;
            layout.SetItemHeight(i, heights[i]);
        }
    }
    CheckVariableGeometry(layout, heights, 17.25f);

    layout.SetItemHeight(1024, 75.5f);
    heights[1024] = 75.5f;
    layout.SetItemHeight(0, 42.25f);
    heights[0] = 42.25f;
    CheckVariableGeometry(layout, heights, 17.25f);

    layout.InvalidateAllHeights();
    heights.assign(heights.size(), 0.0f);
    CheckVariableGeometry(layout, heights, 17.25f);

    layout.SetItemHeight(63, 35.0f);
    heights[63] = 35.0f;
    layout.SetItemHeight(1024, 45.0f);
    heights[1024] = 45.0f;
    CheckVariableGeometry(layout, heights, 17.25f);

    layout.RemoveItem(1024);
    heights.pop_back();
    layout.RemoveItem(1023);
    heights.pop_back();
    layout.InvalidateAllHeights();
    heights.assign(heights.size(), 0.0f);
    CheckVariableGeometry(layout, heights, 17.25f);
}

TEST(MVCRowLayout, InvalidationAndMiddleChanges)
{
    PMVCRowLayout layout;
    std::vector<float> heights;
    layout.SetEstimatedHeight(19.5f);
    layout.SetItemSpacing(1.0f);

    for (size_t i = 0; i < 257; ++i)
    {
        const float height = 15.0f + float(i % 13);
        layout.InsertItem(i);
        layout.SetItemHeight(i, height);
        heights.push_back(height);
    }

    for (size_t i = 2; i < heights.size(); i += 3)
    {
        layout.InvalidateItem(i);
        heights[i] = 0.0f;
    }
    CheckVariableGeometry(layout, heights, 19.5f);

    layout.InsertItem(63);
    heights.insert(heights.begin() + 63, 0.0f);
    layout.RemoveItem(128);
    heights.erase(heights.begin() + 128);
    layout.RemoveItem(0);
    heights.erase(heights.begin());
    layout.InsertItem(layout.GetItemCount());
    heights.push_back(0.0f);
    CheckVariableGeometry(layout, heights, 19.5f);

    layout.InvalidateItem(0);
    heights[0] = 0.0f;
    CheckVariableGeometry(layout, heights, 19.5f);

    layout.Clear();
    layout.InvalidateAllHeights();
    heights.clear();
    CheckVariableGeometry(layout, heights, 19.5f);
    layout.InsertItem(0);
    heights.push_back(0.0f);
    CheckVariableGeometry(layout, heights, 19.5f);
}

}
