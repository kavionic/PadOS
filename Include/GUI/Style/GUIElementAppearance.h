// This file is part of PadOS.
//
// Copyright (c) 2026 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////

#pragma once

#include <GUI/Brush.h>
#include <GUI/Style/GUIElement.h>

struct PGUIElementAppearance
{
    // Bind at the target bounds' origin before child views repaint.
    PBrush Background;
    PColor Foreground;
    // Space reserved for the frame and padding; independent of interaction state.
    PRect ContentInsets;
};
