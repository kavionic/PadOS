// This file is part of PadOS.
//
// Copyright (c) 2026 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////

#include <algorithm>
#include <array>
#include <limits>
#include <vector>

#include <gtest/gtest.h>

#include <GUI/Widgets/Button.h>
#include <GUI/Widgets/MVCColumnView.h>
#include <GUI/Widgets/MVCColumnViewItemView.h>
#include <GUI/Widgets/ScrollBar.h>
#include <GUI/Widgets/ScrollView.h>
#include <System/ExceptionHandling.h>
#include <Threads/ObjectWaitGroup.h>

#include "GUITest.h"

class PMVCColumnViewTestItem : public PtrTarget
{
public:
    explicit PMVCColumnViewTestItem(size_t value) : m_Value(value) {}

    size_t GetValue() const { return m_Value; }

private:
    size_t m_Value;
};

class PMVCColumnViewTestView : public PMVCColumnView
{
public:
    using PMVCColumnView::PMVCColumnView;

    Ptr<PView> GetContentView() const { return m_ContentView; }
    Ptr<PScrollView> GetScrollContainer() const { return GetScrollView(); }
};

TEST(MVCColumnView, ExplicitUniformHeightSupportsTenThousandRowsWithoutMeasuring)
{
    RunGUITest([](PApplication&)
    {
        static constexpr size_t ROW_COUNT = 10000;
        static constexpr float ROW_HEIGHT = 24.0f;
        Ptr<PMVCColumnViewTestView> view = ptr_new<PMVCColumnViewTestView>("uniform_columns");
        view->SetFrame(PRect(0.0f, 0.0f, 360.0f, 240.0f));
        const size_t column = view->InsertColumn("Value", 280.0f);
        ASSERT_TRUE(view->SetColumnHeightDependsOnWidth(column, true));
        view->SetUniformItemHeight(true, ROW_HEIGHT);
        size_t measurementCount = 0;
        view->VFGetItemHeight.Connect([&measurementCount](Ptr<const PtrTarget>, const std::vector<PColumnViewColumn>&)
        {
            ++measurementCount;
            return ROW_HEIGHT;
        });
        view->BeginUpdate();
        for (size_t index = 0; index < ROW_COUNT; ++index) {
            view->AddItem(ptr_new<PMVCColumnViewTestItem>(index));
        }
        view->EndUpdate();
        view->RefreshLayout(5, true);

        const float spacing = view->GetStyleMetrics().RowSpacing;
        const float expectedHeight = float(ROW_COUNT) * ROW_HEIGHT + float(ROW_COUNT - 1) * spacing;
        EXPECT_EQ(view->GetItemCount(), ROW_COUNT);
        EXPECT_FLOAT_EQ(view->GetContentSize().y, expectedHeight);
        EXPECT_EQ(measurementCount, 0u);
        ASSERT_TRUE(view->SetColumnWidth(column, 180.0f));
        view->RefreshLayout(5, true);
        EXPECT_FLOAT_EQ(view->GetContentSize().y, expectedHeight);
        for (size_t index : {size_t(0), size_t(127), ROW_COUNT - 1})
        {
            const float position = float(index) * (ROW_HEIGHT + spacing) + ROW_HEIGHT * 0.5f;
            EXPECT_EQ(view->GetItemIndexAtPosition(PPoint(1.0f, position)), index);
        }
        EXPECT_EQ(view->GetItemIndexAtPosition(PPoint(1.0f, -1.0f)), INVALID_INDEX);
        EXPECT_EQ(view->GetItemIndexAtPosition(PPoint(1.0f, expectedHeight)), INVALID_INDEX);
        EXPECT_EQ(measurementCount, 0u);
    });
}

TEST(MVCColumnView, UniformHeightMeasuresOneRepresentativeRow)
{
    RunGUITest([](PApplication&)
    {
        static constexpr size_t ROW_COUNT = 1000;
        static constexpr float ROW_HEIGHT = 31.0f;
        Ptr<PMVCColumnViewTestView> view = ptr_new<PMVCColumnViewTestView>("measured_uniform_columns");
        view->SetFrame(PRect(0.0f, 0.0f, 360.0f, 240.0f));
        const size_t fixedColumn = view->InsertColumn("Value", 100.0f);
        const size_t wrappingColumn = view->InsertColumn("Description", 100.0f);
        ASSERT_TRUE(view->SetColumnHeightDependsOnWidth(wrappingColumn, true));
        view->SetUniformItemHeight(true);
        size_t measurementCount = 0;
        view->VFGetItemHeight.Connect([&measurementCount](Ptr<const PtrTarget>, const std::vector<PColumnViewColumn>&)
        {
            ++measurementCount;
            return ROW_HEIGHT;
        });
        view->BeginUpdate();
        for (size_t index = 0; index < ROW_COUNT; ++index) {
            view->AddItem(ptr_new<PMVCColumnViewTestItem>(index));
        }
        view->EndUpdate();
        view->RefreshLayout(5, true);

        EXPECT_EQ(measurementCount, 1u);
        const float spacing = view->GetStyleMetrics().RowSpacing;
        EXPECT_FLOAT_EQ(view->GetContentSize().y, float(ROW_COUNT) * ROW_HEIGHT + float(ROW_COUNT - 1) * spacing);
        ASSERT_TRUE(view->SetColumnWidth(fixedColumn, 150.0f));
        view->RefreshLayout(5, true);
        EXPECT_EQ(measurementCount, 1u);
        ASSERT_TRUE(view->SetColumnWidth(wrappingColumn, 150.0f));
        view->RefreshLayout(5, true);
        EXPECT_EQ(measurementCount, 2u);
        view->MakeVisible(ROW_COUNT - 1);
        view->RefreshLayout(5, true);
        EXPECT_EQ(measurementCount, 2u);
    });
}

TEST(MVCColumnView, VariableHeightQueriesDoNotMeasureOrChangeTheEstimatedLayout)
{
    RunGUITest([](PApplication&)
    {
        static constexpr size_t ROW_COUNT = 10000;
        Ptr<PMVCColumnViewTestView> view = ptr_new<PMVCColumnViewTestView>("lazy_columns");
        view->SetFrame(PRect(0.0f, 0.0f, 360.0f, 240.0f));
        view->InsertColumn("Value", 280.0f);
        view->SetEstimatedItemHeight(24.0f);
        size_t measurementCount = 0;
        view->VFGetItemHeight.Connect([&measurementCount](Ptr<const PtrTarget> item, const std::vector<PColumnViewColumn>&)
        {
            ++measurementCount;
            return 20.0f + float(ptr_static_cast<const PMVCColumnViewTestItem>(item)->GetValue() % 5) * 3.0f;
        });
        view->BeginUpdate();
        for (size_t index = 0; index < ROW_COUNT; ++index) {
            view->AddItem(ptr_new<PMVCColumnViewTestItem>(index));
        }
        EXPECT_EQ(measurementCount, 0u);
        view->EndUpdate();
        view->RefreshLayout(5, true);
        EXPECT_GT(measurementCount, 0u);
        EXPECT_LT(measurementCount, ROW_COUNT / 10);

        const size_t previousMeasurementCount = measurementCount;
        const PPoint previousContentSize = view->GetContentSize();
        const PPoint previousScrollOffset = view->GetContentView()->GetScrollOffset();
        for (float fraction : {0.1f, 0.5f, 0.9f})
        {
            const PPoint position(1.0f, previousContentSize.y * fraction);
            const size_t index = view->GetItemIndexAtPosition(position);
            EXPECT_LT(index, ROW_COUNT);
            EXPECT_EQ(view->GetItemIndexAtPosition(position), index);
        }
        EXPECT_EQ(measurementCount, previousMeasurementCount);
        EXPECT_EQ(view->GetContentSize(), previousContentSize);
        EXPECT_EQ(view->GetContentView()->GetScrollOffset(), previousScrollOffset);
    });
}

