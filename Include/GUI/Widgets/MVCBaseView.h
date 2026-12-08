// This file is part of PadOS.
//
// Copyright (c) 2025 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////
// Created: 17.05.2025 22:00

#pragma once


#include <functional>
#include <optional>
#include <tuple>

#include <GUI/Style/GUIStyle.h>
#include <GUI/Widgets/Control.h>
#include <Utils/TypeTraits.h>


class PScrollView;

enum class PEMVCHighlightState : uint8_t
{
    Normal,
    Highlighted,
    Selected
};

enum class PMVCBaseViewFlag : uint32_t
{
    MultiSelect          = 0x01 << PVIEW_FIRST_USER_FLAG_BIT,
    NoAutoSelect         = 0x02 << PVIEW_FIRST_USER_FLAG_BIT,
};

PDEFINE_ENUM_BITMASK(PMVCBaseViewFlags, PMVCBaseViewFlag, PViewFlags);

extern const std::map<PString, PMVCBaseViewFlags> PMVC_BASE_VIEW_FLAG_MAP;

struct PMVCBaseViewItemNode
{
    PMVCBaseViewItemNode(const Ptr<PtrTarget>& itemData, const Ptr<PView>& itemWidget, uint32_t widgetClassID, bool isSelected) noexcept
        : ItemData(itemData), ItemWidget(itemWidget), WidgetClassID(widgetClassID), IsSelected(isSelected) {}

    Ptr<PtrTarget>  ItemData;
    Ptr<PView>       ItemWidget;
    uint32_t        WidgetClassID;
    bool            IsSelected;
};

///////////////////////////////////////////////////////////////////////////////
/// Base class for MVC views
/// \ingroup gui
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

class PMVCBaseView : public PControl
{
public:
    PMVCBaseView(const PString& name = PString::zero, PMVCBaseViewFlags flags = PMVCBaseViewFlags::zero);
    PMVCBaseView(PViewFactoryContext& context, const pugi::xml_node& xmlData);

    virtual void OnStyleChanged() override;
    virtual void OnLayoutChanged() override;

    void SetContentBackground(PGUIColorID colorID);
    void SetContentBackground(const PBrush& brush);

    // Returns std::nullopt when an explicit content brush is assigned.
    std::optional<PGUIColorID> GetContentBackground() const noexcept { return m_ContentBackground; }
    PBrush GetContentBackgroundBrush() const { return m_ContentView->GetBackgroundBrush(); }

    virtual void Clear() = 0;

    virtual size_t GetItemIndexAtPosition(const PPoint& position) const = 0;
    Ptr<PtrTarget> GetItemAtPosition(const PPoint& position) const;
    
    Ptr<PtrTarget> GetItemAt(size_t index) const;
    template<typename T>
    Ptr<T> GetItemAt(size_t index) const { return ptr_dynamic_cast<T>(GetItemAt(index)); }

    virtual size_t GetItemCount() const = 0;

    void    SetHighlightedItem(size_t index);
    size_t  GetHighlightedItem() const { return m_HighlightedItem; }

    void    SetItemSelection(size_t index, bool isSelected);
    bool    GetItemSelection(size_t index) const;

    void    ClearSelection();

    size_t  GetFirstSelected() const { return m_SelectedItems.empty() ? INVALID_INDEX : *m_SelectedItems.begin(); }
    const std::set<size_t>& GetSelectionSet() const { return m_SelectedItems; }

    Signal<void(size_t itemIndex, bool isSelected, PMVCBaseView* sourceView)>   SignalSelectionChanged;
    Signal<void(size_t itemIndex, PMVCBaseView* sourceView)>                    SignalItemPressed;
    Signal<void(size_t itemIndex, PMVCBaseView* sourceView)>                    SignalItemReleased;
    Signal<void(size_t itemIndex, PMVCBaseView* sourceView)>                    SignalItemClicked;

    VFConnector<uint32_t(Ptr<const PtrTarget> itemData)>                                   VFGetItemWidgetClassID;
    VFConnector<Ptr<PView>(uint32_t widgetClassID)>                                         VFCreateItemWidget;

