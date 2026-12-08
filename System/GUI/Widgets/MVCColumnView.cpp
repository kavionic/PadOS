// This file is part of PadOS.
//
// Copyright (c) 2026 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////

#include <algorithm>
#include <cmath>

#include <GUI/ViewFactoryContext.h>
#include <GUI/Widgets/MVCColumnView.h>
#include <GUI/Widgets/MVCColumnViewItemView.h>
#include <GUI/Widgets/ScrollView.h>
#include <Math/Misc.h>
#include <System/ExceptionHandling.h>

#include "MVCColumnViewHeaderView.h"

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PMVCColumnView::PMVCColumnView(const PString& name, PMVCBaseViewFlags flags) : PMVCBaseView(name, flags), PViewStyleColumnView(this)
{
    Initialize();
    InitializeRenderer();
    SetContentBackground(GetBackgroundBrush());
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PMVCColumnView::PMVCColumnView(PViewFactoryContext& context, const pugi::xml_node& xmlData)
    : PMVCBaseView(context, xmlData), PViewStyleColumnView(this)
{
    Initialize();
    m_StyleData.ShowHeader = context.GetAttribute<bool>(xmlData, "show_header", true);
    m_ColumnReorderingEnabled = context.GetAttribute<bool>(xmlData, "reorder_columns", true);
    m_StyleData.ShowColumnSeparators = context.GetAttribute<bool>(xmlData, "column_separators", true);
    for (pugi::xml_node column : xmlData.children("_Column"))
    {
        const size_t identifier = InsertColumn(
            context.GetAttribute<PString>(column, "title", PString::zero),
            context.GetAttribute<float>(column, "width", 100.0f),
            context.GetAttribute<uint32_t>(column, "id", UINT32_MAX));
        SetColumnHeightDependsOnWidth(identifier, context.GetAttribute<bool>(column, "height_depends_on_width", false));
    }
    SetUniformItemHeight(context.GetAttribute<bool>(xmlData, "uniform_height", false), context.GetAttribute<float>(xmlData, "row_height", 0.0f));
    SetEstimatedItemHeight(context.GetAttribute<float>(xmlData, "estimated_row_height", 24.0f));
    InitializeRenderer();
    SetContentBackground(GetBackgroundBrush());
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PMVCColumnView::~PMVCColumnView()
{
    m_HeaderView->CancelInteraction();
    RemoveAllWidgets();
    ReleaseRenderer();
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PColumnViewStyleMetrics PMVCColumnView::GetStyleMetrics() const
{
    const PViewRendererColumnView* renderer = GetRenderer();
    return (renderer != nullptr) ? renderer->GetMetrics(*this, GetRendererContext()) : PColumnViewStyleMetrics();
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

size_t PMVCColumnView::InsertColumn(const PString& title, float width, size_t identifier, size_t index)
{
    if (!PMath::is_finite(width) || width <= 0.0f) {
        return INVALID_INDEX;
    }
    if (identifier == INVALID_INDEX)
    {
        while (GetColumn(m_NextColumnIdentifier) != nullptr) {
            ++m_NextColumnIdentifier;
        }
        identifier = m_NextColumnIdentifier++;
    }
    if (GetColumn(identifier) != nullptr) {
        return INVALID_INDEX;
    }
    PColumnViewColumn column;
    
    column.Identifier   = identifier;
    column.Title        = title;
    column.Width        = std::max(column.MinimumWidth, width);
    index               = std::min(index, m_StyleData.Columns.size());

    m_StyleData.Columns.insert(m_StyleData.Columns.begin() + index, std::move(column));
    
    ColumnsChanged(true);

    return identifier;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

bool PMVCColumnView::RemoveColumn(size_t identifier)
{
    const size_t index = FindColumn(identifier);
    if (index == INVALID_INDEX) {
        return false;
    }
    m_HeaderView->CancelInteraction();
    m_StyleData.Columns.erase(m_StyleData.Columns.begin() + index);
    if (m_StyleData.SortColumn == identifier) {
        m_StyleData.SortColumn = INVALID_INDEX;
    }
    ColumnsChanged(true);
    SignalColumnChanged(identifier, this);
    return true;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

const PColumnViewColumn* PMVCColumnView::GetColumn(size_t identifier) const
{
    const size_t index = FindColumn(identifier);
    return (index != INVALID_INDEX) ? &m_StyleData.Columns[index] : nullptr;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

bool PMVCColumnView::SetColumnWidth(size_t identifier, float width)
{
    const size_t index = FindColumn(identifier);
    if (index == INVALID_INDEX || !PMath::is_finite(width)) {
        return false;
    }
    width = std::max(m_StyleData.Columns[index].MinimumWidth, width);
    if (m_StyleData.Columns[index].Width != width)
    {
        m_StyleData.Columns[index].Width = width;
        ColumnsChanged(m_StyleData.Columns[index].HeightDependsOnWidth);
        SignalColumnChanged(identifier, this);
    }
    return true;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

bool PMVCColumnView::SetColumnHeightDependsOnWidth(size_t identifier, bool dependsOnWidth)
{
    const size_t index = FindColumn(identifier);
    if (index == INVALID_INDEX) {
        return false;
    }
    m_StyleData.Columns[index].HeightDependsOnWidth = dependsOnWidth;
    return true;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

bool PMVCColumnView::SetColumnTitle(size_t identifier, const PString& title)
{
    const size_t index = FindColumn(identifier);
    if (index == INVALID_INDEX) {
        return false;
    }
    m_StyleData.Columns[index].Title = title;
    m_HeaderView->Invalidate();
    return true;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

bool PMVCColumnView::SetColumnAlignment(size_t identifier, PAlignment alignment)
{
    const size_t index = FindColumn(identifier);
    if (index == INVALID_INDEX) {
        return false;
    }
    m_StyleData.Columns[index].Alignment = alignment;
    ColumnsChanged(false);
    return true;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

bool PMVCColumnView::MoveColumn(size_t identifier, size_t index)
{
    const size_t previousIndex = FindColumn(identifier);
    if (previousIndex == INVALID_INDEX) {
        return false;
    }
    index = std::min(index, m_StyleData.Columns.size() - 1);
    if (index != previousIndex)
    {
        if (index < previousIndex) {
            std::rotate(m_StyleData.Columns.begin() + index, m_StyleData.Columns.begin() + previousIndex, m_StyleData.Columns.begin() + previousIndex + 1);
        } else {
            std::rotate(m_StyleData.Columns.begin() + previousIndex, m_StyleData.Columns.begin() + previousIndex + 1, m_StyleData.Columns.begin() + index + 1);
        }
        ColumnsChanged(false);
        SignalColumnChanged(identifier, this);
    }
    return true;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

size_t PMVCColumnView::GetColumnAtPosition(float position) const
{
    if (position < 0.0f || !PMath::is_finite(position)) {
        return INVALID_INDEX;
    }
    float edge = 0.0f;
    for (const PColumnViewColumn& column : m_StyleData.Columns)
    {
        edge += column.Width;
        if (position < edge) {
            return column.Identifier;
        }
    }
    return INVALID_INDEX;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PRect PMVCColumnView::GetColumnFrame(size_t identifier) const
{
    float position = 0.0f;
    for (const PColumnViewColumn& column : m_StyleData.Columns)
    {
        if (column.Identifier == identifier) {
            return PRect(position, 0.0f, position + column.Width, m_ContentView->Height());
        }
        position += column.Width;
    }
    return PRect();
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PMVCColumnView::SetHasColumnHeader(bool enabled)
{
    if (m_StyleData.ShowHeader != enabled)
    {
        m_StyleData.ShowHeader = enabled;
        m_HeaderView->CancelInteraction();
        InvalidateLayout();
        Invalidate();
        PreferredSizeChanged();
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PMVCColumnView::RequestSort(size_t identifier)
{
    if (GetColumn(identifier) != nullptr)
    {
        const bool ascending = (identifier == m_StyleData.SortColumn) ? !m_StyleData.SortAscending : true;
        SetSortColumn(identifier, ascending);
        SignalSortRequested(identifier, ascending, this);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PMVCColumnView::SetSortColumn(size_t identifier, bool ascending)
{
    if (identifier == INVALID_INDEX || GetColumn(identifier) != nullptr)
    {
        m_StyleData.SortColumn = identifier;
        m_StyleData.SortAscending = ascending;
        m_HeaderView->Invalidate();
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PMVCColumnView::BeginUpdate()
{
    if (m_UpdateDepth++ == 0) {
        m_ChangeAnchor = CaptureAnchor();
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PMVCColumnView::EndUpdate()
{
    if (m_UpdateDepth != 0 && --m_UpdateDepth == 0)
    {
        PublishLayoutChange(m_ChangeAnchor);
        m_ChangeAnchor = Anchor();
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PMVCColumnView::AddItem(Ptr<PtrTarget> item)
{
    InsertItem(m_Items.size(), item);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PMVCColumnView::InsertItem(size_t index, Ptr<PtrTarget> item)
{
    const uint32_t widgetClass = VFGetItemWidgetClassID.Empty() ? 0 : VFGetItemWidgetClassID(item);
    index = std::min(index, m_Items.size());
    const Anchor anchor = (m_UpdateDepth == 0) ? CaptureAnchor() : Anchor();
    const bool append = index == m_Items.size();
    m_RowLayout.InsertItem(index);
    PScopeFail rollback([this, index] { m_RowLayout.RemoveItem(index); });
    m_Items.emplace(m_Items.begin() + index, item, nullptr, widgetClass, false);
    rollback.release();
    if (!append)
    {
        if (m_FirstVisibleItem != INVALID_INDEX)
        {
            if (index <= size_t(m_FirstVisibleItem)) {
                ++m_FirstVisibleItem;
            }
            if (index <= size_t(m_LastVisibleItem)) {
                ++m_LastVisibleItem;
            }
        }
        RebuildItemState();
    }
    if (index == 0 && m_UniformHeightEnabled && m_ExplicitUniformHeight == 0.0f) {
        m_RowLayout.SetUniformHeight(0.0f);
    }
    PublishLayoutChange(anchor);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

Ptr<PtrTarget> PMVCColumnView::RemoveItem(size_t index)
{
    if (index >= m_Items.size()) {
        return nullptr;
    }
    const Anchor    anchor  = CaptureAnchor();
    Ptr<PtrTarget>  result  = m_Items[index].ItemData;
    ClearItemInteraction(index);
    RemoveItemWidget(index);
    m_Items.erase(m_Items.begin() + index);
    m_RowLayout.RemoveItem(index);
    if (m_FirstVisibleItem != INVALID_INDEX && index <= size_t(m_LastVisibleItem))
    {
        --m_LastVisibleItem;
        if (index < size_t(m_FirstVisibleItem)) {
            --m_FirstVisibleItem;
        }
        if (m_LastVisibleItem < m_FirstVisibleItem)
        {
            m_FirstVisibleItem = INVALID_INDEX;
            m_LastVisibleItem = INVALID_INDEX;
        }
    }
    RebuildItemState();
    if (index == 0 && m_UniformHeightEnabled && m_ExplicitUniformHeight == 0.0f) {
        m_RowLayout.SetUniformHeight(0.0f);
    }
    PublishLayoutChange(anchor);
    return result;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PMVCColumnView::InvalidateItem(size_t index, bool heightChanged)
{
    if (index < m_Items.size())
    {
        const Anchor anchor = CaptureAnchor();
        if (heightChanged)
        {
            m_RowLayout.InvalidateItem(index);
            if (m_UniformHeightEnabled && m_ExplicitUniformHeight == 0.0f) {
                m_RowLayout.SetUniformHeight(0.0f);
            }
        }
        PMVCBaseViewItemNode& item = m_Items[index];
        if (item.ItemWidget != nullptr && !VFUpdateItemWidget.Empty()) {
            VFUpdateItemWidget(item.ItemWidget, item.ItemData, item.IsSelected, index == GetHighlightedItem());
        }
        PublishLayoutChange(anchor);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PMVCColumnView::InvalidateCell(size_t index, size_t column)
{
    if (index < m_Items.size())
    {
        const Ptr<PView>& widget = m_Items[index].ItemWidget;
        if (widget != nullptr)
        {
            PRect frame = GetColumnFrame(column);
            frame.bottom = widget->Height();
            if (frame.IsValid()) {
                widget->Invalidate(frame);
            }
        }
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PMVCColumnView::Clear()
{
    EndItemPointerInteraction();
    RemoveAllWidgets();
    m_Items.clear();
    m_RowLayout.Clear();
    RebuildItemState();
    if (m_UniformHeightEnabled) {
        m_RowLayout.SetUniformHeight(m_ExplicitUniformHeight);
    }
    PublishLayoutChange(Anchor());
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

size_t PMVCColumnView::GetItemIndexAtPosition(const PPoint& position) const
{
    if (position.x < 0.0f || position.x >= std::max(GetColumnsWidth(), m_ContentView->Width())) {
        return INVALID_INDEX;
    }
    const size_t index = m_RowLayout.GetItemIndexAtPosition(position.y);
    if (index != INVALID_INDEX && position.y < m_RowLayout.GetItemPosition(index) + m_RowLayout.GetItemHeight(index)) {
        return index;
    }
    return INVALID_INDEX;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PMVCColumnView::MakeVisible(size_t index, bool center)
{
    if (index >= m_Items.size()) {
        return;
    }
    const Anchor anchor = CaptureAnchor();
    if (!m_RowLayout.IsItemMeasured(index))
    {
        const float height = MeasureItemHeight(m_UniformHeightEnabled ? 0 : index);
        if (m_UniformHeightEnabled) {
            m_RowLayout.SetUniformHeight(height);
        } else {
            m_RowLayout.SetItemHeight(index, height);
        }
        RestoreAnchor(anchor);
    }
    const PRect bounds = m_ContentView->GetBounds();
    const float top = m_RowLayout.GetItemPosition(index);
    const float bottom = top + m_RowLayout.GetItemHeight(index);
    PPoint offset = m_ContentView->GetScrollOffset();
    if (center) {
        offset.y = (bounds.Height() - bottom - top) * 0.5f;
    } else if (top < bounds.top) {
        offset.y = -top;
    } else if (bottom > bounds.bottom) {
        offset.y = bounds.Height() - bottom;
    }
    GetScrollView()->ApplyLayoutOffset(PPoint());
    GetScrollView()->ScrollScrolledViewTo(offset);
    InvalidateLayout();
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PMVCColumnView::SetUniformItemHeight(bool enabled, float height)
{
    if (!PMath::is_finite(height) || height < 0.0f) {
        return;
    }
    const Anchor anchor = CaptureAnchor();
    m_UniformHeightEnabled = enabled;
    m_ExplicitUniformHeight = height;
    m_RowLayout.SetUniformHeight(enabled ? height : 0.0f);
    PublishLayoutChange(anchor);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PMVCColumnView::SetEstimatedItemHeight(float height)
{
    const Anchor anchor = CaptureAnchor();
    m_RowLayout.SetEstimatedHeight(height);
    PublishLayoutChange(anchor);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PMVCColumnView::InvalidateItemHeights()
{
    const Anchor anchor = CaptureAnchor();
    m_RowLayout.InvalidateAllHeights();
    if (m_UniformHeightEnabled) {
        m_RowLayout.SetUniformHeight(m_ExplicitUniformHeight);
    }
    PublishLayoutChange(anchor);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PMVCColumnView::OnStyleChanged()
{
    PMVCBaseView::OnStyleChanged();
    if (m_HeaderView != nullptr)
    {
        m_HeaderView->CancelInteraction();
        SetContentBackground(GetBackgroundBrush());
        InvalidateItemHeights();
        PreferredSizeChanged();
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PMVCColumnView::OnFontChanged(Ptr<const PFont> font)
{
    PMVCBaseView::OnFontChanged(font);
    if (m_HeaderView != nullptr)
    {
        m_HeaderView->SetFont(font);
        InvalidateItemHeights();
        PreferredSizeChanged();
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PMVCColumnView::OnEnableStatusChanged(bool isEnabled)
{
    m_StyleData.IsEnabled = isEnabled;
    if (!isEnabled) {
        EndItemPointerInteraction();
    }
    m_HeaderView->CancelInteraction();
    GetScrollView()->SetScrollBarsEnabled(isEnabled);
    SetHighlightedItem(INVALID_INDEX);
    Invalidate(true);
    PMVCBaseView::OnEnableStatusChanged(isEnabled);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PMVCColumnView::OnFrameSized(const PPoint& delta)
{
    InvalidateLayout();
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PMVCColumnView::OnLayoutChanged()
{
    if (m_IsUpdatingLayout || m_UpdateDepth != 0) {
        return;
    }
    m_IsUpdatingLayout = true;
    PScopeExit finish([this] { m_IsUpdatingLayout = false; });
    PControl::OnLayoutChanged();
    const Anchor anchor = CaptureAnchor();
    m_RowLayout.SetItemSpacing(GetStyleMetrics().RowSpacing);
    LayoutChildren();
    RestoreAnchor(anchor);
    MeasureVisibleItems();
    LayoutChildren();
    UpdateWidgets();
    LayoutItemWidgets();
    m_HeaderView->ScrollTo(m_ContentView->GetScrollOffset().x, 0.0f);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PPoint PMVCColumnView::CalculateContentSize() const
{
    return PPoint(GetColumnsWidth(), m_RowLayout.GetContentHeight());
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PMVCColumnView::CalculatePreferredSize(PPoint* minSize, PPoint* maxSize, bool includeWidth, bool includeHeight)
{
    const PViewRendererColumnView* renderer = GetRenderer();
    if (renderer != nullptr) {
        renderer->GetPreferredSize(*this, minSize, maxSize, GetRendererContext());
    } else {
        PMVCBaseView::CalculatePreferredSize(minSize, maxSize, includeWidth, includeHeight);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PMVCColumnView::OnPaint(const PRect& updateRect)
{
    const PViewRendererColumnView* renderer = GetRenderer();
    if (renderer != nullptr) {
        renderer->Paint(*this, GetBounds(), updateRect, GetRendererContext());
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PMVCColumnView::OnContentViewFrameSized(const PPoint& delta)
{
    if (delta.x != 0.0f && m_HeaderView != nullptr) {
        ColumnsChanged(false);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PMVCColumnView::UpdateWidgets()
{
    const PRect bounds = m_ContentView->GetBounds();
    if (m_Items.empty() || bounds.Height() <= 0.0f)
    {
        RemoveAllWidgets();
        return;
    }
    const float firstPosition = std::clamp(bounds.top, 0.0f, std::max(0.0f, m_RowLayout.GetContentHeight() - 1.0f));
    const size_t first = m_RowLayout.GetItemIndexAtPosition(firstPosition);
    if (first == INVALID_INDEX)
    {
        RemoveAllWidgets();
        return;
    }
    size_t last = m_RowLayout.GetItemIndexAtPosition(std::max(0.0f, bounds.bottom));
    if (last == INVALID_INDEX) {
        last = m_Items.size() - 1;
    }
    last = std::max(first, last);
    CreateWidgetsForRange(first, last);
    // Retained widgets may be scattered within the visible range.
    for (size_t index = first; index <= last; ++index)
    {
        if (m_Items[index].ItemWidget == nullptr) {
            AddItemWidget(index);
        }
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PMVCColumnView::OnItemsReordered()
{
    m_FirstVisibleItem = INVALID_INDEX;
    m_LastVisibleItem = INVALID_INDEX;
    for (size_t index = 0; index < m_Items.size(); ++index)
    {
        if (m_Items[index].ItemWidget != nullptr)
        {
            if (m_FirstVisibleItem == INVALID_INDEX) {
                m_FirstVisibleItem = index;
            }
            m_LastVisibleItem = index;
        }
    }
    m_RowLayout.Clear();
    for (size_t index = 0; index < m_Items.size(); ++index) {
        m_RowLayout.InsertItem(index);
    }
    RebuildItemState();
    PublishLayoutChange(m_ChangeAnchor);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PMVCColumnView::Initialize()
{
    SetLayoutNode(nullptr);
    m_StyleData.IsEnabled = IsEnabled();
    m_ContentView->MergeFlags(PViewFlag::ClearBackground);
    m_HeaderView = ptr_new<PMVCColumnViewHeaderView>(*this, m_StyleData);
    if (m_HeaderView->GetFont() != GetFont()) {
        m_HeaderView->SetFont(GetFont());
    }
    AddChild(m_HeaderView);
    GetScrollView()->SetScrollBarsEnabled(IsEnabled());
    GetScrollView()->SetScrollBarMode(POrientation::Horizontal, PScrollBarMode::Auto);
    GetScrollView()->SetScrollBarMode(POrientation::Vertical, PScrollBarMode::Auto);
    m_ContentView->SignalViewScrolled.Connect(this, &PMVCColumnView::SlotContentScrolled);
    VFCreateItemWidget.Connect(this, &PMVCColumnView::CreateDefaultItemWidget);
    VFUpdateItemWidget.Connect(this, &PMVCColumnView::UpdateDefaultItemWidget);
    VFUpdateItemWidgetSelection.Connect(this, &PMVCColumnView::UpdateDefaultItemSelection);
    m_RowLayout.SetEstimatedHeight(24.0f);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

size_t PMVCColumnView::FindColumn(size_t identifier) const
{
    for (size_t index = 0; index < m_StyleData.Columns.size(); ++index)
    {
        if (m_StyleData.Columns[index].Identifier == identifier) {
            return index;
        }
    }
    return INVALID_INDEX;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

float PMVCColumnView::GetColumnsWidth() const
{
    float width = 0.0f;
    for (const PColumnViewColumn& column : m_StyleData.Columns) {
        width += column.Width;
    }
    return width;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PMVCColumnView::ColumnsChanged(bool heightsChanged)
{
    const Anchor anchor = CaptureAnchor();
    if (heightsChanged)
    {
        m_RowLayout.InvalidateAllHeights();
        if (m_UniformHeightEnabled) {
            m_RowLayout.SetUniformHeight(m_ExplicitUniformHeight);
        }
    }
    m_HeaderView->Invalidate();
    m_ContentView->Invalidate(true);
    PublishLayoutChange(anchor);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PMVCColumnView::Anchor PMVCColumnView::CaptureAnchor() const
{
    Anchor anchor;
    if (!m_Items.empty())
    {
        const float position = std::clamp(-m_ContentView->GetScrollOffset().y, 0.0f, std::max(0.0f, m_RowLayout.GetContentHeight() - 1.0f));
        anchor.Index = m_RowLayout.GetItemIndexAtPosition(position);
        if (anchor.Index < m_Items.size())
        {
            anchor.ItemData = m_Items[anchor.Index].ItemData;
            anchor.Position = m_RowLayout.GetItemPosition(anchor.Index) + m_ContentView->GetScrollOffset().y;
        }
    }
    return anchor;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PMVCColumnView::RestoreAnchor(const Anchor& anchor)
{
    float adjustment = 0.0f;
    size_t index = anchor.Index;
    if (anchor.ItemData != nullptr && !m_Items.empty())
    {
        if (index >= m_Items.size() || m_Items[index].ItemData != anchor.ItemData)
        {
            const auto found = std::find_if(
                m_Items.begin(),
                m_Items.end(),
                [&anchor](const PMVCBaseViewItemNode& item) { return item.ItemData == anchor.ItemData; });
            index = (found != m_Items.end()) ? size_t(found - m_Items.begin()) : std::min(anchor.Index, m_Items.size() - 1);
        }
        adjustment = anchor.Position - m_RowLayout.GetItemPosition(index) - m_ContentView->GetScrollOffset().y;
    }
    GetScrollView()->ApplyLayoutOffset(PPoint(0.0f, adjustment));
    const PPoint contentSize = CalculateContentSize();
    if (contentSize != m_PublishedContentSize)
    {
        m_PublishedContentSize = contentSize;
        m_ContentView->ContentSizeChanged();
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PMVCColumnView::PublishLayoutChange(const Anchor& anchor)
{
    if (m_UpdateDepth == 0) {
        RestoreAnchor(anchor);
    }
    InvalidateLayout();
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

float PMVCColumnView::MeasureItemHeight(size_t index)
{
    const PMVCBaseViewItemNode& node = m_Items[index];
    float height = 0.0f;
    if (!VFGetItemHeight.Empty())
    {
        height = VFGetItemHeight(node.ItemData, m_StyleData.Columns);
    }
    else
    {
        const uint32_t widgetClass = node.WidgetClassID;
        Ptr<PView> widget = CreateItemWidget(widgetClass);
        if (widget != nullptr)
        {
            if (widget->GetFont() != GetFont()) {
                widget->SetFont(GetFont());
            }
            widget->SetFrame(PRect(0.0f, 0.0f, std::max(GetColumnsWidth(), m_ContentView->Width()), COORD_MAX));
            if (!VFUpdateItemWidget.Empty()) {
                VFUpdateItemWidget(widget, node.ItemData, false, false);
            }
            if (!VFLayoutItemWidget.Empty()) {
                VFLayoutItemWidget(widget, m_StyleData.Columns);
            }
            widget->RefreshLayout(3, true);
            height = widget->GetPreferredSize(PPrefSizeType::Smallest).y;
            CacheItemWidget(widget, widgetClass);
        }
    }
    return (PMath::is_finite(height) && height > 0.0f) ? std::ceil(height) : m_RowLayout.GetEstimatedHeight();
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PMVCColumnView::MeasureVisibleItems()
{
    if (m_Items.empty() || m_ContentView->Height() <= 0.0f) {
        return;
    }
    const Anchor anchor = CaptureAnchor();
    if (m_UniformHeightEnabled)
    {
        if (m_RowLayout.GetUniformHeight() <= 0.0f)
        {
            const float height = MeasureItemHeight(0);
            m_RowLayout.SetUniformHeight(height);
        }
    }
    else
    {
        const size_t first = (anchor.Index < m_Items.size()) ? anchor.Index : 0;
        float remaining = m_ContentView->Height() + std::max(0.0f, -anchor.Position);
        for (size_t index = first; index < m_Items.size() && remaining >= 0.0f; ++index)
        {
            if (!m_RowLayout.IsItemMeasured(index))
            {
                const float height = MeasureItemHeight(index);
                m_RowLayout.SetItemHeight(index, height);
            }
            remaining -= m_RowLayout.GetItemHeight(index) + m_RowLayout.GetItemSpacing();
        }
    }
    RestoreAnchor(anchor);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PMVCColumnView::LayoutChildren()
{
    const PColumnViewStyleMetrics metrics = GetStyleMetrics();
    PRect client = GetNormalizedBounds();
    client.Resize(metrics.FrameInsets.left, metrics.FrameInsets.top, -metrics.FrameInsets.right, -metrics.FrameInsets.bottom);
    const float headerHeight = m_StyleData.ShowHeader ? metrics.HeaderHeight : 0.0f;
    PRect body = client;
    body.top += headerHeight;
    body.right = std::max(body.left, body.right);
    body.bottom = std::max(body.top, body.bottom);
    if (GetScrollView()->GetFrame() != body) {
        GetScrollView()->SetFrame(body);
    }
    GetScrollView()->SetScrollBarSteps(PPoint(20.0f, m_RowLayout.GetEstimatedHeight()));
    GetScrollView()->RefreshLayout();
    if (m_HeaderVisible != m_StyleData.ShowHeader)
    {
        m_HeaderVisible = m_StyleData.ShowHeader;
        m_HeaderView->Show(m_HeaderVisible);
    }
    const PRect contentFrame = m_ContentView->GetFrame();
    const PRect headerFrame(body.left + contentFrame.left, client.top, body.left + contentFrame.right, client.top + headerHeight);
    if (m_HeaderView->GetFrame() != headerFrame) {
        m_HeaderView->SetFrame(headerFrame);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PMVCColumnView::LayoutItemWidgets()
{
    if (m_FirstVisibleItem == INVALID_INDEX) {
        return;
    }
    const float width = std::max(GetColumnsWidth(), m_ContentView->Width());
    for (ssize_t index = m_FirstVisibleItem; index <= m_LastVisibleItem; ++index)
    {
        const Ptr<PView>& widget = m_Items[index].ItemWidget;
        if (widget != nullptr)
        {
            const float position = m_RowLayout.GetItemPosition(index);
            if (widget->GetFont() != GetFont()) {
                widget->SetFont(GetFont());
            }
            const PRect frame(0.0f, position, width, position + m_RowLayout.GetItemHeight(index));
            if (widget->GetFrame() != frame) {
                widget->SetFrame(frame);
            }
            if (!VFLayoutItemWidget.Empty()) {
                VFLayoutItemWidget(widget, m_StyleData.Columns);
            }
        }
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

Ptr<PView> PMVCColumnView::CreateDefaultItemWidget(uint32_t widgetClass)
{
    return ptr_new<PMVCColumnViewItemView>();
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PMVCColumnView::UpdateDefaultItemWidget(Ptr<PView> widget, Ptr<const PtrTarget> item, bool selected, bool highlighted)
{
    Ptr<PMVCColumnViewItemView> row = ptr_dynamic_cast<PMVCColumnViewItemView>(widget);
    if (row != nullptr) {
        row->Bind(this, item, selected, highlighted);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PMVCColumnView::UpdateDefaultItemSelection(Ptr<PView> widget, bool selected, bool highlighted, Ptr<const PtrTarget> item)
{
    Ptr<PMVCColumnViewItemView> row = ptr_dynamic_cast<PMVCColumnViewItemView>(widget);
    if (row != nullptr) {
        row->SetSelection(selected, highlighted);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PMVCColumnView::SlotContentScrolled()
{
    m_HeaderView->ScrollTo(m_ContentView->GetScrollOffset().x, 0.0f);
    InvalidateLayout();
}
