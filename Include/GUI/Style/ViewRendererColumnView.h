// This file is part of PadOS.
//
// Copyright (c) 2026 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////

#pragma once

#include <GUI/Style/ColumnViewStyleData.h>
#include <GUI/Style/ViewRenderer.h>

class PViewRendererColumnView : public PViewRenderer
{
public:
    static constexpr PGUIComponentID COMPONENT_ID = PGUIComponentID::ColumnView;

    virtual PColumnViewStyleMetrics GetMetrics(const PView& target, PtrTarget* context) const = 0;
    virtual void PaintHeader(PView& headerTarget, const PView& target, const PRect& updateRect, PtrTarget* context) const = 0;
    virtual void PaintRow(PView& rowTarget, const PView& target, const PRect& updateRect, bool selected, bool highlighted, PtrTarget* context) const = 0;
    virtual PColor GetRowForeground(const PView& target, bool selected, bool highlighted, PtrTarget* context) const = 0;
};