    VFConnector<void(Ptr<PView> widget, Ptr<const PtrTarget> itemData, bool isSelected, bool isHighlighted)> VFUpdateItemWidget;
    VFConnector<void(Ptr<PView> widget, bool isSelected, bool isHighlighted, Ptr<const PtrTarget> itemData)> VFUpdateItemWidgetSelection;

protected:
    Ptr<PScrollView>    GetScrollView() const { return m_ScrollView; }
    void                ClearItemInteraction(size_t index);
    size_t              EndItemPointerInteraction();
    void                RebuildItemState();

    virtual void                    OnContentViewFrameSized(const PPoint& delta) {}
    virtual PMVCBaseViewItemNode&    GetItemNode(size_t index) = 0;
    const PMVCBaseViewItemNode&      GetItemNode(size_t index) const { return const_cast<PMVCBaseView*>(this)->GetItemNode(index); }

    virtual void UpdateWidgets() = 0;
    virtual void OnItemsReordered();

    template<typename TItemNodeType, typename TCompareDelegate>
    void SortList(std::vector<TItemNodeType>& itemList, TCompareDelegate&& compareDelegate)
    {
        using ItemDataType = std::remove_reference_t<callable_argument_type_t<TCompareDelegate, 0>>;

        std::stable_sort(itemList.begin(), itemList.end(), [compareDelegate](const PMVCBaseViewItemNode& lhs, const PMVCBaseViewItemNode& rhs)
            {
                const ItemDataType* const lhsData = ptr_raw_pointer_dynamic_cast<ItemDataType>(lhs.ItemData);
                const ItemDataType* const rhsData = ptr_raw_pointer_dynamic_cast<ItemDataType>(rhs.ItemData);

                if (lhsData != nullptr && rhsData != nullptr) {
                    return compareDelegate(*lhsData, *rhsData);
                } else {
                    return lhsData < rhsData;
                }
            }
        );
        OnItemsReordered();
    }

    void        CreateWidgetsForRange(size_t firstItemIndex, size_t lastItemIndex);
    void        RemoveAllWidgets();

    Ptr<PView>   CreateItemWidget(uint32_t classID) const;
    void        AddItemWidget(size_t index);
    void        RemoveItemWidget(size_t index);
    void        CacheItemWidget(Ptr<PView> itemWidget, int32_t widgetClassID) const;


    ssize_t     m_FirstVisibleItem = INVALID_INDEX;
    ssize_t     m_LastVisibleItem = INVALID_INDEX;

    Ptr<PView>   m_ContentView;

private:
    void    Construct();
    void    UpdateItemIndexes(size_t index, const PMVCBaseViewItemNode& itemNode);

    void ItemClicked(size_t index);

    void SlotContentScrolled() { InvalidateLayout(); }

    void SlotContentViewPointerDown(PView* view, PPointerID pointerID, const PPoint& position, const PPointerEvent& motionEvent, PEventPhase phase);
    void SlotContentViewPointerUp(PView* view, PPointerID pointerID, const PPoint& position, const PPointerEvent& motionEvent, PEventPhase phase);
    void SlotContentViewPointerMove(PView* view, PPointerID pointerID, const PPoint& position, const PPointerEvent& motionEvent, PEventPhase phase);
    void SlotContentViewPointerCancel(PView* view, PPointerID pointerID, const PPoint& position, const PPointerEvent& motionEvent, PEventPhase phase);
    void SlotContentViewPointerCaptureLost(PPointerID pointerID);

    Ptr<PScrollView>         m_ScrollView;
    std::optional<PGUIColorID> m_ContentBackground = PGUIColorID::Background;

    std::set<size_t>    m_SelectedItems;
    const PtrTarget*    m_HighlightedItemData   = nullptr;
    const PtrTarget*    m_PressedItemData       = nullptr;
    size_t              m_HighlightedItem       = INVALID_INDEX;
    size_t              m_PressedItem           = INVALID_INDEX;
    PPointerID          m_PressedPointerID      = PInvalidPointerID;

    mutable std::map<uint32_t, std::vector<Ptr<PView>>> m_CachedItemWidgets;
};
