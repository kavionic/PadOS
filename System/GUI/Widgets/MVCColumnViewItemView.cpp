// This file is part of PadOS.
//
// Copyright (c) 2026 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////

#include <algorithm>
#include <cmath>

#include <GUI/Widgets/MVCColumnView.h>
#include <GUI/Widgets/MVCColumnViewItemView.h>

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PMVCColumnViewItemView::PMVCColumnViewItemView() : PView("column_row", PViewFlag::WillDraw)
{
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PMVCColumnViewItemView::Bind(PMVCColumnView* owner, Ptr<const PtrTarget> item, bool selected, bool highlighted)
{
    m_Owner = ptr_tmp_cast(owner);
    m_Item = item;
    m_Selected = selected;
    m_Highlighted = highlighted;
    PreferredSizeChanged();
    Invalidate();
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PMVCColumnViewItemView::SetSelection(bool selected, bool highlighted)
{
    if (m_Selected != selected || m_Highlighted != highlighted)
    {
        m_Selected = selected;
        m_Highlighted = highlighted;
        Invalidate();
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PMVCColumnViewItemView::CalculatePreferredSize(PPoint* minSize, PPoint* maxSize, bool includeWidth, bool includeHeight)
{
    const Ptr<PMVCColumnView> owner = GetColumnView();
    const PRect padding = (owner != nullptr) ? owner->GetStyleMetrics().CellPadding : PRect();
    const PFontHeight fontHeight = GetFontHeight();
    *minSize = PPoint(0.0f, std::ceil(fontHeight.ascender + fontHeight.descender + padding.top + padding.bottom));
    *maxSize = PPoint(LAYOUT_MAX_SIZE, minSize->y);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PMVCColumnViewItemView::OnPaint(const PRect& updateRect)
{
    const Ptr<PMVCColumnView> owner = GetColumnView();
    if (owner == nullptr) {
        return;
    }
    const PViewRendererColumnView* renderer = owner->GetRenderer();
    if (renderer == nullptr) {
        return;
    }
    SetDrawingMode(PDrawingMode::Copy);
    renderer->PaintRow(*this, *owner, updateRect, m_Selected, m_Highlighted, owner->GetRendererContext());
    const PColumnViewStyleMetrics metrics = owner->GetStyleMetrics();
    const float rightPadding = std::max(metrics.CellPadding.right, owner->GetColumnViewStyleData().ShowColumnSeparators ? 1.0f : 0.0f);
    const PFontHeight fontHeight = GetFontHeight();
    const float baseline = std::floor((Height() - fontHeight.ascender - fontHeight.descender) * 0.5f) + fontHeight.ascender;
    SetFgColor(renderer->GetRowForeground(*owner, m_Selected, m_Highlighted, owner->GetRendererContext()));
    float position = 0.0f;
    for (size_t index = 0; index < owner->GetColumns().size(); ++index)
    {
        const PColumnViewColumn& column = owner->GetColumns()[index];
        const float width = column.Width;
        const PAlignment alignment = column.Alignment;
        const PRect cell(position, 0.0f, std::max(position, position + column.Width - rightPadding), Height());
        if (cell.right > updateRect.left && cell.left < updateRect.right && cell.Width() > 0.0f)
        {
            const PString text = (m_Item != nullptr && !owner->VFGetCellText.Empty()) ? owner->VFGetCellText(m_Item, column.Identifier) : PString::zero;
            float textPosition = std::min(cell.left + metrics.CellPadding.left, cell.right);
            const float availableWidth = cell.right - textPosition;
            if (alignment == PAlignment::Right) {
                textPosition += std::max(0.0f, availableWidth - GetStringWidth(text));
            } else if (alignment == PAlignment::Center) {
                textPosition += std::max(0.0f, (availableWidth - GetStringWidth(text)) * 0.5f);
            }
            DrawString(PBrush::zero, text, PPoint(textPosition, baseline), cell, false);
        }
        position += width;
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

Ptr<PMVCColumnView> PMVCColumnViewItemView::GetColumnView() const
{
    return m_Owner.Lock();
}