TEST(MVCColumnView, OnlyHeightSensitiveColumnWidthsInvalidateRowHeights)
{
    RunGUITest([](PApplication&)
    {
        Ptr<PMVCColumnViewTestView> view = ptr_new<PMVCColumnViewTestView>("width_dependent_columns");
        view->SetFrame(PRect(0.0f, 0.0f, 360.0f, 400.0f));
        const size_t fixedColumn = view->InsertColumn("Value", 100.0f);
        const size_t wrappingColumn = view->InsertColumn("Description", 100.0f);
        ASSERT_TRUE(view->SetColumnHeightDependsOnWidth(wrappingColumn, true));
        std::array<size_t, 2> measurementCounts{};
        view->VFGetItemHeight.Connect([&measurementCounts](Ptr<const PtrTarget> item, const std::vector<PColumnViewColumn>& columns)
        {
            const size_t index = ptr_static_cast<const PMVCColumnViewTestItem>(item)->GetValue();
            ++measurementCounts[index];
            return (2000.0f + float(index) * 400.0f) / columns[1].Width;
        });
        view->BeginUpdate();
        view->AddItem(ptr_new<PMVCColumnViewTestItem>(0));
        view->AddItem(ptr_new<PMVCColumnViewTestItem>(1));
        view->EndUpdate();
        view->RefreshLayout(5, true);
        ASSERT_GT(measurementCounts[0], 0u);
        ASSERT_GT(measurementCounts[1], 0u);
        const std::array<size_t, 2> previousCounts = measurementCounts;

        ASSERT_TRUE(view->SetColumnWidth(fixedColumn, 300.0f));
        view->RefreshLayout(5, true);
        EXPECT_EQ(measurementCounts, previousCounts);
        view->SetFrame(PRect(0.0f, 0.0f, 480.0f, 400.0f));
        view->RefreshLayout(5, true);
        EXPECT_EQ(measurementCounts, previousCounts);
        ASSERT_TRUE(view->SetColumnWidth(wrappingColumn, 160.0f));
        view->RefreshLayout(5, true);
        EXPECT_GT(measurementCounts[0], previousCounts[0]);
        EXPECT_GT(measurementCounts[1], previousCounts[1]);
    });
}

TEST(MVCColumnView, SelectionFollowsItemsThroughInsertRemoveAndSort)
{
    RunGUITest([](PApplication&)
    {
        Ptr<PMVCColumnView> view = ptr_new<PMVCColumnView>("selected_columns", PMVCBaseViewFlag::MultiSelect);
        view->SetUniformItemHeight(true, 24.0f);
        Ptr<PMVCColumnViewTestItem> firstSelected = ptr_new<PMVCColumnViewTestItem>(30);
        Ptr<PMVCColumnViewTestItem> secondSelected = ptr_new<PMVCColumnViewTestItem>(20);
        Ptr<PMVCColumnViewTestItem> unselected = ptr_new<PMVCColumnViewTestItem>(10);
        view->BeginUpdate();
        view->AddItem(firstSelected);
        view->AddItem(unselected);
        view->AddItem(secondSelected);
        view->EndUpdate();
        view->SetItemSelection(0, true);
        view->SetItemSelection(2, true);

        view->InsertItem(1, ptr_new<PMVCColumnViewTestItem>(40));
        EXPECT_TRUE(view->GetItemSelection(0));
        EXPECT_TRUE(view->GetItemSelection(3));
        EXPECT_EQ(view->GetSelectionSet().size(), 2u);
        EXPECT_EQ(view->RemoveItem(2), unselected);
        EXPECT_TRUE(view->GetItemSelection(0));
        EXPECT_TRUE(view->GetItemSelection(2));

        view->Sort([](const PMVCColumnViewTestItem& lhs, const PMVCColumnViewTestItem& rhs) { return lhs.GetValue() < rhs.GetValue(); });
        EXPECT_EQ(view->GetItemAt(0), secondSelected);
        EXPECT_EQ(view->GetItemAt(1), firstSelected);
        EXPECT_TRUE(view->GetItemSelection(0));
        EXPECT_TRUE(view->GetItemSelection(1));
        EXPECT_FALSE(view->GetItemSelection(2));
        EXPECT_EQ(view->GetSelectionSet().size(), 2u);
        EXPECT_EQ(view->RemoveItem(0), secondSelected);
        EXPECT_EQ(view->GetFirstSelected(), 0u);
        EXPECT_EQ(view->GetItemAt(0), firstSelected);
        EXPECT_EQ(view->GetSelectionSet().size(), 1u);

        view->Clear();
        EXPECT_EQ(view->GetItemCount(), 0u);
        EXPECT_TRUE(view->GetSelectionSet().empty());
        EXPECT_EQ(view->GetFirstSelected(), INVALID_INDEX);
    });
}

TEST(MVCColumnView, ColumnIdentifiersSurviveReorderingAndRejectInvalidWidths)
{
    RunGUITest([](PApplication&)
    {
        Ptr<PMVCColumnView> view = ptr_new<PMVCColumnView>("identified_columns");
        ASSERT_EQ(view->InsertColumn("First", 100.0f, 101), 101u);
        ASSERT_EQ(view->InsertColumn("Second", 150.0f, 202), 202u);
        ASSERT_EQ(view->InsertColumn("Third", 200.0f, 303), 303u);
        EXPECT_EQ(view->InsertColumn("Duplicate", 80.0f, 101), INVALID_INDEX);
        EXPECT_EQ(view->InsertColumn("Invalid", -1.0f), INVALID_INDEX);
        EXPECT_EQ(view->GetColumns().size(), 3u);
        view->SetSortColumn(202, true);
        ASSERT_TRUE(view->MoveColumn(202, 0));
        EXPECT_EQ(view->GetColumns()[0].Identifier, 202u);
        EXPECT_EQ(view->GetColumns()[1].Identifier, 101u);
        EXPECT_EQ(view->GetColumnViewStyleData().SortColumn, 202u);
        ASSERT_NE(view->GetColumn(202), nullptr);
        EXPECT_EQ(view->GetColumn(202)->Title, "Second");

        const PRect firstFrame = view->GetColumnFrame(202);
        const PRect secondFrame = view->GetColumnFrame(101);
        EXPECT_FLOAT_EQ(firstFrame.Width(), 150.0f);
        EXPECT_FLOAT_EQ(firstFrame.right, secondFrame.left);
        EXPECT_EQ(view->GetColumnAtPosition((firstFrame.left + firstFrame.right) * 0.5f), 202u);
        EXPECT_FALSE(view->SetColumnWidth(202, std::numeric_limits<float>::infinity()));
        EXPECT_FALSE(view->SetColumnWidth(202, std::numeric_limits<float>::quiet_NaN()));
        EXPECT_FLOAT_EQ(view->GetColumn(202)->Width, 150.0f);
        EXPECT_TRUE(view->SetColumnWidth(202, -1.0f));
        EXPECT_FLOAT_EQ(view->GetColumn(202)->Width, view->GetColumn(202)->MinimumWidth);
        EXPECT_TRUE(view->RemoveColumn(202));
        EXPECT_EQ(view->GetColumn(202), nullptr);
        EXPECT_EQ(view->GetColumnViewStyleData().SortColumn, INVALID_INDEX);
        EXPECT_EQ(view->GetColumns()[0].Identifier, 101u);
    });
}

TEST(MVCColumnView, NestedUpdateBatchesPublishContentSizeAtTheOutermostEnd)
{
    RunGUITest([](PApplication&)
    {
        Ptr<PMVCColumnViewTestView> view = ptr_new<PMVCColumnViewTestView>("batched_columns");
        view->SetUniformItemHeight(true, 24.0f);
        size_t notificationCount = 0;
        view->GetContentView()->SignalContentSizeChanged.Connect([&notificationCount](PView*) { ++notificationCount; });
        view->BeginUpdate();
        view->BeginUpdate();
        for (size_t index = 0; index < 128; ++index) {
            view->AddItem(ptr_new<PMVCColumnViewTestItem>(index));
        }
        EXPECT_EQ(notificationCount, 0u);
        view->EndUpdate();
        EXPECT_EQ(notificationCount, 0u);
        view->EndUpdate();
        EXPECT_EQ(notificationCount, 1u);
        EXPECT_EQ(view->GetItemCount(), 128u);
    });
}

