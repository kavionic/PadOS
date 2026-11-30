// This file is part of PadOS.
//
// Copyright (c) 2026 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////

#include <algorithm>

#include <Kernel/Drivers/Video/KDisplayBrushSampler.h>
#include <System/ExceptionHandling.h>

namespace kernel
{

struct KBrushAxisSample
{
    int32_t First;
    int32_t Second;
    uint32_t Fraction;
};

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

static float GetBrushCoordinate(const KDisplayBrushAxisMapping& mapping, int32_t position)
{
    return float(mapping.SourceStart) + (float(position - mapping.DestinationStart) + 0.5f) * mapping.Scale - 0.5f;
}

///////////////////////////////////////////////////////////////////////////////
/// Use the sampling expression itself so boundary rounding agrees with partial
/// redraws. This search runs during preparation, never in a pixel loop.
///
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

static int32_t FindBrushAxisBoundary(const KDisplayBrushAxisMapping& mapping, int32_t boundary)
{
    if (GetBrushCoordinate(mapping, mapping.DestinationStart) >= float(boundary)) {
        return mapping.DestinationStart;
    }
    if (GetBrushCoordinate(mapping, mapping.DestinationEnd - 1) < float(boundary)) {
        return mapping.DestinationEnd;
    }
    int32_t first = mapping.DestinationStart;
    int32_t last = mapping.DestinationEnd;
    while (first < last)
    {
        const int32_t middle = first + (last - first) / 2;
        if (GetBrushCoordinate(mapping, middle) < float(boundary)) {
            first = middle + 1;
        } else {
            last = middle;
        }
    }
    return first;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

static KDisplayBrushAxisMapping MakeBrushAxisMapping(
    int32_t destinationStart,
    int32_t destinationSize,
    int32_t sourceStart,
    int32_t sourceSize,
    int32_t bitmapSize)
{
    KDisplayBrushAxisMapping mapping
    {
        (destinationSize > 0) ? float(sourceSize) / float(destinationSize) : 0.0f,
        destinationStart, destinationStart + destinationSize, sourceStart,
        std::max<int32_t>(sourceStart, 0), std::min(sourceStart + sourceSize - 1, bitmapSize - 1),
        destinationStart, destinationStart, sourceSize == destinationSize
    };
    if (destinationSize > 0)
    {
        mapping.InteriorStart = FindBrushAxisBoundary(mapping, mapping.SampleMinimum);
        mapping.InteriorEnd = FindBrushAxisBoundary(mapping, mapping.SampleMaximum);
    }
    return mapping;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

static KBrushAxisSample GetBrushRowSample(const KDisplayBrushAxisMapping& mapping, int32_t position)
{
    const float clamped = std::clamp(GetBrushCoordinate(mapping, position), float(mapping.SampleMinimum), float(mapping.SampleMaximum));
    const int32_t first = int32_t(clamped);
    return {first, std::min(first + 1, mapping.SampleMaximum), uint32_t((clamped - float(first)) * 256.0f)};
}

///////////////////////////////////////////////////////////////////////////////
/// Prepare every slice's stretch or tile mapping once. Repetition is split into
/// contiguous runs, preserving the existing direct and bilinear inner loops.
///
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

KDisplayBrushSampler::KDisplayBrushSampler(const PDisplayBrushLayer& layer) : m_Layer(layer)
{
    if (layer.Data.Style != PBrushStyle::TexturePattern) {
        return;
    }
    const PImageDescription& image = layer.Image;
    const PIRect& source = image.SourceRect;
    const PRect& slice = image.SliceRect;
    const PIPoint size = PBrushUtils::TileSize(layer.Data, layer.Image, layer.ReferenceSize);
    m_Layer.Bounds = PIRect(layer.Bounds.TopLeft(), layer.Bounds.TopLeft() + size);
    m_DirectBitmap = slice == PRect(source) && size == source.Size()
        && (!image.Tiling.Has(PImageTilingFlag::CenterHorizontal) || layer.Data.Scale.x == 1.0f)
        && (!image.Tiling.Has(PImageTilingFlag::CenterVertical) || layer.Data.Scale.y == 1.0f)
        && (source & PIRect(PIPoint(0, 0), layer.Bitmap.Size)) == source;
    if (m_DirectBitmap) {
        return;
    }
    const PPoint layoutSize = PBrushUtils::LayoutSize(layer.Data, layer.Image, size);
    const std::array<int32_t, 4> sourceHorizontal = PImageUtils::SourceAxis(source.left, source.right, slice.left, slice.right);
    const std::array<int32_t, 4> sourceVertical = PImageUtils::SourceAxis(source.top, source.bottom, slice.top, slice.bottom);
    m_HorizontalBoundaries = PImageUtils::LayoutAxis(
        layoutSize.x,
        size.x,
        int32_t(slice.left) - source.left,
        source.right - int32_t(slice.right));
    m_VerticalBoundaries = PImageUtils::LayoutAxis(
        layoutSize.y,
        size.y,
        int32_t(slice.top) - source.top,
        source.bottom - int32_t(slice.bottom));
    for (size_t index = 0; index < m_Slices.size(); ++index)
    {
        const size_t column = index % 3;
        const size_t row = index / 3;
        KDisplayBrushSlice& mapping = m_Slices[index];
        mapping.Bounds = PIRect(
            m_HorizontalBoundaries[column],
            m_VerticalBoundaries[row],
            m_HorizontalBoundaries[column + 1],
            m_VerticalBoundaries[row + 1]);
        if (!mapping.Bounds.IsValid()) {
            continue;
        }
        const int32_t sourceWidth = sourceHorizontal[column + 1] - sourceHorizontal[column];
        const int32_t sourceHeight = sourceVertical[row + 1] - sourceVertical[row];
        const bool tileHorizontal = PImageUtils::TileHorizontal(image.Tiling, row, column);
        const bool tileVertical = PImageUtils::TileVertical(image.Tiling, row, column);
        if (tileHorizontal) {
            mapping.Repeat.x = std::max<int32_t>(1, int32_t(std::round(float(sourceWidth) * layer.Data.Scale.x)));
        }
        if (tileVertical) {
            mapping.Repeat.y = std::max<int32_t>(1, int32_t(std::round(float(sourceHeight) * layer.Data.Scale.y)));
        }
        mapping.Horizontal = MakeBrushAxisMapping(
            mapping.Bounds.left,
            tileHorizontal ? mapping.Repeat.x : mapping.Bounds.Width(),
            sourceHorizontal[column],
            sourceWidth,
            layer.Bitmap.Size.x);
        mapping.Vertical = MakeBrushAxisMapping(
            mapping.Bounds.top,
            tileVertical ? mapping.Repeat.y : mapping.Bounds.Height(),
            sourceVertical[row],
            sourceHeight,
            layer.Bitmap.Size.y);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// Prepare one contiguous sampling run without reading its interior pixels.
/// Clamped runs reuse one sample; direct runs preserve the source format.
/// 
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

KDisplayBrushSampleRun KDisplayBrushSampler::PrepareRun(int32_t x, int32_t y, size_t count) const
{
    KDisplayBrushSampleRun run;
    run.Count = count;
    if (m_Layer.Data.Style == PBrushStyle::None || count == 0)
    {
        run.Color = PColor(0, 0, 0, 0);
        return run;
    }
    if (m_Layer.Data.Style == PBrushStyle::SolidPattern)
    {
        run.Color = m_Layer.Data.Color;
        return run;
    }
    run.ColorSpace = m_Layer.Bitmap.ColorSpace;
    if (run.ColorSpace != PEColorSpace::RGB16 && run.ColorSpace != PEColorSpace::RGB32 && run.ColorSpace != PEColorSpace::RGBA32) {
        PERROR_THROW_CODE(PErrorCode::INVAL);
    }
    run.Constant = false;
    if (m_DirectBitmap)
    {
        const PIRect& source = m_Layer.Image.SourceRect;
        const int32_t sourceY = source.top + PBrushUtils::WrapCoordinate(y - m_Layer.Bounds.top, source.Height());
        const int32_t sourceX = source.left + PBrushUtils::WrapCoordinate(x - m_Layer.Bounds.left, source.Width());
        run.Count = std::min(count, size_t(source.right - sourceX));
        run.FirstRow = m_Layer.Bitmap.Raster + size_t(sourceY) * m_Layer.Bitmap.BytesPerLine;
        run.SourceStart = sourceX;
        run.PreserveTransparentRGB = true;
        return run;
    }
    const PIRect& bounds = m_Layer.Bounds;
    const int32_t localY = PBrushUtils::WrapCoordinate(y - bounds.top, bounds.Height());
    const int32_t localX = PBrushUtils::WrapCoordinate(x - bounds.left, bounds.Width());
    size_t row = 0;
    while (row < 2 && localY >= m_VerticalBoundaries[row + 1]) {
        ++row;
    }
    size_t column = 0;
    while (column < 2 && localX >= m_HorizontalBoundaries[column + 1]) {
        ++column;
    }
    const size_t index = row * 3 + column;
    const KDisplayBrushSlice& mapping = m_Slices[index];
    int32_t sampleX = localX;
    int32_t sampleY = localY;
    run.Count = std::min(count, size_t(mapping.Bounds.right - localX));
    if (mapping.Repeat.x > 0)
    {
        sampleX = mapping.Bounds.left + (localX - mapping.Bounds.left) % mapping.Repeat.x;
        run.Count = std::min(run.Count, size_t(mapping.Horizontal.DestinationEnd - sampleX));
    }
    if (mapping.Repeat.y > 0) {
        sampleY = mapping.Bounds.top + (localY - mapping.Bounds.top) % mapping.Repeat.y;
    }
    const KBrushAxisSample vertical = GetBrushRowSample(mapping.Vertical, sampleY);
    run.FirstRow = m_Layer.Bitmap.Raster + size_t(vertical.First) * m_Layer.Bitmap.BytesPerLine;
    run.SecondRow = m_Layer.Bitmap.Raster + size_t(vertical.Second) * m_Layer.Bitmap.BytesPerLine;
    run.TopWeight = 256 - vertical.Fraction;
    run.BottomWeight = vertical.Fraction;
    const PImageDescription& image = m_Layer.Image;
    if (run.ColorSpace == PEColorSpace::RGBA32 && (image.IsOpaque || (image.OpaqueSlices & (0x01 << index)) != 0)) {
        run.ColorSpace = PEColorSpace::RGB32;
    }
    const KDisplayBrushAxisMapping& horizontal = mapping.Horizontal;
    if (sampleX < horizontal.InteriorStart)
    {
        run.Count = std::min(run.Count, size_t(horizontal.InteriorStart - sampleX));
        run.SourceStart = horizontal.SampleMinimum;
        run.Color = run.ReadPixel(0);
        run.Constant = true;
    }
    else if (sampleX >= horizontal.InteriorEnd)
    {
        run.SourceStart = horizontal.SampleMaximum;
        run.Color = run.ReadPixel(0);
        run.Constant = true;
    }
    else
    {
        run.Count = std::min(run.Count, size_t(horizontal.InteriorEnd - sampleX));
        run.SourceStart = horizontal.SourceStart;
        run.Position = sampleX - horizontal.DestinationStart;
        run.Scale = horizontal.Scale;
        run.Direct = horizontal.Direct;
    }
    return run;
}

///////////////////////////////////////////////////////////////////////////////
/// Keep format selection outside the pixel loop for buffered consumers.
/// 
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

template<PEColorSpace TColorSpace, bool TDirect, bool TVertical>
static void ReadBrushSampleRun(const KDisplayBrushSampleRun& run, std::span<PColor> pixels)
{
    for (size_t index = 0; index < pixels.size(); ++index) {
        pixels[index] = run.ReadPixel<TColorSpace, TDirect, TVertical>(index);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

template<PEColorSpace TColorSpace>
static void ReadBrushSampleRun(const KDisplayBrushSampleRun& run, std::span<PColor> pixels)
{
    if (run.Direct)
    {
        if (run.BottomWeight == 0) {
            ReadBrushSampleRun<TColorSpace, true, false>(run, pixels);
        } else {
            ReadBrushSampleRun<TColorSpace, true, true>(run, pixels);
        }
    }
    else
    {
        if (run.BottomWeight == 0) {
            ReadBrushSampleRun<TColorSpace, false, false>(run, pixels);
        } else {
            ReadBrushSampleRun<TColorSpace, false, true>(run, pixels);
        }
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void KDisplayBrushSampler::SampleSpan(int32_t x, int32_t y, std::span<PColor> pixels) const
{
    while (!pixels.empty())
    {
        const KDisplayBrushSampleRun run = PrepareRun(x, y, pixels.size());
        const std::span<PColor> output = pixels.first(run.Count);
        if (run.Constant)
        {
            std::fill(output.begin(), output.end(), run.Color);
        }
        else
        {
            switch (run.ColorSpace)
            {
                case PEColorSpace::RGB16:
                    ReadBrushSampleRun<PEColorSpace::RGB16>(run, output);
                    break;
                case PEColorSpace::RGB32:
                    ReadBrushSampleRun<PEColorSpace::RGB32>(run, output);
                    break;
                default:
                    ReadBrushSampleRun<PEColorSpace::RGBA32>(run, output);
                    break;
            }
        }
        pixels = pixels.subspan(run.Count);
        x += int32_t(run.Count);
    }
}

} // namespace kernel
