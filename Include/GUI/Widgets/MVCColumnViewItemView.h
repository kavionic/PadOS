// This file is part of PadOS.
//
// Copyright (c) 2026 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////

#pragma once

#include <GUI/View.h>

class PMVCColumnView;

// The default presenter draws text directly, without allocating a child view
// for each cell. Applications can subclass it or supply their own row factory.
class PMVCColumnViewItemView : public PView
{
public:
    PMVCColumnViewItemView();
    void Bind(PMVCColumnView* owner, Ptr<const PtrTarget> item, bool selected, bool highlighted);
    void SetSelection(bool selected, bool highlighted);
    virtual void CalculatePreferredSize(PPoint* minSize, PPoint* maxSize, bool includeWidth, bool includeHeight) override;
    virtual void OnPaint(const PRect& updateRect) override;

protected:
    Ptr<PMVCColumnView> GetColumnView() const;
    Ptr<const PtrTarget> GetItem() const { return m_Item; }
    bool IsSelected() const { return m_Selected; }
    bool IsHighlighted() const { return m_Highlighted; }

private:
    WeakPtr<PMVCColumnView> m_Owner;
    Ptr<const PtrTarget> m_Item;
    bool m_Selected = false;
    bool m_Highlighted = false;
};