TEST(MVCColumnView, MakeVisibleReachesDistantUniformRows)
{
    RunGUITest([](PApplication&)
    {
        static constexpr size_t ROW_COUNT = 1000;
        static constexpr float ROW_HEIGHT = 25.0f;
        Ptr<PMVCColumnViewTestView> view = ptr_new<PMVCColumnViewTestView>("scroll_to_columns");
        view->SetFrame(PRect(0.0f, 0.0f, 340.0f, 260.0f));
        view->InsertColumn("Value", 280.0f);
        view->SetUniformItemHeight(true, ROW_HEIGHT);
        view->BeginUpdate();
        for (size_t index = 0; index < ROW_COUNT; ++index) {
            view->AddItem(ptr_new<PMVCColumnViewTestItem>(index));
        }
        view->EndUpdate();
        view->RefreshLayout(5, true);
        view->MakeVisible(ROW_COUNT - 1);
        view->RefreshLayout(5, true);

        const float lastPosition = float(ROW_COUNT - 1) * (ROW_HEIGHT + view->GetStyleMetrics().RowSpacing);
        const PRect lastBounds = view->GetContentView()->GetBounds();
        EXPECT_LE(lastBounds.top, lastPosition);
        EXPECT_GE(lastBounds.bottom, lastPosition + ROW_HEIGHT);
        EXPECT_LT(view->GetContentView()->GetScrollOffset().y, 0.0f);

        view->MakeVisible(0);
        view->RefreshLayout(5, true);
        const PRect firstBounds = view->GetContentView()->GetBounds();
        EXPECT_LE(firstBounds.top, 0.0f);
        EXPECT_GE(firstBounds.bottom, ROW_HEIGHT);
    });
}

TEST(MVCColumnView, InsertingAndRemovingBeforeTheViewportPreservesTheAnchoredItem)
{
    RunGUITest([](PApplication&)
    {
        static constexpr float ROW_HEIGHT = 24.0f;
        Ptr<PMVCColumnViewTestView> view = ptr_new<PMVCColumnViewTestView>("anchored_columns");
        view->SetFrame(PRect::FromSize(360.0f, 240.0f));
        view->InsertColumn("Value", 280.0f);
        view->SetUniformItemHeight(true, ROW_HEIGHT);
        view->BeginUpdate();
        for (size_t index = 0; index < 100; ++index) {
            view->AddItem(ptr_new<PMVCColumnViewTestItem>(index));
        }
        view->EndUpdate();
        view->RefreshLayout(5, true);
        const float rowPitch = ROW_HEIGHT + view->GetStyleMetrics().RowSpacing;
        view->GetScrollContainer()->ScrollScrolledViewTo(PPoint(0.0f, -40.0f * rowPitch - 5.0f));
        view->RefreshLayout(5, true);
        const PPoint originalOffset = view->GetContentView()->GetScrollOffset();
        Ptr<PtrTarget> anchoredItem = view->GetItemAt(40);

        view->InsertItem(0, ptr_new<PMVCColumnViewTestItem>(100));
        view->RefreshLayout(5, true);
        EXPECT_EQ(view->GetItemAt(41), anchoredItem);
        EXPECT_FLOAT_EQ(view->GetContentView()->GetScrollOffset().y, originalOffset.y - rowPitch);
        view->RemoveItem(0);
        view->RefreshLayout(5, true);
        EXPECT_EQ(view->GetItemAt(40), anchoredItem);
        EXPECT_EQ(view->GetContentView()->GetScrollOffset(), originalOffset);
    });
}

TEST(MVCColumnView, HeaderReorderingWaitsUntilThePointerCrossesAnAdjacentColumn)
{
    RunGUITest([](PApplication& application)
    {
        Ptr<PMVCColumnViewTestView> view = ptr_new<PMVCColumnViewTestView>("reorder_columns");
        view->SetFrame(PRect::FromSize(400.0f, 240.0f));
        view->MoveTo(PApplication::GetScreenFrame().BottomRight());
        view->InsertColumn("First", 100.0f, 101);
        view->InsertColumn("Second", 100.0f, 202);
        view->InsertColumn("Third", 100.0f, 303);
        ASSERT_TRUE(application.AddView(view, PViewDockType::RootLevelView));
        PScopeExit removeView([&application, &view] { application.RemoveView(view); });
        view->RefreshLayout(5, true);
        Ptr<PView> header = view->FindChild("column_header", false);
        ASSERT_NE(header, nullptr);
        size_t sortCount = 0;
        view->SignalSortRequested.Connect([&sortCount](size_t, bool, PMVCColumnView*) { ++sortCount; });
        PPointerEvent mouse;
        mouse.PointerID = PMousePointerID;
        mouse.ToolType = PMotionToolType::Mouse;
        mouse.SupportsHover = true;
        mouse.Button = PMouseButton::Left;
        mouse.Buttons = GetPointerButtonMask(PMouseButton::Left);
        mouse.EventType = PPointerEventType::Down;
        const PPoint start(50.0f, header->GetBounds().Center().y);
        mouse.ScreenPosition = header->ConvertToScreen(start);
        view->HandlePointerEvent(mouse);
        ASSERT_TRUE(header->HasPointerCapture(mouse.PointerID));

        mouse.EventType = PPointerEventType::Move;
        mouse.ScreenPosition = header->ConvertToScreen(start + PPoint(POINTER_CAPTURE_LOCK_THRESHOLD + 1.0f, 0.0f));
        view->HandlePointerEvent(mouse);
        EXPECT_EQ(view->GetColumns()[0].Identifier, 101u);
        mouse.ScreenPosition = header->ConvertToScreen(PPoint(160.0f, start.y));
        view->HandlePointerEvent(mouse);
        EXPECT_EQ(view->GetColumns()[0].Identifier, 202u);
        EXPECT_EQ(view->GetColumns()[1].Identifier, 101u);

        mouse.EventType = PPointerEventType::Up;
        mouse.Buttons = PPointerButtonMaskNone;
        view->HandlePointerEvent(mouse);
        EXPECT_FALSE(header->HasPointerCapture(mouse.PointerID));
        EXPECT_EQ(sortCount, 0u);
    });
}

TEST(MVCColumnView, HeaderResizeIgnoresScrollOffsetChangesDuringTheDrag)
{
    RunGUITest([](PApplication& application)
    {
        Ptr<PMVCColumnViewTestView> view = ptr_new<PMVCColumnViewTestView>("resize_scrolled_columns");
        view->SetFrame(PRect::FromSize(250.0f, 240.0f));
        view->MoveTo(PApplication::GetScreenFrame().BottomRight());
        view->InsertColumn("First", 200.0f, 101);
        view->InsertColumn("Second", 200.0f, 202);
        ASSERT_TRUE(application.AddView(view, PViewDockType::RootLevelView));
        PScopeExit removeView([&application, &view] { application.RemoveView(view); });
        view->RefreshLayout(5, true);
        view->GetScrollContainer()->ScrollScrolledViewTo(PPoint(-view->GetContentSize().x, 0.0f));
        Ptr<PView> header = view->FindChild("column_header", false);
        ASSERT_NE(header, nullptr);
        const float initialOffset = header->GetScrollOffset().x;
        ASSERT_LT(initialOffset, 0.0f);
        PPointerEvent mouse;
        mouse.PointerID = PMousePointerID;
        mouse.ToolType = PMotionToolType::Mouse;
        mouse.SupportsHover = true;
        mouse.Button = PMouseButton::Left;
        mouse.Buttons = GetPointerButtonMask(PMouseButton::Left);
        mouse.EventType = PPointerEventType::Down;
        mouse.ScreenPosition = header->ConvertToScreen(PPoint(399.0f, header->GetBounds().Center().y));
        view->HandlePointerEvent(mouse);
        ASSERT_TRUE(header->HasPointerCapture(mouse.PointerID));

        mouse.EventType = PPointerEventType::Move;
        mouse.ScreenPosition.x -= 20.0f;
        view->HandlePointerEvent(mouse);
        EXPECT_FLOAT_EQ(view->GetColumn(202)->Width, 180.0f);
        EXPECT_GT(header->GetScrollOffset().x, initialOffset);
        view->HandlePointerEvent(mouse);
        EXPECT_FLOAT_EQ(view->GetColumn(202)->Width, 180.0f);

        mouse.EventType = PPointerEventType::Up;
        mouse.Buttons = PPointerButtonMaskNone;
        view->HandlePointerEvent(mouse);
        EXPECT_FALSE(header->HasPointerCapture(mouse.PointerID));
    });
}

