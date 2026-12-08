// This file is part of PadOS.
//
// Copyright (c) 2026 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////

#pragma once

#include <GUI/Style/ViewStyleColumnView.h>
#include <GUI/Widgets/MVCBaseView.h>
#include <GUI/Widgets/MVCRowLayout.h>

class PMVCColumnViewHeaderView;

// Columns use stable identifiers independent of their display order. Row widgets
// retain the MVC factory contract; the default presenter draws VFGetCellText.
// Batch population with BeginUpdate/EndUpdate. Variable heights are measured near
// the viewport, with estimated geometry for unmeasured rows.
// In custom rows, passive child views should use PViewHitMode::Ignore so touch
// capture belongs to the row; interactive children retain their own routing.
class PMVCColumnView : public PMVCBaseView, public PViewStyleColumnView
{
public:
    PMVCColumnView(const PString& name = PString::zero, PMVCBaseViewFlags flags = PMVCBaseViewFlags::zero);
    PMVCColumnView(PViewFactoryContext& context, const pugi::xml_node& xmlData);
    virtual ~PMVCColumnView() override;

    virtual const PColumnViewStyleData& GetColumnViewStyleData() const override { return m_StyleData; }
    PColumnViewStyleMetrics GetStyleMetrics() const;

    size_t InsertColumn(const PString& title, float width, size_t identifier = INVALID_INDEX, size_t index = INVALID_INDEX);
    bool RemoveColumn(size_t identifier);
    const PColumnViewColumn* GetColumn(size_t identifier) const;
    const std::vector<PColumnViewColumn>& GetColumns() const { return m_StyleData.Columns; }
    bool SetColumnWidth(size_t identifier, float width);
    bool SetColumnHeightDependsOnWidth(size_t identifier, bool dependsOnWidth);
    bool SetColumnTitle(size_t identifier, const PString& title);
    bool SetColumnAlignment(size_t identifier, PAlignment alignment);
    bool MoveColumn(size_t identifier, size_t index);
    size_t GetColumnAtPosition(float position) const;
    PRect GetColumnFrame(size_t identifier) const;
    void SetHasColumnHeader(bool enabled);
    void SetColumnReorderingEnabled(bool enabled) { m_ColumnReorderingEnabled = enabled; }
    bool IsColumnReorderingEnabled() const { return m_ColumnReorderingEnabled; }
    void RequestSort(size_t identifier);
    // Changes the indicator only. SignalSortRequested lets the application sort.
    void SetSortColumn(size_t identifier, bool ascending);

    void BeginUpdate();
    void EndUpdate();
    // Each data object may appear only once in the list.
    void AddItem(Ptr<PtrTarget> item);
    void InsertItem(size_t index, Ptr<PtrTarget> item);
    Ptr<PtrTarget> RemoveItem(size_t index);
    void InvalidateItem(size_t index, bool heightChanged = true);
    // Repaints only; use InvalidateItem() to rebind widgets or update row height.
    void InvalidateCell(size_t index, size_t column);
    virtual void Clear() override;
    virtual size_t GetItemCount() const override { return m_Items.size(); }
    virtual size_t GetItemIndexAtPosition(const PPoint& position) const override;
    void MakeVisible(size_t index, bool center = false);

    template<typename TCompareDelegate>
    void Sort(TCompareDelegate&& compareDelegate)
    {
        // Keep the current viewport offset when changing the item order.
        m_ChangeAnchor = Anchor();
        SortList(m_Items, std::forward<TCompareDelegate>(compareDelegate));
    }

    // Zero measures a representative row; a positive height bypasses measuring.
    void SetUniformItemHeight(bool enabled, float height = 0.0f);
    bool HasUniformItemHeight() const { return m_UniformHeightEnabled; }
    void SetEstimatedItemHeight(float height);
    void InvalidateItemHeights();

    virtual void OnStyleChanged() override;
    virtual void OnFontChanged(Ptr<const PFont> font) override;
    virtual void OnEnableStatusChanged(bool isEnabled) override;
    virtual void OnFrameSized(const PPoint& delta) override;
    virtual void OnLayoutChanged() override;
    virtual PPoint CalculateContentSize() const override;
    virtual void CalculatePreferredSize(PPoint* minSize, PPoint* maxSize, bool includeWidth, bool includeHeight) override;
    virtual void OnPaint(const PRect& updateRect) override;

    VFConnector<PString(Ptr<const PtrTarget> item, size_t column)> VFGetCellText;
    // Return the full row height including padding, excluding inter-row spacing.
    VFConnector<float(Ptr<const PtrTarget> item, const std::vector<PColumnViewColumn>& columns)> VFGetItemHeight;
    // Columns are in display order; their identifiers remain stable after moves.
    VFConnector<void(Ptr<PView> widget, const std::vector<PColumnViewColumn>& columns)> VFLayoutItemWidget;

    Signal<void(size_t column, bool ascending, PMVCColumnView* source)> SignalSortRequested;
    Signal<void(size_t column, PMVCColumnView* source)> SignalColumnChanged;

protected:
    virtual void OnContentViewFrameSized(const PPoint& delta) override;
    virtual PMVCBaseViewItemNode& GetItemNode(size_t index) override { return m_Items[index]; }
    virtual void UpdateWidgets() override;
    virtual void OnItemsReordered() override;

private:
    struct Anchor
    {
        size_t Index = INVALID_INDEX;
        Ptr<const PtrTarget> ItemData;
        float Position = 0.0f;
    };

    void        Initialize();
    size_t      FindColumn(size_t identifier) const;
    float       GetColumnsWidth() const;
    void        ColumnsChanged(bool heightsChanged);
    Anchor      CaptureAnchor() const;
    void        RestoreAnchor(const Anchor& anchor);
    void        PublishLayoutChange(const Anchor& anchor);
    float       MeasureItemHeight(size_t index);
    void        MeasureVisibleItems();
    void        LayoutChildren();
    void        LayoutItemWidgets();
    Ptr<PView>  CreateDefaultItemWidget(uint32_t widgetClass);
    void        UpdateDefaultItemWidget(Ptr<PView> widget, Ptr<const PtrTarget> item, bool selected, bool highlighted);
    void        UpdateDefaultItemSelection(Ptr<PView> widget, bool selected, bool highlighted, Ptr<const PtrTarget> item);
    void        SlotContentScrolled();

    PColumnViewStyleData                m_StyleData;
    PMVCRowLayout                       m_RowLayout;
    std::vector<PMVCBaseViewItemNode>   m_Items;
    Ptr<PMVCColumnViewHeaderView>       m_HeaderView;
    Anchor                              m_ChangeAnchor;
    PPoint                              m_PublishedContentSize;
    size_t                              m_NextColumnIdentifier      = 0;
    size_t                              m_UpdateDepth               = 0;
    float                               m_ExplicitUniformHeight     = 0.0f;
    bool                                m_UniformHeightEnabled      = false;
    bool                                m_ColumnReorderingEnabled   = true;
    bool                                m_IsUpdatingLayout          = false;
    bool                                m_HeaderVisible             = true;
};
