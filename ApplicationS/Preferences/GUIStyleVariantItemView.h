// This file is part of PadOS.
//
// Copyright (c) 2026 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////

#pragma once

#include <GUI/Style/GUIStyleInfo.h>
#include <GUI/View.h>
#include <GUI/Widgets/BitmapView.h>
#include <GUI/Widgets/TextView.h>

namespace guistylepreferences
{

struct GUIStyleVariantItemData : PtrTarget
{
    PString StyleName;
    PGUIStyleVariantInfo Variant;
};

class GUIStyleVariantItemView : public PView
{
public:
    GUIStyleVariantItemView();
    virtual void OnStyleChanged() override;
    virtual void OnPaint(const PRect& updateRect) override;
    virtual void AttachedToScreen() override;
    virtual void DetachedFromScreen() override;

    void SetData(Ptr<const GUIStyleVariantItemData> item, bool isSelected, bool isHighlighted);
    void UpdateSelection(bool isSelected, bool isHighlighted);

private:
    void UpdateActiveMarker();
    void UpdateAppearance();
    void UpdatePreview();

    Ptr<const GUIStyleVariantItemData> m_Item;
    Ptr<PView> m_ContentView;
    Ptr<PBitmapView> m_PreviewView;
    Ptr<PTextView> m_NameView;
    Ptr<PTextView> m_ActiveMarkerView;
    bool m_IsSelected = false;
    bool m_IsHighlighted = false;
};

} // namespace guistylepreferences
