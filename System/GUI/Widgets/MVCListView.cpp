// This file is part of PadOS.
//
// Copyright (c) 2025 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////
// Created: 01.05.2025 17:30

#include <algorithm>
#include <GUI/Widgets/MVCListView.h>
#include <GUI/Widgets/ScrollView.h>


///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PMVCListView::PMVCListView(const PString& name, PMVCBaseViewFlags flags)
    : PMVCBaseView(name, flags)
{
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PMVCListView::PMVCListView(PViewFactoryContext& context, const pugi::xml_node& xmlData)
    : PMVCBaseView(context, xmlData)
{
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PMVCListView::OnStyleChanged()
{
    PMVCBaseView::OnStyleChanged();
    UpdateItemHeights();
    m_ContentView->ContentSizeChanged();
    InvalidateLayout();
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PMVCListView::OnFrameSized(const PPoint& delta)
{
    if (delta.x != 0.0f) {
        UpdateItemHeights();
    }
    InvalidateLayout();
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PMVCListView::OnLayoutChanged()
{
    PMVCBaseView::OnLayoutChanged();

    UpdateWidgets();

    const PRect bounds = m_ContentView->GetBounds();

    if (m_FirstVisibleItem != INVALID_INDEX)
    {
        for (ssize_t i = m_FirstVisibleItem; i <= m_LastVisibleItem; ++i)
        {
            const PMVCListViewItemNode& itemNode = m_Items[i];
            if (itemNode.ItemWidget != nullptr) {
                itemNode.ItemWidget->SetFrame(PRect(bounds.left, itemNode.PositionY, bounds.right, itemNode.PositionY + itemNode.Height));
            }
        }
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PPoint PMVCListView::CalculateContentSize() const
{
    if (!m_Items.empty())
    {
        const PMVCListViewItemNode& lastItem = m_Items.back();
        return PPoint(0.0f, lastItem.PositionY + lastItem.Height);
    }
    return PPoint(0.0f, 0.0f);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PMVCListView::AddItem(Ptr<PtrTarget> item)
{
    const float prevItemBottom = m_Items.empty() ? 0.0f : (m_Items.back().PositionY + m_Items.back().Height + m_ItemSpacing);
    uint32_t classID = VFGetItemWidgetClassID.Empty() ? 0 : VFGetItemWidgetClassID(item);
    m_Items.emplace_back(item, nullptr, classID, false, GetItemHeight(item, classID, Width()), prevItemBottom);
    InvalidateLayout();
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PMVCListView::Clear()
{
    EndItemPointerInteraction();
    m_Items.clear();
    RebuildItemState();
    InvalidateLayout();
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

size_t PMVCListView::GetItemIndexAtPosition(const PPoint& position) const
{
    const PRect& bounds = GetBounds();
    if (position.x >= bounds.left && position.x <= bounds.right - 1.0f)
    {
        const auto itemIter = std::upper_bound(m_Items.begin(), m_Items.end(), position.y, [](float y, const PMVCListViewItemNode& node) { return y < (node.PositionY + node.Height); });
        if (itemIter != m_Items.end() && (itemIter->PositionY + itemIter->Height) > position.y)
        {
            size_t index = itemIter - m_Items.begin();
            return index;
        }
    }
    return INVALID_INDEX;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

float PMVCListView::GetItemHeight(Ptr<const PtrTarget> item, uint32_t widgetClassID, float width) const
{
    if (!VFGetItemHeight.Empty()) {
        return VFGetItemHeight(item, width);
    }
    Ptr<PView> itemWidget = CreateItemWidget(widgetClassID);
    if (itemWidget != nullptr)
    {
        itemWidget->SetFrame(PRect(0.0f, 0.0f, width, COORD_MAX));

        if (!VFUpdateItemWidget.Empty()) VFUpdateItemWidget(itemWidget, item, false, false);

        itemWidget->RefreshLayout(3, true);

        const float height = itemWidget->GetPreferredSize(PPrefSizeType::Smallest).y;
        CacheItemWidget(itemWidget, widgetClassID);
        return height;
    }
    return 0.0f;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PMVCListView::UpdateItemHeights()
{
    const float width = Width();
    float positionY = 0.0f;
    for (size_t i = 0; i < m_Items.size(); ++i)
    {
        PMVCListViewItemNode& itemNode = m_Items[i];
        itemNode.Height = GetItemHeight(itemNode.ItemData, itemNode.WidgetClassID, width);
        itemNode.PositionY = positionY;
        positionY += itemNode.Height + m_ItemSpacing;
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PMVCListView::UpdateWidgets()
{
    const PRect& bounds = m_ContentView->GetBounds();

    if (bounds.IsValid())
    {
        const auto firstVisible = std::lower_bound(m_Items.begin(), m_Items.end(), bounds.top, [](const PMVCListViewItemNode& node, float y) { return (node.PositionY + node.Height) < y; });

        if (firstVisible != m_Items.end())
        {
            const auto lastVisible = std::lower_bound(firstVisible, m_Items.end(), bounds.bottom, [](const PMVCListViewItemNode& node, float y) { return node.PositionY < y; });
            const ssize_t firstItemIndex = firstVisible - m_Items.begin();
            const ssize_t lastItemIndex = (lastVisible == m_Items.end()) ? (m_Items.size() - 1) : (lastVisible - m_Items.begin());

            CreateWidgetsForRange(firstItemIndex, lastItemIndex);
            return;
        }
    }
    RemoveAllWidgets();
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PMVCListView::OnItemsReordered()
{
    float positionY = 0.0f;

    for (PMVCListViewItemNode& itemNode : m_Items)
    {
        itemNode.PositionY = positionY;
        positionY += itemNode.Height + m_ItemSpacing;
    }
    PMVCBaseView::OnItemsReordered();
}
