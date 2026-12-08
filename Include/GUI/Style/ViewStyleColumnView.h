// This file is part of PadOS.
//
// Copyright (c) 2026 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////

#pragma once

#include <GUI/Style/ColumnViewStyleData.h>
#include <GUI/Style/ViewRendererColumnView.h>
#include <GUI/Style/ViewStyle.h>

class PViewStyleColumnView : public PViewStyle<PViewRendererColumnView>
{
public:
    using PViewStyle::PViewStyle;

    virtual const PColumnViewStyleData& GetColumnViewStyleData() const = 0;
};
