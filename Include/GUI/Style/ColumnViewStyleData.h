// This file is part of PadOS.
//
// Copyright (c) 2026 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////

#pragma once

#include <vector>

#include <GUI/GUIDefines.h>
#include <Math/Rect.h>
#include <Utils/String.h>
#include <Utils/Utils.h>

struct PColumnViewColumn
{
    size_t      Identifier = INVALID_INDEX;
    PString     Title;
    float       Width           = 100.0f;
    float       MinimumWidth    = 24.0f;
    PAlignment  Alignment       = PAlignment::Left;
    bool        Resizable       = true;
    bool        HeightDependsOnWidth = false;
};

struct PColumnViewStyleData
{
    // Column state uses stable identifiers, independent of display order.
    std::vector<PColumnViewColumn>  Columns;
    size_t                          SortColumn              = INVALID_INDEX;
    size_t                          PressedColumn           = INVALID_INDEX;
    size_t                          HoveredColumn           = INVALID_INDEX;
    bool                            SortAscending           = true;
    bool                            ShowHeader              = true;
    bool                            ShowColumnSeparators    = true;
    bool                            IsEnabled               = true;
};

struct PColumnViewStyleMetrics
{
    PRect FrameInsets;
    PRect CellPadding = PRect(6.0f, 3.0f, 6.0f, 3.0f);
    float HeaderHeight = 24.0f;
    float RowSpacing = 0.0f;
};
