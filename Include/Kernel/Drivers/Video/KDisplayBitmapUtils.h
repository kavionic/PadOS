// This file is part of PadOS.
//
// Copyright (c) 2026 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////

#pragma once

#include <Kernel/Drivers/Video/KDisplayDriver.h>

namespace kernel::KDisplayBitmapUtils
{

///////////////////////////////////////////////////////////////////////////////
/// Decode source pixels before transforming their colors. Transparency keys
/// remain source properties and must not change when a transform changes RGB.
///////////////////////////////////////////////////////////////////////////////

template<PEColorSpace TColorSpace>
inline PALWAYS_INLINE PColor ReadPixel(const PDisplayBitmap& bitmap, int32_t x, int32_t y, PColor foreground, PDrawingMode mode)
{
    const uint8_t* row = bitmap.Raster + size_t(y) * bitmap.BytesPerLine;
    if constexpr (TColorSpace == PEColorSpace::MONO1)
    {
        const uint32_t word = reinterpret_cast<const uint32_t*>(row)[x / 32];
        return ((word & (0x80000000U >> (x & 31))) != 0) ? foreground : PColor(0, 0, 0, 0);
    }
    else if constexpr (TColorSpace == PEColorSpace::CMAP8)
    {
        const uint8_t index = row[x];
        const PColor color = KDisplayDriver::GetPaletteEntry(index);
        return (mode == PDrawingMode::Overlay && index == PTransparentColors::CMAP8) ? PColor(0, 0, 0, 0) : PColor::FromRGB32(color.GetColor32());
    }
    else if constexpr (TColorSpace == PEColorSpace::RGB15)
    {
        return PColor::FromRGB15(reinterpret_cast<const uint16_t*>(row)[x]);
    }
    else if constexpr (TColorSpace == PEColorSpace::RGB16)
    {
        const uint16_t pixel = reinterpret_cast<const uint16_t*>(row)[x];
        return (mode == PDrawingMode::Overlay && pixel == PTransparentColors::RGB16) ? PColor(0, 0, 0, 0) : PColor::FromRGB16(pixel);
    }
    else if constexpr (TColorSpace == PEColorSpace::RGB32)
    {
        const uint32_t pixel = reinterpret_cast<const uint32_t*>(row)[x];
        if (mode == PDrawingMode::Overlay && pixel == PTransparentColors::RGB32) {
            return PColor(0, 0, 0, 0);
        }
        return (mode == PDrawingMode::Blend) ? PColor::FromRGB32A(pixel) : PColor::FromRGB32(pixel);
    }
    else
    {
        return PColor::FromRGB32A(reinterpret_cast<const uint32_t*>(row)[x]);
    }
}

} // namespace kernel::KDisplayBitmapUtils
