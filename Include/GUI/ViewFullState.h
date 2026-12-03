// This file is part of PadOS.
//
// Copyright (c) 2026 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////

#pragma once

#include <vector>

#include <GUI/BrushTypes.h>
#include <GUI/ColorTransform.h>
#include <GUI/GUIDefines.h>
#include <GUI/Region.h>
#include <Math/Point.h>
#include <Math/Rect.h>
#include <System/Types.h>
#include <Utils/String.h>

// Server-facing state uses server-relative geometry, application-owned resource
// handles, and effective color transforms resolved through the client hierarchy.
struct PViewFullState
{
    bool operator==(const PViewFullState&) const = default;

    PString             Name;
    std::vector<float>  DashPattern;
    PRegion             DrawingRegion;
    PRegion             ShapeRegion;
    PRect               Frame;
    PPoint              ScrollOffset;
    PPoint              PenPosition;
    PPoint              BackgroundBrushOrigin;
    PPoint              DrawingBrushOrigin;
    PColorTransform     ColorTransform;
    PColorTransform     DrawingBrushColorTransform;
    PColorTransform     BackgroundColorTransform;
    PBrushData          BackgroundBrush;
    PBrushData          DrawingBrush;
    PViewFlags          Flags = PViewFlags::zero;
    PColor              FgColor = PColor::FromRGB32A(0, 0, 0);
    handle_id           FontHandle = INVALID_HANDLE;
    float               PenWidth = 1.0f;
    float               MiterLimit = 4.0f;
    float               DashOffset = 0.0f;
    PViewHitMode        HitMode = PViewHitMode::HitTest;
    PFocusKeyboardMode  FocusKeyboardMode = PFocusKeyboardMode::None;
    PDrawingMode        DrawingMode = PDrawingMode::Copy;
    PCapStyle           CapStyle = PCapStyle::Flat;
    PJointStyle         JointStyle = PJointStyle::Bevel;
    bool                IsVisible = true;
    // An enabled empty region excludes everything; an absent region is unconstrained.
    bool                HasDrawingRegion = false;
    bool                HasShapeRegion = false;
};