TEST(MVCColumnView, RowSelectionIgnoresOtherButtonsAndCancelsWhenScrollingTakesCapture)
{
    RunGUITest([](PApplication& application)
    {
        Ptr<PMVCColumnViewTestView> view = ptr_new<PMVCColumnViewTestView>("row_pointer_columns");
        view->SetFrame(PRect::FromSize(360.0f, 240.0f));
        view->MoveTo(PApplication::GetScreenFrame().BottomRight());
        view->InsertColumn("Value", 280.0f);
        view->SetUniformItemHeight(true, 24.0f);
        view->BeginUpdate();
        for (size_t index = 0; index < 100; ++index) {
            view->AddItem(ptr_new<PMVCColumnViewTestItem>(index));
        }
        view->EndUpdate();
        ASSERT_TRUE(application.AddView(view, PViewDockType::RootLevelView));
        PScopeExit removeView([&application, &view] { application.RemoveView(view); });
        view->RefreshLayout(5, true);
        Ptr<PView> content = view->GetContentView();
        PPointerEvent mouse;
        mouse.PointerID = PMousePointerID;
        mouse.ToolType = PMotionToolType::Mouse;
        mouse.SupportsHover = true;
        mouse.Button = PMouseButton::Left;
        mouse.Buttons = GetPointerButtonMask(PMouseButton::Left);
        mouse.EventType = PPointerEventType::Down;
        mouse.ScreenPosition = content->ConvertToScreen(PPoint(10.0f, 12.0f));
        view->HandlePointerEvent(mouse);
        ASSERT_TRUE(content->HasPointerCapture(mouse.PointerID));
        EXPECT_EQ(view->GetHighlightedItem(), 0u);

        mouse.EventType = PPointerEventType::Up;
        mouse.Button = PMouseButton::Right;
        view->HandlePointerEvent(mouse);
        EXPECT_TRUE(view->GetSelectionSet().empty());
        EXPECT_EQ(view->GetHighlightedItem(), 0u);
        mouse.Button = PMouseButton::Left;
        mouse.Buttons = PPointerButtonMaskNone;
        view->HandlePointerEvent(mouse);
        EXPECT_TRUE(view->GetItemSelection(0));
        EXPECT_FALSE(content->HasPointerCapture(mouse.PointerID));

        mouse.EventType = PPointerEventType::Down;
        mouse.Buttons = GetPointerButtonMask(PMouseButton::Left);
        view->HandlePointerEvent(mouse);
        ASSERT_TRUE(content->HasPointerCapture(mouse.PointerID));
        mouse.EventType = PPointerEventType::Move;
        mouse.ScreenPosition.y += view->GetScrollContainer()->GetStartScrollThreshold() + 1.0f;
        view->HandlePointerEvent(mouse);
        EXPECT_TRUE(view->GetScrollContainer()->HasPointerCapture(mouse.PointerID));
        EXPECT_EQ(view->GetHighlightedItem(), INVALID_INDEX);
        mouse.EventType = PPointerEventType::Up;
        mouse.Buttons = PPointerButtonMaskNone;
        view->HandlePointerEvent(mouse);
        view->GetScrollContainer()->ReleasePointerCapture(mouse.PointerID);
        EXPECT_TRUE(view->GetItemSelection(0));
    });
}

TEST(MVCColumnView, PointerClickFollowsItemIdentityThroughContentChanges)
{
    RunGUITest([](PApplication& application)
    {
        Ptr<PMVCColumnViewTestView> view        = ptr_new<PMVCColumnViewTestView>("pointer_identity_columns");
        Ptr<PMVCColumnViewTestItem> pressedItem = ptr_new<PMVCColumnViewTestItem>(30);
        view->SetFrame(PRect::FromSize(360.0f, 240.0f));
        view->MoveTo(PApplication::GetScreenFrame().BottomRight());
        view->InsertColumn("Value", 280.0f);
        view->SetUniformItemHeight(true, 24.0f);
        view->AddItem(pressedItem);
        view->AddItem(ptr_new<PMVCColumnViewTestItem>(10));
        view->AddItem(ptr_new<PMVCColumnViewTestItem>(20));
        ASSERT_TRUE(application.AddView(view, PViewDockType::RootLevelView));
        PScopeExit removeView([&application, &view] { application.RemoveView(view); });
        view->RefreshLayout(5, true);
        Ptr<PView>                  content     = view->GetContentView();
        const float                 rowPitch    = 24.0f + view->GetStyleMetrics().RowSpacing;
        std::vector<Ptr<PtrTarget>> clickedItems;
        view->SignalItemClicked.Connect([&clickedItems](size_t index, PMVCBaseView* source) { clickedItems.push_back(source->GetItemAt(index)); });
        PPointerEvent mouse;
        mouse.PointerID = PMousePointerID;
        mouse.ToolType = PMotionToolType::Mouse;
        mouse.SupportsHover = true;
        mouse.Button = PMouseButton::Left;
        mouse.Buttons = GetPointerButtonMask(PMouseButton::Left);
        mouse.EventType = PPointerEventType::Down;
        mouse.ScreenPosition = content->ConvertToScreen(PPoint(10.0f, 12.0f));
        view->HandlePointerEvent(mouse);
        ASSERT_TRUE(content->HasPointerCapture(mouse.PointerID));

        view->AddItem(ptr_new<PMVCColumnViewTestItem>(40));
        view->RefreshLayout(5, true);
        EXPECT_TRUE(content->HasPointerCapture(mouse.PointerID));
        view->InsertItem(0, ptr_new<PMVCColumnViewTestItem>(50));
        view->RefreshLayout(5, true);
        EXPECT_TRUE(content->HasPointerCapture(mouse.PointerID));
        view->RemoveItem(4);
        view->RefreshLayout(5, true);
        EXPECT_TRUE(content->HasPointerCapture(mouse.PointerID));
        view->Sort([](const PMVCColumnViewTestItem& lhs, const PMVCColumnViewTestItem& rhs) { return lhs.GetValue() < rhs.GetValue(); });
        view->RefreshLayout(5, true);
        EXPECT_TRUE(content->HasPointerCapture(mouse.PointerID));
        ASSERT_EQ(view->GetItemAt(2), pressedItem);
        EXPECT_EQ(view->GetHighlightedItem(), 2u);
        view->SignalItemReleased.Connect([&view](size_t, PMVCBaseView*)
        {
            view->AddItem(ptr_new<PMVCColumnViewTestItem>(60));
            view->InsertItem(0, ptr_new<PMVCColumnViewTestItem>(5));
        });

        mouse.EventType = PPointerEventType::Up;
        mouse.Buttons = PPointerButtonMaskNone;
        mouse.ScreenPosition = content->ConvertToScreen(PPoint(10.0f, rowPitch * 2.0f + 12.0f));
        view->HandlePointerEvent(mouse);
        EXPECT_FALSE(content->HasPointerCapture(mouse.PointerID));
        ASSERT_EQ(clickedItems.size(), 1u);
        EXPECT_EQ(clickedItems.front(), pressedItem);
        EXPECT_TRUE(view->GetItemSelection(3));
        EXPECT_EQ(view->GetItemCount(), 6u);
    });
}

