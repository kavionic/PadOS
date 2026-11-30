// This file is part of PadOS.
//
// Copyright (c) 2026 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////

#pragma once

#include <type_traits>

#include <stddef.h>
#include <stdint.h>

#include <GUI/Color.h>
#include <GUI/GUIDefines.h>

namespace kernel
{

// A run stays within one tile, slice, and horizontal sampling mode. Preparation
// resolves its rows and vertical weights; reads retain absolute coordinates so
// splitting a draw into clips does not change floating-point rounding.
struct KDisplayBrushSampleRun
{
    inline PColor ReadPixel(size_t offset) const
    {
        if (Constant) {
            return Color;
        }
        switch (ColorSpace)
        {
            case PEColorSpace::RGB16:
                return ReadPixel<PEColorSpace::RGB16>(offset);
            case PEColorSpace::RGB32:
                return ReadPixel<PEColorSpace::RGB32>(offset);
            default:
                return ReadPixel<PEColorSpace::RGBA32>(offset);
        }
    }

    template<PEColorSpace TColorSpace>
    inline PColor ReadPixel(size_t offset) const
    {
        if (Constant) {
            return Color;
        }
        if (Direct)
        {
            if (BottomWeight == 0) {
                return ReadPixel<TColorSpace, true, false>(offset);
            } else {
                return ReadPixel<TColorSpace, true, true>(offset);
            }
        }
        else
        {
            if (BottomWeight == 0) {
                return ReadPixel<TColorSpace, false, false>(offset);
            } else {
                return ReadPixel<TColorSpace, false, true>(offset);
            }
        }
    }

    // Nonconstant runs can dispatch their sampling mode before a pixel loop.
    template<PEColorSpace TColorSpace, bool TDirect, bool TVertical>
    inline PColor ReadPixel(size_t offset) const
    {
        const RasterPixel<TColorSpace>* firstRow = reinterpret_cast<const RasterPixel<TColorSpace>*>(FirstRow);
        const RasterPixel<TColorSpace>* secondRow = reinterpret_cast<const RasterPixel<TColorSpace>*>(SecondRow);
        if constexpr (TDirect)
        {
            const int32_t sourceX = SourceStart + Position + int32_t(offset);
            const PColor first = ReadRasterPixel<TColorSpace>(firstRow[sourceX]);
            if constexpr (TVertical) {
                return FilterPair<TColorSpace>(first, ReadRasterPixel<TColorSpace>(secondRow[sourceX]), TopWeight, BottomWeight);
            }
            return (PreserveTransparentRGB || first.GetAlpha() != 0) ? first : PColor(0, 0, 0, 0);
        }
        const float coordinate = float(SourceStart) + (float(Position + int32_t(offset)) + 0.5f) * Scale - 0.5f;
        const int32_t sourceX = int32_t(coordinate);
        const uint32_t fraction = uint32_t((coordinate - float(sourceX)) * 256.0f);
        const PColor first = ReadRasterPixel<TColorSpace>(firstRow[sourceX]);
        const PColor second = ReadRasterPixel<TColorSpace>(firstRow[sourceX + 1]);
        if constexpr (TVertical)
        {
            return FilterQuad<TColorSpace>(
                first,
                second,
                ReadRasterPixel<TColorSpace>(secondRow[sourceX]),
                ReadRasterPixel<TColorSpace>(secondRow[sourceX + 1]),
                fraction,
                TopWeight,
                BottomWeight);
        }
        return FilterPair<TColorSpace>(first, second, 256 - fraction, fraction);
    }

    size_t          Count = 0;
    const uint8_t*  FirstRow = nullptr;
    const uint8_t*  SecondRow = nullptr;
    PColor          Color;
    int32_t         SourceStart = 0;
    int32_t         Position = 0;
    float           Scale = 1.0f;
    uint32_t        TopWeight = 256;
    uint32_t        BottomWeight = 0;
    PEColorSpace    ColorSpace = PEColorSpace::RGBA32;
    bool            Constant = true;
    bool            Direct = true;
    bool            PreserveTransparentRGB = false;

private:
    template<PEColorSpace TColorSpace>
    using RasterPixel = std::conditional_t<TColorSpace == PEColorSpace::RGB16, uint16_t, uint32_t>;

