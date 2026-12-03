// This file is part of PadOS.
//
// Copyright (c) 2026 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////

#pragma once

#include <ApplicationServer/RegionProtocol.h>
#include <GUI/ViewFullState.h>
#include <RPC/ArgumentSerializer.h>

template<>
struct PArgumentPacker<PViewFullState>
{
    using Fields = PArgumentSerializer<
        void,
        const PString&,
        const std::vector<float>&,
        const PRegion&,
        const PRegion&,
        const PRect&,
        const PPoint&,
        const PPoint&,
        const PPoint&,
        const PPoint&,
        const PColorTransform&,
        const PColorTransform&,
        const PColorTransform&,
        const PBrushData&,
        const PBrushData&,
        PViewFlags,
        PColor,
        handle_id,
        float,
        float,
        float,
        PViewHitMode,
        PFocusKeyboardMode,
        PDrawingMode,
        PCapStyle,
        PJointStyle,
        bool,
        bool,
        bool>;

    static size_t GetSize(const PViewFullState& state) noexcept
    {
        return Fields::GetSize(
            state.Name,
            state.DashPattern,
            state.DrawingRegion,
            state.ShapeRegion,
            state.Frame,
            state.ScrollOffset,
            state.PenPosition,
            state.BackgroundBrushOrigin,
            state.DrawingBrushOrigin,
            state.ColorTransform,
            state.DrawingBrushColorTransform,
            state.BackgroundColorTransform,
            state.BackgroundBrush,
            state.DrawingBrush,
            state.Flags,
            state.FgColor,
            state.FontHandle,
            state.PenWidth,
            state.MiterLimit,
            state.DashOffset,
            state.HitMode,
            state.FocusKeyboardMode,
            state.DrawingMode,
            state.CapStyle,
            state.JointStyle,
            state.IsVisible,
            state.HasDrawingRegion,
            state.HasShapeRegion);
    }

    static ssize_t Write(const PViewFullState& state, void* buffer, size_t length)
    {
        return Fields::WriteArg(
            buffer,
            length,
            state.Name,
            state.DashPattern,
            state.DrawingRegion,
            state.ShapeRegion,
            state.Frame,
            state.ScrollOffset,
            state.PenPosition,
            state.BackgroundBrushOrigin,
            state.DrawingBrushOrigin,
            state.ColorTransform,
            state.DrawingBrushColorTransform,
            state.BackgroundColorTransform,
            state.BackgroundBrush,
            state.DrawingBrush,
            state.Flags,
            state.FgColor,
            state.FontHandle,
            state.PenWidth,
            state.MiterLimit,
            state.DashOffset,
            state.HitMode,
            state.FocusKeyboardMode,
            state.DrawingMode,
            state.CapStyle,
            state.JointStyle,
            state.IsVisible,
            state.HasDrawingRegion,
            state.HasShapeRegion);
    }

    static ssize_t Read(const void* buffer, size_t length, PViewFullState* state)
    {
        const uint8_t* source = static_cast<const uint8_t*>(buffer);
        size_t offset = 0;
        const auto readField = [source, length, &offset]<typename TField>(TField& field)
        {
            const ssize_t size = PArgumentPacker<TField>::Read(source + offset, length - offset, &field);
            if (size < 0 || align_argument_size(size_t(size)) > length - offset) {
                return false;
            }
            offset += align_argument_size(size_t(size));
            return true;
        };
        if (!readField(state->Name) || !readField(state->DashPattern) || !readField(state->DrawingRegion) || !readField(state->ShapeRegion)
            || !readField(state->Frame) || !readField(state->ScrollOffset) || !readField(state->PenPosition) || !readField(state->BackgroundBrushOrigin)
            || !readField(state->DrawingBrushOrigin) || !readField(state->ColorTransform) || !readField(state->DrawingBrushColorTransform)
            || !readField(state->BackgroundColorTransform) || !readField(state->BackgroundBrush) || !readField(state->DrawingBrush)
            || !readField(state->Flags) || !readField(state->FgColor) || !readField(state->FontHandle) || !readField(state->PenWidth)
            || !readField(state->MiterLimit) || !readField(state->DashOffset) || !readField(state->HitMode) || !readField(state->FocusKeyboardMode)
            || !readField(state->DrawingMode) || !readField(state->CapStyle) || !readField(state->JointStyle) || !readField(state->IsVisible)
            || !readField(state->HasDrawingRegion) || !readField(state->HasShapeRegion)) {
            return -1;
        }
        return ssize_t(offset);
    }
};