TEST(MVCColumnView, PointerReleaseDoesNotClickAnotherOrRemovedItem)
{
    RunGUITest([](PApplication& application)
    {
        Ptr<PMVCColumnViewTestView> view = ptr_new<PMVCColumnViewTestView>("pointer_release_columns");
        view->SetFrame(PRect::FromSize(360.0f, 240.0f));
        view->MoveTo(PApplication::GetScreenFrame().BottomRight());
        view->InsertColumn("Value", 280.0f);
        view->SetUniformItemHeight(true, 24.0f);
        view->AddItem(ptr_new<PMVCColumnViewTestItem>(10));
        view->AddItem(ptr_new<PMVCColumnViewTestItem>(20));
        ASSERT_TRUE(application.AddView(view, PViewDockType::RootLevelView));
        PScopeExit removeView([&application, &view] { application.RemoveView(view); });
        view->RefreshLayout(5, true);
        Ptr<PView>  content     = view->GetContentView();
        size_t      clickCount  = 0;
        view->SignalItemClicked.Connect([&clickCount](size_t, PMVCBaseView*) { ++clickCount; });
        PPointerEvent mouse;
        mouse.PointerID = PMousePointerID;
        mouse.ToolType = PMotionToolType::Mouse;
        mouse.SupportsHover = true;
        mouse.Button = PMouseButton::Left;
        mouse.Buttons = GetPointerButtonMask(PMouseButton::Left);
        mouse.EventType = PPointerEventType::Down;
        mouse.ScreenPosition = content->ConvertToScreen(PPoint(10.0f, 12.0f));
        view->HandlePointerEvent(mouse);
        ASSERT_TRUE(content->HasPointerCapture(mouse.PointerID));
        view->Sort([](const PMVCColumnViewTestItem& lhs, const PMVCColumnViewTestItem& rhs) { return lhs.GetValue() > rhs.GetValue(); });
        view->RefreshLayout(5, true);
        EXPECT_TRUE(content->HasPointerCapture(mouse.PointerID));
        mouse.EventType = PPointerEventType::Up;
        mouse.Buttons = PPointerButtonMaskNone;
        view->HandlePointerEvent(mouse);
        EXPECT_FALSE(content->HasPointerCapture(mouse.PointerID));
        EXPECT_EQ(clickCount, 0u);
        EXPECT_TRUE(view->GetSelectionSet().empty());

        for (bool clearList : {false, true})
        {
            mouse.EventType = PPointerEventType::Down;
            mouse.Buttons = GetPointerButtonMask(PMouseButton::Left);
            mouse.ScreenPosition = content->ConvertToScreen(PPoint(10.0f, 12.0f));
            view->HandlePointerEvent(mouse);
            ASSERT_TRUE(content->HasPointerCapture(mouse.PointerID));
            if (clearList) {
                view->Clear();
            } else {
                view->RemoveItem(0);
            }
            view->RefreshLayout(5, true);
            mouse.EventType = PPointerEventType::Up;
            mouse.Buttons = PPointerButtonMaskNone;
            view->HandlePointerEvent(mouse);
            EXPECT_FALSE(content->HasPointerCapture(mouse.PointerID));
            EXPECT_EQ(clickCount, 0u);
            EXPECT_TRUE(view->GetSelectionSet().empty());
        }
    });
}

TEST(MVCColumnView, CapturingRowsAndChildControlsDoNotToggleRowSelection)
{
    RunGUITest([](PApplication& application)
    {
        Ptr<PMVCColumnViewTestView> view = ptr_new<PMVCColumnViewTestView>("interactive_columns");
        view->SetFrame(PRect::FromSize(360.0f, 240.0f));
        view->MoveTo(PApplication::GetScreenFrame().BottomRight());
        view->InsertColumn("Value", 280.0f);
        view->SetUniformItemHeight(true, 32.0f);
        view->VFCreateItemWidget.Connect([](uint32_t) -> Ptr<PView>
        {
            Ptr<PButton>    row     = ptr_new<PButton>("interactive_row", "Row action");
            Ptr<PButton>    button  = ptr_new<PButton>("row_button", "Action");
            button->SetFrame(PRect::FromSize(100.0f, 32.0f));
            row->AddChild(button);
            return row;
        });
        view->AddItem(ptr_new<PMVCColumnViewTestItem>(0));
        ASSERT_TRUE(application.AddView(view, PViewDockType::RootLevelView));
        PScopeExit removeView([&application, &view] { application.RemoveView(view); });
        view->RefreshLayout(5, true);
        Ptr<PButton>    row     = view->FindChild<PButton>("interactive_row");
        Ptr<PButton>    button  = view->FindChild<PButton>("row_button");
        ASSERT_NE(row, nullptr);
        ASSERT_NE(button, nullptr);
        size_t  activationCount = 0;
        size_t  pressCount      = 0;
        size_t  releaseCount    = 0;
        row->SignalActivated.Connect([&activationCount](PPointerID, PButtonBase*) { ++activationCount; });
        button->SignalActivated.Connect([&activationCount](PPointerID, PButtonBase*) { ++activationCount; });
        view->SignalItemPressed.Connect([&pressCount](size_t, PMVCBaseView*) { ++pressCount; });
        view->SignalItemReleased.Connect([&releaseCount](size_t, PMVCBaseView*) { ++releaseCount; });
        PPointerEvent mouse;
        mouse.PointerID = PMousePointerID;
        mouse.ToolType = PMotionToolType::Mouse;
        mouse.SupportsHover = true;
        mouse.Button = PMouseButton::Left;
        for (Ptr<PButton> target : {button, row})
        {
            mouse.Buttons = GetPointerButtonMask(PMouseButton::Left);
            mouse.EventType = PPointerEventType::Down;
            mouse.ScreenPosition = target->ConvertToScreen((target == row) ? PPoint(200.0f, 16.0f) : target->GetBounds().Center());
            view->HandlePointerEvent(mouse);
            ASSERT_TRUE(target->HasPointerCapture(mouse.PointerID));
            EXPECT_EQ(view->GetHighlightedItem(), INVALID_INDEX);
            EXPECT_EQ(pressCount, 0u);
            EXPECT_EQ(releaseCount, 0u);
            view->InsertItem(0, ptr_new<PMVCColumnViewTestItem>(1));
            view->RefreshLayout(5, true);
            EXPECT_TRUE(target->HasPointerCapture(mouse.PointerID));
            view->RemoveItem(0);
            view->RefreshLayout(5, true);
            EXPECT_TRUE(target->HasPointerCapture(mouse.PointerID));
            mouse.EventType = PPointerEventType::Up;
            mouse.Buttons = PPointerButtonMaskNone;
            view->HandlePointerEvent(mouse);
            target->ReleasePointerCapture(mouse.PointerID);
            EXPECT_TRUE(view->GetSelectionSet().empty());
        }
        EXPECT_EQ(activationCount, 2u);
        EXPECT_EQ(pressCount, 0u);
        EXPECT_EQ(releaseCount, 0u);
    });
}

TEST(MVCColumnView, TouchSelectionOwnsCaptureAndEndsWhenAnotherViewTakesIt)
{
    RunGUITest([](PApplication& application)
    {
        Ptr<PMVCColumnViewTestView> view = ptr_new<PMVCColumnViewTestView>("touch_pointer_columns");
        view->SetFrame(PRect::FromSize(360.0f, 240.0f));
        view->MoveTo(PApplication::GetScreenFrame().BottomRight());
        view->InsertColumn("Value", 280.0f);
        view->SetUniformItemHeight(true, 32.0f);
        view->VFCreateItemWidget.Connect([](uint32_t) -> Ptr<PView>
        {
            Ptr<PView>  row     = ptr_new<PView>("passive_row");
            Ptr<PView>  child   = ptr_new<PView>("passive_child");
            child->SetFrame(PRect::FromSize(100.0f, 32.0f));
            row->AddChild(child);
            return row;
        });
        view->AddItem(ptr_new<PMVCColumnViewTestItem>(0));
        ASSERT_TRUE(application.AddView(view, PViewDockType::RootLevelView));
        PScopeExit removeView([&application, &view] { application.RemoveView(view); });
        view->RefreshLayout(5, true);
        Ptr<PView>  content     = view->GetContentView();
        Ptr<PView>  row         = view->FindChild("passive_row");
        Ptr<PView>  child       = view->FindChild("passive_child");
        size_t      clickCount  = 0;
        ASSERT_NE(row, nullptr);
        ASSERT_NE(child, nullptr);
        view->SignalItemClicked.Connect([&clickCount](size_t, PMVCBaseView*) { ++clickCount; });
        PPointerEvent touch;
        touch.PointerID = PFirstTouchPointerID;
        touch.ToolType = PMotionToolType::Finger;
        touch.SupportsHover = false;
        for (Ptr<PView> target : {row, child})
        {
            const size_t previousClickCount = clickCount;
            touch.EventType = PPointerEventType::Down;
            touch.ScreenPosition = target->ConvertToScreen((target == row) ? PPoint(200.0f, 16.0f) : target->GetBounds().Center());
            // Model the preemptible capture installed for non-hovering pointer targets.
            ASSERT_TRUE(target->SetPointerCapture(touch.PointerID, PPointerCaptureMode::Preemptible));
            view->HandlePointerEvent(touch);
            ASSERT_TRUE(content->HasPointerCapture(touch.PointerID));
            EXPECT_FALSE(target->HasPointerCapture(touch.PointerID));
            EXPECT_EQ(view->GetHighlightedItem(), 0u);
            touch.EventType = PPointerEventType::Up;
            view->HandlePointerEvent(touch);
            EXPECT_FALSE(content->HasPointerCapture(touch.PointerID));
            EXPECT_EQ(view->GetHighlightedItem(), INVALID_INDEX);
            EXPECT_EQ(clickCount, previousClickCount + 1);
            EXPECT_TRUE(view->GetItemSelection(0));
            view->ClearSelection();

            touch.EventType = PPointerEventType::Down;
            ASSERT_TRUE(target->SetPointerCapture(touch.PointerID, PPointerCaptureMode::Preemptible));
            view->HandlePointerEvent(touch);
            ASSERT_EQ(view->GetHighlightedItem(), 0u);
            ASSERT_TRUE(view->SetPointerCapture(touch.PointerID));
            EXPECT_FALSE(content->HasPointerCapture(touch.PointerID));
            EXPECT_EQ(view->GetHighlightedItem(), INVALID_INDEX);
            touch.EventType = PPointerEventType::Up;
            view->HandlePointerEvent(touch);
            view->ReleasePointerCapture(touch.PointerID);
            EXPECT_EQ(clickCount, previousClickCount + 1);
            EXPECT_TRUE(view->GetSelectionSet().empty());
        }
    });
}

