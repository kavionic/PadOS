// This file is part of PadOS.
//
// Copyright (c) 2026 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////

#pragma once

#include <GUI/Style/ColumnViewStyleData.h>
#include <GUI/View.h>

class PMVCColumnView;

class PMVCColumnViewHeaderView : public PView
{
public:
    PMVCColumnViewHeaderView(PMVCColumnView& owner, PColumnViewStyleData& data);
    virtual void OnPaint(const PRect& updateRect) override;
    virtual void OnPointerDown(PPointerID pointerID, const PPoint& position, const PPointerEvent& event, PEventPhase phase) override;
    virtual void OnPointerUp(PPointerID pointerID, const PPoint& position, const PPointerEvent& event, PEventPhase phase) override;
    virtual void OnPointerMove(PPointerID pointerID, const PPoint& position, const PPointerEvent& event, PEventPhase phase) override;
    virtual void OnPointerOver(PPointerID pointerID, const PPoint& position, const PPointerEvent& event, PEventPhase phase) override;
    virtual void OnPointerOut(PPointerID pointerID, const PPoint& position, const PPointerEvent& event, PEventPhase phase) override;
    virtual void OnPointerCancel(PPointerID pointerID, const PPoint& position, const PPointerEvent& event, PEventPhase phase) override;
    virtual void OnPointerCaptureLost(PPointerID pointerID, PPointerCaptureLostReason reason) override;
    void CancelInteraction();

private:
    void UpdateHoveredColumn(float position);

    PMVCColumnView& m_Owner;
    PColumnViewStyleData& m_Data;
    size_t m_ResizeColumn = INVALID_INDEX;
    PPointerID m_Pointer = PInvalidPointerID;
    float m_StartScreenPosition = 0.0f;
    float m_StartWidth = 0.0f;
    bool m_IsReordering = false;
};
