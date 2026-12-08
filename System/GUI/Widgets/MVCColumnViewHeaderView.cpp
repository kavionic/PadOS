// This file is part of PadOS.
//
// Copyright (c) 2026 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////

#include <algorithm>
#include <cmath>

#include <GUI/Widgets/MVCColumnView.h>

#include "MVCColumnViewHeaderView.h"

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PMVCColumnViewHeaderView::PMVCColumnViewHeaderView(PMVCColumnView& owner, PColumnViewStyleData& data)
    : PView("column_header", PViewFlag::WillDraw), m_Owner(owner), m_Data(data)
{
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PMVCColumnViewHeaderView::OnPaint(const PRect& updateRect)
{
    const PViewRendererColumnView* renderer = m_Owner.GetRenderer();
    if (renderer != nullptr) {
        renderer->PaintHeader(*this, m_Owner, updateRect, m_Owner.GetRendererContext());
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PMVCColumnViewHeaderView::OnPointerDown(PPointerID pointerID, const PPoint& position, const PPointerEvent& event, PEventPhase phase)
{
    if (phase != PEventPhase::Target || !m_Owner.IsEnabled() || m_Pointer != PInvalidPointerID
        || (event.ToolType == PMotionToolType::Mouse && event.Button != PMouseButton::Left)) {
        return;
    }
    const size_t column = m_Owner.GetColumnAtPosition(position.x);
    float edge = 0.0f;
    size_t resizeColumn = INVALID_INDEX;
    for (const PColumnViewColumn& entry : m_Data.Columns)
    {
        edge += entry.Width;
        if (entry.Resizable && std::abs(position.x - edge) <= 5.0f)
        {
            resizeColumn = entry.Identifier;
            break;
        }
    }
    if ((column == INVALID_INDEX && resizeColumn == INVALID_INDEX) || !SetPointerCapture(pointerID)) {
        return;
    }
    m_Pointer = pointerID;
    m_StartScreenPosition = event.ScreenPosition.x;
    m_ResizeColumn = resizeColumn;
    if (resizeColumn != INVALID_INDEX) {
        m_StartWidth = m_Owner.GetColumn(resizeColumn)->Width;
    }
    m_Data.PressedColumn = column;
    m_IsReordering = false;
    Invalidate();
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PMVCColumnViewHeaderView::OnPointerUp(PPointerID pointerID, const PPoint& position, const PPointerEvent& event, PEventPhase phase)
{
    if (phase != PEventPhase::Target || pointerID != m_Pointer) {
        return;
    }
    const size_t pressedColumn = m_Data.PressedColumn;
    const bool activate = m_Owner.IsEnabled() && m_ResizeColumn == INVALID_INDEX && !m_IsReordering && m_Owner.GetColumnAtPosition(position.x) == pressedColumn;
    CancelInteraction();
    if (activate && pressedColumn != INVALID_INDEX) {
        m_Owner.RequestSort(pressedColumn);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PMVCColumnViewHeaderView::OnPointerMove(PPointerID pointerID, const PPoint& position, const PPointerEvent& event, PEventPhase phase)
{
    if (phase != PEventPhase::Target) {
        return;
    }
    if (!m_Owner.IsEnabled())
    {
        CancelInteraction();
        return;
    }
    if (pointerID == m_Pointer)
    {
        if (m_ResizeColumn != INVALID_INDEX)
        {
            m_Owner.SetColumnWidth(m_ResizeColumn, m_StartWidth + event.ScreenPosition.x - m_StartScreenPosition);
        }
        else if (m_Owner.IsColumnReorderingEnabled() && std::abs(event.ScreenPosition.x - m_StartScreenPosition) >= POINTER_CAPTURE_LOCK_THRESHOLD)
        {
            m_IsReordering = true;
            float edge = 0.0f;
            size_t destination = 0;
            for (const PColumnViewColumn& column : m_Data.Columns)
            {
                const float midpoint = edge + column.Width * 0.5f;
                edge += column.Width;
                if (column.Identifier == m_Data.PressedColumn) {
                    continue;
                }
                if (position.x < midpoint) {
                    break;
                }
                ++destination;
            }
            m_Owner.MoveColumn(m_Data.PressedColumn, destination);
        }
    }
    else
    {
        UpdateHoveredColumn(position.x);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PMVCColumnViewHeaderView::OnPointerOver(PPointerID pointerID, const PPoint& position, const PPointerEvent& event, PEventPhase phase)
{
    if (phase == PEventPhase::Target && event.SupportsHover) {
        UpdateHoveredColumn(position.x);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PMVCColumnViewHeaderView::OnPointerOut(PPointerID pointerID, const PPoint& position, const PPointerEvent& event, PEventPhase phase)
{
    if (phase == PEventPhase::Target)
    {
        m_Data.HoveredColumn = INVALID_INDEX;
        Invalidate();
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PMVCColumnViewHeaderView::OnPointerCancel(PPointerID pointerID, const PPoint& position, const PPointerEvent& event, PEventPhase phase)
{
    if (phase == PEventPhase::Target && pointerID == m_Pointer) {
        CancelInteraction();
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PMVCColumnViewHeaderView::OnPointerCaptureLost(PPointerID pointerID, PPointerCaptureLostReason reason)
{
    if (pointerID == m_Pointer) {
        CancelInteraction();
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PMVCColumnViewHeaderView::CancelInteraction()
{
    const PPointerID pointer = m_Pointer;
    m_Pointer = PInvalidPointerID;
    m_ResizeColumn = INVALID_INDEX;
    m_Data.PressedColumn = INVALID_INDEX;
    m_IsReordering = false;
    if (pointer != PInvalidPointerID) {
        ReleasePointerCapture(pointer);
    }
    Invalidate();
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PMVCColumnViewHeaderView::UpdateHoveredColumn(float position)
{
    const size_t column = m_Owner.GetColumnAtPosition(position);
    if (column != m_Data.HoveredColumn)
    {
        m_Data.HoveredColumn = column;
        Invalidate();
    }
}