class PMVCColumnViewRangeTestView : public PMVCColumnViewTestView
{
public:
    using PMVCColumnViewTestView::PMVCColumnViewTestView;

    void SetWidgetRange(size_t first, size_t last) { CreateWidgetsForRange(first, last); }
    bool HasItemWidget(size_t index) { return GetItemNode(index).ItemWidget != nullptr; }
    Ptr<PView> GetItemWidget(size_t index) { return GetItemNode(index).ItemWidget; }
};

class PMVCColumnViewPaintTestRow : public PMVCColumnViewItemView
{
public:
    virtual void OnPaint(const PRect& updateRect) override
    {
        m_PaintedBounds = (m_PaintCount == 0) ? updateRect : m_PaintedBounds | updateRect;
        ++m_PaintCount;
        PMVCColumnViewItemView::OnPaint(updateRect);
    }

    Ptr<const PtrTarget> GetBoundItem() const { return GetItem(); }

    size_t  GetPaintCount() const { return m_PaintCount; }
    PRect   GetPaintedBounds() const { return m_PaintedBounds; }
    void    ResetPaintCount() { m_PaintCount = 0; }

private:
    PRect   m_PaintedBounds;
    size_t  m_PaintCount = 0;
};

static void DrainMVCColumnViewPaints(PApplication& application)
{
    PObjectWaitGroup pendingMessages("column_view_paints");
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

TEST(MVCColumnView, WidgetRangeShrinksAtBothEndsWithoutLeavingChildren)
{
    RunGUITest([](PApplication&)
    {
        Ptr<PMVCColumnViewRangeTestView> view = ptr_new<PMVCColumnViewRangeTestView>("range_columns");
        view->SetUniformItemHeight(true, 24.0f);
        view->BeginUpdate();
        for (size_t index = 0; index < 32; ++index) {
            view->AddItem(ptr_new<PMVCColumnViewTestItem>(index));
        }
        view->EndUpdate();
        view->SetWidgetRange(10, 20);
        EXPECT_EQ(view->GetContentView()->GetChildList().size(), 11u);
        view->SetWidgetRange(11, 18);
        EXPECT_EQ(view->GetContentView()->GetChildList().size(), 8u);
        for (size_t index = 0; index < 32; ++index) {
            EXPECT_EQ(view->HasItemWidget(index), index >= 11 && index <= 18);
        }
        view->SetWidgetRange(8, 22);
        EXPECT_EQ(view->GetContentView()->GetChildList().size(), 15u);
        view->SetWidgetRange(0, 2);
        EXPECT_EQ(view->GetContentView()->GetChildList().size(), 3u);
        view->Clear();
        EXPECT_TRUE(view->GetContentView()->GetChildList().empty());
    });
}

TEST(MVCColumnView, LayoutUpdatesCurrentAndReusedWidgets)
{
    RunGUITest([](PApplication&)
    {
        Ptr<PMVCColumnViewRangeTestView> view = ptr_new<PMVCColumnViewRangeTestView>("widget_layout_columns");
        view->VFCreateItemWidget.Connect([]() { return ptr_new<PMVCColumnViewPaintTestRow>(); });
        view->SetFrame(PRect::FromSize(360.0f, 120.0f));
        view->InsertColumn("Value", 280.0f);
        view->SetUniformItemHeight(true, 24.0f);
        std::vector<Ptr<PView>> laidOutWidgets;
        view->VFLayoutItemWidget.Connect([&laidOutWidgets](Ptr<PView> widget, const std::vector<PColumnViewColumn>&) { laidOutWidgets.push_back(widget); });
        view->BeginUpdate();
        for (size_t index = 0; index < 100; ++index) {
            view->AddItem(ptr_new<PMVCColumnViewTestItem>(index));
        }
        view->EndUpdate();
        view->RefreshLayout(5, true);
        const PView::ChildList_t& children = view->GetContentView()->GetChildList();
        const std::vector<Ptr<PView>> originalWidgets(children.begin(), children.end());
        ASSERT_FALSE(originalWidgets.empty());

        laidOutWidgets.clear();
        view->InvalidateLayout();
        view->RefreshLayout(5, true);
        for (const Ptr<PView>& widget : originalWidgets) {
            EXPECT_NE(std::find(laidOutWidgets.begin(), laidOutWidgets.end(), widget), laidOutWidgets.end());
        }

        laidOutWidgets.clear();
        view->MakeVisible(99);
        view->RefreshLayout(5, true);
        size_t reusedWidgetCount = 0;
        for (Ptr<PView> widget : view->GetContentView()->GetChildList())
        {
            const Ptr<PMVCColumnViewPaintTestRow>   row     = ptr_static_cast<PMVCColumnViewPaintTestRow>(widget);
            const Ptr<const PMVCColumnViewTestItem> item    = ptr_static_cast<const PMVCColumnViewTestItem>(row->GetBoundItem());
            ASSERT_NE(item, nullptr);
            EXPECT_EQ(view->GetItemWidget(item->GetValue()), widget);
            EXPECT_NE(std::find(laidOutWidgets.begin(), laidOutWidgets.end(), widget), laidOutWidgets.end());
            if (std::find(originalWidgets.begin(), originalWidgets.end(), widget) != originalWidgets.end()) {
                ++reusedWidgetCount;
            }
        }
        EXPECT_GT(reusedWidgetCount, 0u);
    });
}

TEST(MVCColumnView, SortingPreservesAttachedRowsWithoutRebindingOrRecreatingServerViews)
{
    RunGUITest([](PApplication& application)
    {
        static constexpr size_t ROW_COUNT = 3;
        std::array<size_t, ROW_COUNT> refreshCounts{};
        size_t unbindCount = 0;
        Ptr<PMVCColumnViewRangeTestView> view = ptr_new<PMVCColumnViewRangeTestView>("retained_sort_columns");
        view->SetFrame(PRect::FromSize(360.0f, 240.0f));
        view->MoveTo(PApplication::GetScreenFrame().BottomRight());
        view->InsertColumn("Value", 280.0f);
        view->SetUniformItemHeight(true, 24.0f);
        view->VFUpdateItemWidget.Connect([&refreshCounts, &unbindCount](Ptr<PView>, Ptr<const PtrTarget> item, bool, bool)
        {
            if (item != nullptr) {
                ++refreshCounts[ptr_static_cast<const PMVCColumnViewTestItem>(item)->GetValue()];
            } else {
                ++unbindCount;
            }
        });
        view->BeginUpdate();
        for (size_t index = 0; index < ROW_COUNT; ++index) {
            view->AddItem(ptr_new<PMVCColumnViewTestItem>(index));
        }
        view->EndUpdate();
        ASSERT_TRUE(application.AddView(view, PViewDockType::RootLevelView));
        PScopeExit removeView([&application, &view] { application.RemoveView(view); });
        view->RefreshLayout(5, true);

        std::array<Ptr<PView>, ROW_COUNT> originalWidgets;
        std::array<handler_id, ROW_COUNT> originalHandles;
        for (size_t index = 0; index < ROW_COUNT; ++index)
        {
            originalWidgets[index] = view->GetItemWidget(index);
            ASSERT_NE(originalWidgets[index], nullptr);
            originalHandles[index] = originalWidgets[index]->GetServerHandle();
            ASSERT_NE(originalHandles[index], INVALID_HANDLE);
        }
        refreshCounts.fill(0);
        unbindCount = 0;

        view->Sort([](const PMVCColumnViewTestItem& lhs, const PMVCColumnViewTestItem& rhs) { return lhs.GetValue() > rhs.GetValue(); });
        EXPECT_EQ(unbindCount, 0u);
        for (const Ptr<PView>& widget : originalWidgets) {
            EXPECT_EQ(widget->GetParent(), view->GetContentView());
        }
        view->RefreshLayout(5, true);
        EXPECT_EQ(unbindCount, 0u);
        for (size_t index = 0; index < ROW_COUNT; ++index)
        {
            const size_t value = view->GetItemAt<PMVCColumnViewTestItem>(index)->GetValue();
            Ptr<PView> widget = view->GetItemWidget(index);
            ASSERT_NE(widget, nullptr);
            EXPECT_EQ(widget, originalWidgets[value]);
            EXPECT_EQ(widget->GetServerHandle(), originalHandles[value]);
            EXPECT_EQ(refreshCounts[value], 0u);
        }
    });
}

TEST(MVCColumnView, DISABLED_CellInvalidationRepaintsOnlyTheRequestedColumnAfterReordering)
{
    RunGUITest([](PApplication& application)
    {
        Ptr<PMVCColumnViewRangeTestView> view = ptr_new<PMVCColumnViewRangeTestView>("cell_update_columns");
        view->SetFrame(PRect::FromSize(128.0f, 96.0f));
        view->SetHasColumnHeader(false);
        view->SetUniformItemHeight(true, 24.0f);
        view->SetHitMode(PViewHitMode::IgnoreRecursive);
        view->InsertColumn("First", 40.0f, 101);
        view->InsertColumn("Second", 48.0f, 202);
        view->VFCreateItemWidget.Connect([]() { return ptr_new<PMVCColumnViewPaintTestRow>(); });
        view->VFGetCellText.Connect([](Ptr<const PtrTarget> item, size_t column)
        {
            return PString::format_string("{}:{}", ptr_static_cast<const PMVCColumnViewTestItem>(item)->GetValue(), column);
        });
        view->BeginUpdate();
        view->AddItem(ptr_new<PMVCColumnViewTestItem>(0));
        view->AddItem(ptr_new<PMVCColumnViewTestItem>(1));
        view->EndUpdate();
        ASSERT_TRUE(application.AddView(view, PViewDockType::RootLevelView));
        PScopeExit removeView([&application, &view] { application.RemoveView(view); });
        ASSERT_NO_FATAL_FAILURE(DrainMVCColumnViewPaints(application));

        const Ptr<PMVCColumnViewPaintTestRow>   first   = ptr_static_cast<PMVCColumnViewPaintTestRow>(view->GetItemWidget(0));
        const Ptr<PMVCColumnViewPaintTestRow>   second  = ptr_static_cast<PMVCColumnViewPaintTestRow>(view->GetItemWidget(1));
        ASSERT_NE(first, nullptr);
        ASSERT_NE(second, nullptr);
        ASSERT_GT(first->GetPaintCount(), 0u);
        ASSERT_GT(second->GetPaintCount(), 0u);
        first->ResetPaintCount();
        second->ResetPaintCount();

        view->Sort([](const PMVCColumnViewTestItem& lhs, const PMVCColumnViewTestItem& rhs) { return lhs.GetValue() < rhs.GetValue(); });
        ASSERT_NO_FATAL_FAILURE(DrainMVCColumnViewPaints(application));
        EXPECT_EQ(first->GetPaintCount(), 0u);
        EXPECT_EQ(second->GetPaintCount(), 0u);

        view->InvalidateCell(0, 202);
        ASSERT_NO_FATAL_FAILURE(DrainMVCColumnViewPaints(application));
        ASSERT_GT(first->GetPaintCount(), 0u);
        EXPECT_EQ(first->GetPaintedBounds(), PRect(40.0f, 0.0f, 88.0f, 24.0f));
        EXPECT_EQ(second->GetPaintCount(), 0u);

        ASSERT_TRUE(view->MoveColumn(202, 0));
        ASSERT_NO_FATAL_FAILURE(DrainMVCColumnViewPaints(application));
        first->ResetPaintCount();
        second->ResetPaintCount();
        view->InvalidateCell(1, 202);
        ASSERT_NO_FATAL_FAILURE(DrainMVCColumnViewPaints(application));
        EXPECT_EQ(first->GetPaintCount(), 0u);
        ASSERT_GT(second->GetPaintCount(), 0u);
        EXPECT_EQ(second->GetPaintedBounds(), PRect(0.0f, 0.0f, 48.0f, 24.0f));
    });
}

TEST(MVCColumnView, SortingScatteredVisibleItemsFillsEveryVisibleRow)
{
    RunGUITest([](PApplication&)
    {
        static constexpr std::array<size_t, 12> VALUES = {0, 2, 4, 6, 8, 10, 1, 3, 5, 7, 9, 11};
        static constexpr float ROW_HEIGHT = 24.0f;
        Ptr<PMVCColumnViewRangeTestView> view = ptr_new<PMVCColumnViewRangeTestView>("scattered_sort_columns");
        view->SetFrame(PRect::FromSize(360.0f, 120.0f));
        view->SetHasColumnHeader(false);
        view->InsertColumn("Value", 280.0f);
        view->SetUniformItemHeight(true, ROW_HEIGHT);
        view->BeginUpdate();
        for (size_t value : VALUES) {
            view->AddItem(ptr_new<PMVCColumnViewTestItem>(value));
        }
        view->EndUpdate();
        view->RefreshLayout(5, true);
        view->SetWidgetRange(0, 5);
        Ptr<PView> originalFirstWidget = view->GetItemWidget(0);
        Ptr<PView> originalSecondWidget = view->GetItemWidget(1);
        Ptr<PView> originalThirdWidget = view->GetItemWidget(2);
        ASSERT_NE(originalFirstWidget, nullptr);
        ASSERT_NE(originalSecondWidget, nullptr);
        ASSERT_NE(originalThirdWidget, nullptr);

        view->Sort([](const PMVCColumnViewTestItem& lhs, const PMVCColumnViewTestItem& rhs) { return lhs.GetValue() < rhs.GetValue(); });
        view->RefreshLayout(5, true);
        const PRect bounds = view->GetContentView()->GetBounds();
        const float rowPitch = ROW_HEIGHT + view->GetStyleMetrics().RowSpacing;
        ASSERT_GT(bounds.bottom, 4.0f * rowPitch);
        EXPECT_EQ(view->GetItemWidget(0), originalFirstWidget);
        EXPECT_EQ(view->GetItemWidget(2), originalSecondWidget);
        EXPECT_EQ(view->GetItemWidget(4), originalThirdWidget);
        size_t expectedWidgetCount = 0;
        for (size_t index = 0; index < VALUES.size(); ++index)
        {
            const float rowTop = float(index) * rowPitch;
            const bool visible = rowTop <= bounds.bottom && rowTop + ROW_HEIGHT > bounds.top;
            EXPECT_EQ(view->HasItemWidget(index), visible);
            if (visible)
            {
                ++expectedWidgetCount;
                Ptr<PView> widget = view->GetItemWidget(index);
                ASSERT_NE(widget, nullptr);
                EXPECT_EQ(widget->GetParent(), view->GetContentView());
                EXPECT_FLOAT_EQ(widget->GetFrame().top, rowTop);
            }
        }
        EXPECT_EQ(view->GetContentView()->GetChildList().size(), expectedWidgetCount);
    });
}

TEST(MVCColumnView, SortingPreservesViewportOffsetWhileHoveringTheScrollBar)
{
    RunGUITest([](PApplication& application)
    {
        Ptr<PMVCColumnViewTestView> view = ptr_new<PMVCColumnViewTestView>("stable_sort_offset_columns");
        view->SetFrame(PRect::FromSize(360.0f, 240.0f));
        view->MoveTo(PApplication::GetScreenFrame().BottomRight());
        view->InsertColumn("Value", 800.0f);
        view->SetUniformItemHeight(true, 24.0f);
        view->BeginUpdate();
        for (size_t index = 0; index < 100; ++index) {
            view->AddItem(ptr_new<PMVCColumnViewTestItem>(index));
        }
        view->EndUpdate();
        ASSERT_TRUE(application.AddView(view, PViewDockType::RootLevelView));
        PScopeExit removeView([&application, &view] { application.RemoveView(view); });
        view->RefreshLayout(5, true);
        view->GetScrollContainer()->ScrollScrolledViewTo(PPoint(-120.0f, -400.0f));
        view->RefreshLayout(5, true);
        const PPoint originalOffset = view->GetContentView()->GetScrollOffset();
        ASSERT_EQ(originalOffset, PPoint(-120.0f, -400.0f));

        view->Sort([](const PMVCColumnViewTestItem& lhs, const PMVCColumnViewTestItem& rhs) { return lhs.GetValue() > rhs.GetValue(); });
        view->RefreshLayout(5, true);
        EXPECT_EQ(view->GetContentView()->GetScrollOffset(), originalOffset);

        Ptr<PScrollBar> scrollBar = view->GetScrollContainer()->FindChild<PScrollBar>("vertical_scroll", false);
        ASSERT_NE(scrollBar, nullptr);
        const PViewRendererScrollBar* renderer = scrollBar->GetRenderer();
        ASSERT_NE(renderer, nullptr);
        const PPoint knob = renderer->GetValuePosition(*scrollBar, scrollBar->GetScrollBarStyleData().Value, scrollBar->GetRendererContext());
        PPointerEvent mouse;
        mouse.PointerID = PMousePointerID;
        mouse.EventType = PPointerEventType::Move;
        mouse.SupportsHover = true;
        mouse.ScreenPosition = scrollBar->ConvertToScreen(knob);
        view->HandlePointerEvent(mouse);
        ASSERT_EQ(scrollBar->GetScrollBarStyleData().HoveredPart, PScrollBarPart::Knob);

        for (size_t iteration = 0; iteration < 4; ++iteration)
        {
            const bool ascending = iteration % 2 == 0;
            view->BeginUpdate();
            view->Sort([ascending](const PMVCColumnViewTestItem& lhs, const PMVCColumnViewTestItem& rhs)
            {
                return ascending ? lhs.GetValue() < rhs.GetValue() : lhs.GetValue() > rhs.GetValue();
            });
            view->EndUpdate();
            view->RefreshLayout(5, true);
            view->HandlePointerEvent(mouse);
            EXPECT_EQ(view->GetContentView()->GetScrollOffset(), originalOffset);
            EXPECT_FLOAT_EQ(scrollBar->GetValue(), -originalOffset.y);
            EXPECT_EQ(scrollBar->GetScrollBarStyleData().HoveredPart, PScrollBarPart::Knob);
        }
    });
}

TEST(MVCColumnView, ScrollBarKnobDragsSynchronizeContentAndHeaderBeforeRelease)
{
    RunGUITest([](PApplication& application)
    {
        Ptr<PMVCColumnViewTestView> view = ptr_new<PMVCColumnViewTestView>("drag_scroll_columns");
        view->SetFrame(PRect::FromSize(360.0f, 240.0f));
        view->MoveTo(PApplication::GetScreenFrame().BottomRight());
        view->InsertColumn("Value", 800.0f);
        view->SetUniformItemHeight(true, 24.0f);
        view->BeginUpdate();
        for (size_t index = 0; index < 100; ++index) {
            view->AddItem(ptr_new<PMVCColumnViewTestItem>(index));
        }
        view->EndUpdate();
        ASSERT_TRUE(application.AddView(view, PViewDockType::RootLevelView));
        PScopeExit removeView([&application, &view] { application.RemoveView(view); });
        view->RefreshLayout(5, true);
        Ptr<PScrollBar> horizontal  = view->GetScrollContainer()->FindChild<PScrollBar>("horizontal_scroll", false);
        Ptr<PScrollBar> vertical    = view->GetScrollContainer()->FindChild<PScrollBar>("vertical_scroll", false);
        Ptr<PView>      header      = view->FindChild("column_header", false);
        ASSERT_NE(horizontal, nullptr);
        ASSERT_NE(vertical, nullptr);
        ASSERT_NE(header, nullptr);
        EXPECT_EQ(horizontal->GetParent(), view->GetScrollContainer());
        EXPECT_EQ(vertical->GetParent(), view->GetScrollContainer());
        EXPECT_EQ(horizontal->GetScrollTarget(), view->GetContentView());
        EXPECT_EQ(vertical->GetScrollTarget(), view->GetContentView());
        EXPECT_FLOAT_EQ(header->Width(), view->GetContentView()->Width());
        EXPECT_FLOAT_EQ(header->GetFrame().right, view->GetScrollContainer()->GetFrame().left + view->GetContentView()->GetFrame().right);

        for (Ptr<PScrollBar> scrollBar : {horizontal, vertical})
        {
            view->GetScrollContainer()->ScrollScrolledViewTo(PPoint());
            view->RefreshLayout(5, true);
            const PViewRendererScrollBar* renderer = scrollBar->GetRenderer();
            ASSERT_NE(renderer, nullptr);
            const PPoint start = renderer->GetValuePosition(*scrollBar, 0.0f, scrollBar->GetRendererContext());
            const PPoint destination = renderer->GetValuePosition(*scrollBar, 0.5f, scrollBar->GetRendererContext());
            PPointerEvent mouse;
            mouse.PointerID = PMousePointerID;
            mouse.ToolType = PMotionToolType::Mouse;
            mouse.SupportsHover = true;
            mouse.Button = PMouseButton::Left;
            mouse.Buttons = GetPointerButtonMask(PMouseButton::Left);
            mouse.EventType = PPointerEventType::Down;
            mouse.ScreenPosition = scrollBar->ConvertToScreen(start);
            view->HandlePointerEvent(mouse);
            ASSERT_TRUE(scrollBar->HasPointerCapture(mouse.PointerID));
            ASSERT_EQ(scrollBar->GetScrollBarStyleData().PressedPart, PScrollBarPart::Knob);

            mouse.EventType = PPointerEventType::Move;
            mouse.ScreenPosition = scrollBar->ConvertToScreen(destination);
            view->HandlePointerEvent(mouse);
            const PPoint draggedOffset = view->GetContentView()->GetScrollOffset();
            if (scrollBar == horizontal)
            {
                EXPECT_LT(draggedOffset.x, 0.0f);
                EXPECT_FLOAT_EQ(draggedOffset.y, 0.0f);
            }
            else
            {
                EXPECT_LT(draggedOffset.y, 0.0f);
                EXPECT_FLOAT_EQ(draggedOffset.x, 0.0f);
            }
            EXPECT_FLOAT_EQ(horizontal->GetValue(), -draggedOffset.x);
            EXPECT_FLOAT_EQ(vertical->GetValue(), -draggedOffset.y);
            EXPECT_FLOAT_EQ(header->GetScrollOffset().x, draggedOffset.x);
            view->RefreshLayout(5, true);
            EXPECT_TRUE(scrollBar->HasPointerCapture(mouse.PointerID));
            EXPECT_EQ(view->GetContentView()->GetScrollOffset(), draggedOffset);

            mouse.EventType = PPointerEventType::Up;
            mouse.Buttons = PPointerButtonMaskNone;
            view->HandlePointerEvent(mouse);
            EXPECT_FALSE(scrollBar->HasPointerCapture(mouse.PointerID));
            EXPECT_EQ(view->GetContentView()->GetScrollOffset(), draggedOffset);
        }
    });
}
