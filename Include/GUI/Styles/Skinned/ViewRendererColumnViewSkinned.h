// This file is part of PadOS.
//
// Copyright (c) 2026 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////

#pragma once

#include <GUI/Image.h>
#include <GUI/Style/ViewRendererColumnView.h>
#include <GUI/Styles/SkinnableGUIStyle.h>

class PViewRendererColumnViewSkinned : public PViewRendererColumnView
{
public:
    explicit PViewRendererColumnViewSkinned(const PColumnViewSkin& skin);

    virtual Ptr<PtrTarget>          Setup(PView& target) const override;
    virtual void                    Paint(PView& target, const PRect& frame, const PRect& updateRect, PtrTarget* context) const override;
    virtual void                    GetPreferredSize(const PView& target, PPoint* minSize, PPoint* maxSize, PtrTarget* context) const override;
    virtual PColumnViewStyleMetrics GetMetrics(const PView& target, PtrTarget* context) const override;
    virtual void                    PaintHeader(PView& headerTarget, const PView& target, const PRect& updateRect, PtrTarget* context) const override;
    virtual void                    PaintRow(
        PView& rowTarget,
        const PView& target,
        const PRect& updateRect,
        bool selected,
        bool highlighted,
        PtrTarget* context) const override;
    virtual PColor                  GetRowForeground(const PView& target, bool selected, bool highlighted, PtrTarget* context) const override;

private:
    struct Context;

    static void DrawHeaderLabel(
        PView& target,
        const PColumnViewColumn& column,
        const PRect& frame,
        const PRect& padding,
        const PBrush& background,
        bool sorted,
        bool ascending);

    static constexpr float SORT_INDICATOR_WIDTH = 12.0f;

    const PColumnViewSkin   m_ColumnViewSkin;
    const PImage            m_HeaderBackgroundImage;
};