    template<PEColorSpace TColorSpace>
    static inline PALWAYS_INLINE PColor ReadRasterPixel(RasterPixel<TColorSpace> pixel)
    {
        if constexpr (TColorSpace == PEColorSpace::RGB16) {
            return PColor::FromRGB16(pixel);
        } else if constexpr (TColorSpace == PEColorSpace::RGB32) {
            return PColor::FromRGB32(pixel);
        } else {
            return PColor::FromRGB32A(pixel);
        }
    }

    template<PEColorSpace TColorSpace, uint32_t TWeightBits>
    static inline PALWAYS_INLINE PColor FinishSample(uint32_t red, uint32_t green, uint32_t blue, uint32_t alpha)
    {
        constexpr uint32_t ROUNDING = uint32_t(1) << (TWeightBits - 1);
        if constexpr (TColorSpace != PEColorSpace::RGBA32)
        {
            return PColor(uint8_t((red + ROUNDING) >> TWeightBits), uint8_t((green + ROUNDING) >> TWeightBits), uint8_t((blue + ROUNDING) >> TWeightBits));
        }
        else
        {
            if (alpha == 0) {
                return PColor(0, 0, 0, 0);
            }
            return PColor(
                uint8_t((red + alpha / 2) / alpha),
                uint8_t((green + alpha / 2) / alpha),
                uint8_t((blue + alpha / 2) / alpha),
                uint8_t((alpha + ROUNDING) >> TWeightBits));
        }
    }

    template<PEColorSpace TColorSpace>
    static inline PALWAYS_INLINE PColor FilterPair(PColor first, PColor second, uint32_t firstWeight, uint32_t secondWeight)
    {
        uint32_t alpha = 0;
        if constexpr (TColorSpace == PEColorSpace::RGBA32)
        {
            firstWeight *= first.GetAlpha();
            secondWeight *= second.GetAlpha();
            alpha = firstWeight + secondWeight;
        }
        return FinishSample<TColorSpace, 8>(
            firstWeight * first.GetRed() + secondWeight * second.GetRed(),
            firstWeight * first.GetGreen() + secondWeight * second.GetGreen(),
            firstWeight * first.GetBlue() + secondWeight * second.GetBlue(),
            alpha);
    }

    template<PEColorSpace TColorSpace>
    static inline PALWAYS_INLINE PColor FilterQuad(
        PColor topLeft,
        PColor topRight,
        PColor bottomLeft,
        PColor bottomRight,
        uint32_t horizontal,
        uint32_t topWeight,
        uint32_t bottomWeight)
    {
        const uint32_t inverse = 256 - horizontal;
        uint32_t topLeftWeight = inverse * topWeight;
        uint32_t topRightWeight = horizontal * topWeight;
        uint32_t bottomLeftWeight = inverse * bottomWeight;
        uint32_t bottomRightWeight = horizontal * bottomWeight;
        uint32_t alpha = 0;
        if constexpr (TColorSpace == PEColorSpace::RGBA32)
        {
            topLeftWeight *= topLeft.GetAlpha();
            topRightWeight *= topRight.GetAlpha();
            bottomLeftWeight *= bottomLeft.GetAlpha();
            bottomRightWeight *= bottomRight.GetAlpha();
            alpha = topLeftWeight + topRightWeight + bottomLeftWeight + bottomRightWeight;
        }
        return FinishSample<TColorSpace, 16>(
            topLeftWeight * topLeft.GetRed() + topRightWeight * topRight.GetRed()
                + bottomLeftWeight * bottomLeft.GetRed() + bottomRightWeight * bottomRight.GetRed(),
            topLeftWeight * topLeft.GetGreen() + topRightWeight * topRight.GetGreen()
                + bottomLeftWeight * bottomLeft.GetGreen() + bottomRightWeight * bottomRight.GetGreen(),
            topLeftWeight * topLeft.GetBlue() + topRightWeight * topRight.GetBlue()
                + bottomLeftWeight * bottomLeft.GetBlue() + bottomRightWeight * bottomRight.GetBlue(),
            alpha);
    }
};

} // namespace kernel
