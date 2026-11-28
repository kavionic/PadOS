// This file is part of PadOS.
//
// Copyright (c) 2026 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////

#pragma once

#include <Utils/EnumBitmask.h>

enum class PGUIElementID : uint8_t
{
    Panel,
    Item,
    Count
};

enum class PGUIElementState : uint8_t
{
    Selected = 0x01,
    Hovered = 0x02,
    Pressed = 0x04
};

PDEFINE_ENUM_BITMASK(PGUIElementStates, PGUIElementState);
