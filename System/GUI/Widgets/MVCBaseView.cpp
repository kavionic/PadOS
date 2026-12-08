// This file is part of PadOS.
//
// Copyright (c) 2025 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////
// Created: 17.05.2025 22:00

#include <algorithm>
#include <utility>

#include <GUI/Style/GUIStyle.h>
#include <GUI/Widgets/MVCBaseView.h>
#include <GUI/Widgets/ScrollView.h>

#include "MVCBaseViewContentView.h"


const std::map<PString, PMVCBaseViewFlags> PMVC_BASE_VIEW_FLAG_MAP
{
    DEFINE_FLAG_MAP_ENTRY(PMVCBaseViewFlag, MultiSelect),
    DEFINE_FLAG_MAP_ENTRY(PMVCBaseViewFlag, NoAutoSelect),
};

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PMVCBaseView::PMVCBaseView(const PString& name, PMVCBaseViewFlags flags)
    : PControl(name, flags | PViewFlag::WillDraw)
{
    Construct();
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PMVCBaseView::PMVCBaseView(PViewFactoryContext& context, const pugi::xml_node& xmlData)
    : PControl(context, xmlData)
{
    const PMVCBaseViewFlags flags = context.GetFlagsAttribute<PMVCBaseViewFlags>(xmlData, PMVC_BASE_VIEW_FLAG_MAP, "flags", PMVCBaseViewFlags::zero);
    MergeFlags(flags | PViewFlag::WillDraw);
    Construct();
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PMVCBaseView::OnStyleChanged()
{
    PControl::OnStyleChanged();
    if (m_ContentBackground) {
        m_ContentView->SetBackgroundBrush(*m_ContentBackground);
    }
    m_ContentView->Invalidate(true);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PMVCBaseView::OnLayoutChanged()
{
    PControl::OnLayoutChanged();

    m_ScrollView->RefreshLayout();
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PMVCBaseView::SetContentBackground(PGUIColorID colorID)
{
    if (colorID != m_ContentBackground)
    {
        m_ContentView->SetBackgroundBrush(colorID);
        m_ContentBackground = colorID;
        m_ContentView->Invalidate(true);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PMVCBaseView::SetContentBackground(const PBrush& brush)
{
    m_ContentView->SetBackgroundBrush(brush);
    m_ContentBackground.reset();
    m_ContentView->Invalidate(true);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

Ptr<PtrTarget> PMVCBaseView::GetItemAtPosition(const PPoint& position) const
{
    const size_t index = GetItemIndexAtPosition(position);

    if (index != INVALID_INDEX) {
        return GetItemAt(index);
    } else {
        return nullptr;
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

Ptr<PtrTarget> PMVCBaseView::GetItemAt(size_t index) const
{
    if (index < GetItemCount()) {
        return GetItemNode(index).ItemData;
    }
    return nullptr;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PMVCBaseView::SetHighlightedItem(size_t index)
{
    if (index != m_HighlightedItem)
    {
        const size_t prevHighlighted = m_HighlightedItem;
        m_HighlightedItem = index;
        m_HighlightedItemData = (index < GetItemCount()) ? ptr_raw_pointer_cast(GetItemNode(index).ItemData) : nullptr;

        if (prevHighlighted < GetItemCount() && !VFUpdateItemWidgetSelection.Empty())
        {
            const PMVCBaseViewItemNode& itemNode = GetItemNode(prevHighlighted);
            if (itemNode.ItemWidget != nullptr) {
                VFUpdateItemWidgetSelection(itemNode.ItemWidget, itemNode.IsSelected, false, itemNode.ItemData);
            }
            SignalItemReleased(prevHighlighted, this);
        }

        if (m_HighlightedItem < GetItemCount() && !VFUpdateItemWidgetSelection.Empty())
        {
            const PMVCBaseViewItemNode& itemNode = GetItemNode(m_HighlightedItem);
            if (itemNode.ItemWidget != nullptr) {
                VFUpdateItemWidgetSelection(itemNode.ItemWidget, itemNode.IsSelected, true, itemNode.ItemData);
            }
            SignalItemPressed(m_HighlightedItem, this);
        }
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PMVCBaseView::SetItemSelection(size_t index, bool isSelected)
{
    if (index < GetItemCount())
    {
        PMVCBaseViewItemNode& itemNode = GetItemNode(index);
        if (isSelected != itemNode.IsSelected)
        {
            if (isSelected && !HasFlags(PMVCBaseViewFlag::MultiSelect)) {
                ClearSelection();
            }
            itemNode.IsSelected = isSelected;

            if (itemNode.ItemWidget != nullptr && !VFUpdateItemWidgetSelection.Empty()) {
                VFUpdateItemWidgetSelection(itemNode.ItemWidget, isSelected, index == m_HighlightedItem, itemNode.ItemData);
            }
            if (isSelected) {
                m_SelectedItems.insert(index);
            }
            else {
                m_SelectedItems.erase(index);
            }
            SignalSelectionChanged(index, isSelected, this);
        }
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

bool PMVCBaseView::GetItemSelection(size_t index) const
{
    if (index < GetItemCount())
    {
        return GetItemNode(index).IsSelected;
    }
    return false;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PMVCBaseView::ClearSelection()
{
    m_SelectedItems.clear();
    for (size_t i = 0; i < GetItemCount(); ++i)
    {
        PMVCBaseViewItemNode& itemNode = GetItemNode(i);
        if (itemNode.IsSelected)
        {
            SetItemSelection(i, false);
        }
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PMVCBaseView::ClearItemInteraction(size_t index)
{
    if (index == m_HighlightedItem)
    {
        m_HighlightedItem = INVALID_INDEX;
        m_HighlightedItemData = nullptr;
    }
    if (index == m_PressedItem)
    {
        const PPointerID pointerID = m_PressedPointerID;
        m_PressedPointerID = PInvalidPointerID;
        m_PressedItem = INVALID_INDEX;
        m_PressedItemData = nullptr;
        if (pointerID != PInvalidPointerID) {
            m_ContentView->ReleasePointerCapture(pointerID);
        }
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

size_t PMVCBaseView::EndItemPointerInteraction()
{
    const PPointerID pointerID = m_PressedPointerID;
    m_PressedPointerID = PInvalidPointerID;
    if (pointerID != PInvalidPointerID) {
        m_ContentView->ReleasePointerCapture(pointerID);
    }
    SetHighlightedItem(INVALID_INDEX);

    // Release handlers may change item indices; keep tracking the pressed item until they return.
    const size_t pressedItem = m_PressedItem;
    m_PressedItem = INVALID_INDEX;
    m_PressedItemData = nullptr;
    return pressedItem;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PMVCBaseView::RebuildItemState()
{
    m_SelectedItems.clear();
    m_HighlightedItem = INVALID_INDEX;
    m_PressedItem = INVALID_INDEX;
    for (size_t index = 0; index < GetItemCount(); ++index) {
        UpdateItemIndexes(index, GetItemNode(index));
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PMVCBaseView::OnItemsReordered()
{
    if (m_FirstVisibleItem == INVALID_INDEX)
    {
        RebuildItemState();
    }
    else
    {
        m_SelectedItems.clear();
        m_HighlightedItem = INVALID_INDEX;
        m_PressedItem = INVALID_INDEX;
        for (size_t i = 0; i < m_FirstVisibleItem; ++i)
        {
            PMVCBaseViewItemNode& itemNode = GetItemNode(i);
            UpdateItemIndexes(i, itemNode);

            if (itemNode.ItemWidget != nullptr) {
                RemoveItemWidget(i);
            }
        }
        for (size_t i = m_LastVisibleItem + 1; i < GetItemCount(); ++i)
        {
            PMVCBaseViewItemNode& itemNode = GetItemNode(i);
            UpdateItemIndexes(i, itemNode);

            if (itemNode.ItemWidget != nullptr) {
                RemoveItemWidget(i);
            }
        }
        for (size_t i = m_FirstVisibleItem; i <= m_LastVisibleItem; ++i)
        {
            PMVCBaseViewItemNode& itemNode = GetItemNode(i);
            UpdateItemIndexes(i, itemNode);

            if (itemNode.ItemWidget == nullptr) {
                AddItemWidget(i);
            }
        }
    }
    InvalidateLayout();
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PMVCBaseView::CreateWidgetsForRange(size_t firstItemIndex, size_t lastItemIndex)
{
    if (firstItemIndex >= GetItemCount() || firstItemIndex > lastItemIndex)
    {
        RemoveAllWidgets();
        return;
    }
    lastItemIndex = std::min(lastItemIndex, GetItemCount() - 1);
    if (m_FirstVisibleItem == firstItemIndex && m_LastVisibleItem == lastItemIndex) {
        return;
    }

    if (m_FirstVisibleItem != INVALID_INDEX && (m_LastVisibleItem < firstItemIndex || m_FirstVisibleItem > lastItemIndex)) {
        RemoveAllWidgets();
    }

    const size_t previousFirst = m_FirstVisibleItem;
    const size_t previousLast = m_LastVisibleItem;
    if (previousFirst != INVALID_INDEX)
    {
        for (size_t i = previousFirst; i < firstItemIndex; ++i) {
            RemoveItemWidget(i);
        }
        for (size_t i = lastItemIndex + 1; i <= previousLast; ++i) {
            RemoveItemWidget(i);
        }
    }

    const size_t firstExisting = (previousFirst == INVALID_INDEX) ? lastItemIndex + 1 : previousFirst;
    for (size_t i = firstItemIndex; i < firstExisting; ++i) {
        AddItemWidget(i);
    }
    if (previousLast != INVALID_INDEX)
    {
        for (size_t i = previousLast + 1; i <= lastItemIndex; ++i) {
            AddItemWidget(i);
        }
    }

    m_FirstVisibleItem = firstItemIndex;
    m_LastVisibleItem = lastItemIndex;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PMVCBaseView::RemoveAllWidgets()
{
    if (m_FirstVisibleItem != INVALID_INDEX)
    {
        const size_t firstItem = std::min(size_t(m_FirstVisibleItem), GetItemCount());
        const size_t endItem = std::min(size_t(m_LastVisibleItem) + 1, GetItemCount());
        for (size_t i = firstItem; i < endItem; ++i) {
            RemoveItemWidget(i);
        }
    }
    m_FirstVisibleItem = INVALID_INDEX;
    m_LastVisibleItem = INVALID_INDEX;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

Ptr<PView> PMVCBaseView::CreateItemWidget(uint32_t classID) const
{
    auto cachedWidgets = m_CachedItemWidgets.find(classID);

    if (cachedWidgets != m_CachedItemWidgets.end())
    {
        Ptr<PView> itemWidget = cachedWidgets->second.back();
        cachedWidgets->second.pop_back();
        if (cachedWidgets->second.empty()) m_CachedItemWidgets.erase(cachedWidgets);

        return itemWidget;
    }
    return VFCreateItemWidget.Empty() ? nullptr : VFCreateItemWidget(classID);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PMVCBaseView::AddItemWidget(size_t index)
{
    if (index < GetItemCount())
    {
        PMVCBaseViewItemNode& itemNode = GetItemNode(index);
        if (itemNode.ItemWidget == nullptr)
        {
            itemNode.ItemWidget = CreateItemWidget(itemNode.WidgetClassID);
            if (itemNode.ItemWidget != nullptr)
            {
                m_ContentView->AddChild(itemNode.ItemWidget);
                if (!VFUpdateItemWidget.Empty()) {
                    VFUpdateItemWidget(itemNode.ItemWidget, itemNode.ItemData, itemNode.IsSelected, index == m_HighlightedItem);
                }
            }
        }
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PMVCBaseView::RemoveItemWidget(size_t index)
{
    if (index < GetItemCount())
    {
        PMVCBaseViewItemNode& itemNode = GetItemNode(index);
        Ptr<PView> widget = std::move(itemNode.ItemWidget);
        if (widget != nullptr)
        {
            widget->RemoveThis();
            CacheItemWidget(widget, itemNode.WidgetClassID);
        }
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PMVCBaseView::CacheItemWidget(Ptr<PView> itemWidget, int32_t widgetClassID) const
{
    if (!VFUpdateItemWidget.Empty()) VFUpdateItemWidget(itemWidget, nullptr, false, false);
    m_CachedItemWidgets[widgetClassID].push_back(itemWidget);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PMVCBaseView::Construct()
{
    m_ScrollView = ptr_new<PScrollView>();
    Ptr<PMVCBaseViewContentView> contentView = ptr_new<PMVCBaseViewContentView>(PString::zero, PViewFlag::WillDraw);
    m_ContentView = contentView;
    m_ContentView->EnableEventPhase(PEventPhase::Capture, true);
    m_ContentView->EnableEventPhase(PEventPhase::Bubble, true);
    contentView->SignalPointerCaptureLost.Connect(this, &PMVCBaseView::SlotContentViewPointerCaptureLost);
    m_ContentView->SetBackgroundBrush(*m_ContentBackground);

    m_ContentView->VFCalculateContentSize.Connect(this, &PView::GetContentSize);
    m_ContentView->SignalFrameSized.Connect(this, &PMVCBaseView::OnContentViewFrameSized);
    m_ContentView->SignalViewScrolled.Connect(this, &PMVCBaseView::SlotContentScrolled);
    m_ContentView->VFPointerDown.Connect(this, &PMVCBaseView::SlotContentViewPointerDown);
    m_ContentView->VFPointerUp.Connect(this, &PMVCBaseView::SlotContentViewPointerUp);
    m_ContentView->VFPointerMove.Connect(this, &PMVCBaseView::SlotContentViewPointerMove);
    m_ContentView->VFPointerCancel.Connect(this, &PMVCBaseView::SlotContentViewPointerCancel);

    m_ScrollView->SetScrolledView(m_ContentView);
    m_ScrollView->SetStartScrollThreshold(BEGIN_DRAG_OFFSET);

    AddChild(m_ScrollView);
    SetLayoutNode(ptr_new<PLayoutNode>());
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PMVCBaseView::UpdateItemIndexes(size_t index, const PMVCBaseViewItemNode& itemNode)
{
    if (itemNode.IsSelected) {
        m_SelectedItems.insert(index);
    }
    if (m_HighlightedItemData != nullptr && itemNode.ItemData == m_HighlightedItemData) {
        m_HighlightedItem = index;
    }
    if (m_PressedItemData != nullptr && itemNode.ItemData == m_PressedItemData) {
        m_PressedItem = index;
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PMVCBaseView::ItemClicked(size_t index)
{
    if (!HasFlags(PMVCBaseViewFlag::NoAutoSelect)) {
        SetItemSelection(index, !GetItemSelection(index));
    }
    SignalItemClicked(index, this);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PMVCBaseView::SlotContentViewPointerDown(PView* view, PPointerID pointerID, const PPoint& position, const PPointerEvent& motionEvent, PEventPhase phase)
{
    if (!IsEnabled() || (motionEvent.ToolType == PMotionToolType::Mouse && motionEvent.Button != PMouseButton::Left)) {
        return;
    }
    if (phase == PEventPhase::Bubble)
    {
        // Delay highlighting until target handlers have had a chance to claim capture.
        if (pointerID == m_PressedPointerID) {
            SetHighlightedItem(m_PressedItem);
        }
    }
    else if (m_PressedPointerID == PInvalidPointerID)
    {
        const size_t index = GetItemIndexAtPosition(position);
        if (index == INVALID_INDEX || !view->SetPointerCapture(pointerID, PPointerCaptureMode::Preemptible)) {
            return;
        }
        m_PressedPointerID = pointerID;
        m_PressedItem = index;
        m_PressedItemData = ptr_raw_pointer_cast(GetItemNode(index).ItemData);
        if (phase == PEventPhase::Target) {
            SetHighlightedItem(index);
        }
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PMVCBaseView::SlotContentViewPointerUp(PView* view, PPointerID pointerID, const PPoint& position, const PPointerEvent& motionEvent, PEventPhase phase)
{
    if (phase != PEventPhase::Target || pointerID != m_PressedPointerID
        || (motionEvent.ToolType == PMotionToolType::Mouse && motionEvent.Button != PMouseButton::Left)) {
        return;
    }

    const size_t        releasedItem    = GetItemIndexAtPosition(position);
    const PtrTarget*    pressedItemData = m_PressedItemData;
    const bool          activate        = IsEnabled() && releasedItem != INVALID_INDEX && GetItemNode(releasedItem).ItemData == pressedItemData;
    const size_t        clickedItem     = EndItemPointerInteraction();
    if (activate && IsEnabled() && clickedItem != INVALID_INDEX && GetItemNode(clickedItem).ItemData == pressedItemData) {
        ItemClicked(clickedItem);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PMVCBaseView::SlotContentViewPointerMove(PView* view, PPointerID pointerID, const PPoint& position, const PPointerEvent& motionEvent, PEventPhase phase)
{
    if (phase != PEventPhase::Target || pointerID != m_PressedPointerID) {
        return;
    }
    if (IsEnabled())
    {
        const size_t    itemIndex       = GetItemIndexAtPosition(position);
        const size_t    highlightedItem = (itemIndex != INVALID_INDEX && GetItemNode(itemIndex).ItemData == m_PressedItemData) ? itemIndex : INVALID_INDEX;
        SetHighlightedItem(highlightedItem);
    }
    else
    {
        EndItemPointerInteraction();
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PMVCBaseView::SlotContentViewPointerCancel(PView* view, PPointerID pointerID, const PPoint& position, const PPointerEvent& motionEvent, PEventPhase phase)
{
    if (phase == PEventPhase::Target && pointerID == m_PressedPointerID) {
        EndItemPointerInteraction();
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PMVCBaseView::SlotContentViewPointerCaptureLost(PPointerID pointerID)
{
    if (pointerID == m_PressedPointerID) {
        EndItemPointerInteraction();
    }
}
