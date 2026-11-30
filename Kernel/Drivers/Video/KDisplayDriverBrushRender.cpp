// This file is part of PadOS.
//
// Copyright (c) 2026 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////

#include <algorithm>
#include <Kernel/Drivers/Video/BlitterUtils.h>
#include <Kernel/Drivers/Video/KDisplayBitmapUtils.h>
#include <Kernel/Drivers/Video/KDisplayDriver.h>
#include <System/ExceptionHandling.h>

namespace kernel
{

///////////////////////////////////////////////////////////////////////////////
/// Resolve source keys before RGB transforms; alpha remains a source property.
///
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

static inline PColor PrepareBitmapSample(PColor source, PDrawingMode mode, const PColorTransform* colorTransform, bool colorKeyed)
{
    if (colorKeyed && source.GetColor16() == PTransparentColors::RGB16) {
        return PColor(0, 0, 0, 0);
    }
    if (mode == PDrawingMode::Overlay && source.GetAlpha() == 0) {
        return (colorTransform != nullptr) ? source : PColor(0, 0, 0, 0);
    }
    return (colorTransform != nullptr) ? colorTransform->Transform(source) : source;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

static inline PColor CompositeBitmapSample(PColor source, PColor background, PDrawingMode mode)
{
    return (mode == PDrawingMode::Overlay && source.GetAlpha() == 0) ? source : KDisplayBrush::Composite(source, background);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

template<PEColorSpace TColorSpace>
static void ReadTransformSourceSpan(
    const PDisplayBitmap& bitmap,
    int32_t x,
    int32_t y,
    std::span<PColor> pixels,
    PColor background,
    PColor foreground,
    PDrawingMode mode,
    const PColorTransform& colorTransform,
    bool compositeBackground,
    bool hasBrush)
{
    for (PColor& pixel : pixels)
    {
        const PColor source = KDisplayBitmapUtils::ReadPixel<TColorSpace>(bitmap, x++, y, foreground, mode);
        if (compositeBackground) {
            pixel = CompositeBitmapSample(PrepareBitmapSample(source, mode, &colorTransform, false), hasBrush ? pixel : background, mode);
        } else {
            pixel = colorTransform.Transform(source);
        }
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

static void ReadTransformSourceSpan(
    const PDisplayBitmap& bitmap,
    int32_t x,
    int32_t y,
    std::span<PColor> pixels,
    PColor background,
    PColor foreground,
    PDrawingMode mode,
    const PColorTransform& colorTransform,
    bool compositeBackground,
    bool hasBrush)
{
    switch (bitmap.ColorSpace)
    {
        case PEColorSpace::MONO1:
            ReadTransformSourceSpan<PEColorSpace::MONO1>(bitmap, x, y, pixels, background, foreground, mode, colorTransform, compositeBackground, hasBrush);
            break;
        case PEColorSpace::CMAP8:
            ReadTransformSourceSpan<PEColorSpace::CMAP8>(bitmap, x, y, pixels, background, foreground, mode, colorTransform, compositeBackground, hasBrush);
            break;
        case PEColorSpace::RGB15:
        case PEColorSpace::RGBA15:
            ReadTransformSourceSpan<PEColorSpace::RGB15>(bitmap, x, y, pixels, background, foreground, mode, colorTransform, compositeBackground, hasBrush);
            break;
        case PEColorSpace::RGB16:
            ReadTransformSourceSpan<PEColorSpace::RGB16>(bitmap, x, y, pixels, background, foreground, mode, colorTransform, compositeBackground, hasBrush);
            break;
        case PEColorSpace::RGB32:
            ReadTransformSourceSpan<PEColorSpace::RGB32>(bitmap, x, y, pixels, background, foreground, mode, colorTransform, compositeBackground, hasBrush);
            break;
        case PEColorSpace::RGBA32:
            ReadTransformSourceSpan<PEColorSpace::RGBA32>(bitmap, x, y, pixels, background, foreground, mode, colorTransform, compositeBackground, hasBrush);
            break;
        default:
            PERROR_THROW_CODE(PErrorCode::NOSYS);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// Fuse source sampling with composition while keeping format and filtering
/// selection outside the pixel loop. The output already contains the background.
///
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

template<PEColorSpace TColorSpace, bool TDirect, bool TVertical>
static void CompositeBrushSampleRun(
    const KDisplayBrushSampleRun& run,
    std::span<PColor> pixels,
    PDrawingMode mode,
    const PColorTransform* colorTransform,
    bool colorKeyed)
{
    for (size_t index = 0; index < pixels.size(); ++index)
    {
        const PColor source = PrepareBitmapSample(run.ReadPixel<TColorSpace, TDirect, TVertical>(index), mode, colorTransform, colorKeyed);
        pixels[index] = CompositeBitmapSample(source, pixels[index], mode);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

template<PEColorSpace TColorSpace>
static void CompositeBrushSampleRun(
    const KDisplayBrushSampleRun& run,
    std::span<PColor> pixels,
    PDrawingMode mode,
    const PColorTransform* colorTransform,
    bool colorKeyed)
{
    if (run.Direct)
    {
        if (run.BottomWeight == 0) {
            CompositeBrushSampleRun<TColorSpace, true, false>(run, pixels, mode, colorTransform, colorKeyed);
        } else {
            CompositeBrushSampleRun<TColorSpace, true, true>(run, pixels, mode, colorTransform, colorKeyed);
        }
    }
    else
    {
        if (run.BottomWeight == 0) {
            CompositeBrushSampleRun<TColorSpace, false, false>(run, pixels, mode, colorTransform, colorKeyed);
        } else {
            CompositeBrushSampleRun<TColorSpace, false, true>(run, pixels, mode, colorTransform, colorKeyed);
        }
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

static void CompositeBrushBitmapSpan(
    const KDisplayBrushSampler& sampler,
    int32_t x,
    int32_t y,
    std::span<PColor> pixels,
    PDrawingMode mode,
    const PColorTransform* colorTransform,
    bool colorKeyed)
{
    while (!pixels.empty())
    {
        const KDisplayBrushSampleRun run = sampler.PrepareRun(x, y, pixels.size());
        const std::span<PColor> output = pixels.first(run.Count);
        if (run.Constant)
        {
            const PColor source = PrepareBitmapSample(run.Color, mode, colorTransform, colorKeyed);
            for (PColor& pixel : output) {
                pixel = CompositeBitmapSample(source, pixel, mode);
            }
        }
        else
        {
            switch (run.ColorSpace)
            {
                case PEColorSpace::RGB16:
                    CompositeBrushSampleRun<PEColorSpace::RGB16>(run, output, mode, colorTransform, colorKeyed);
                    break;
                case PEColorSpace::RGB32:
                    CompositeBrushSampleRun<PEColorSpace::RGB32>(run, output, mode, colorTransform, colorKeyed);
                    break;
                default:
                    CompositeBrushSampleRun<PEColorSpace::RGBA32>(run, output, mode, colorTransform, colorKeyed);
                    break;
            }
        }
        pixels = pixels.subspan(run.Count);
        x += int32_t(run.Count);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// RAM copies retain source alpha; blending reads the actual destination.
/// Resolved backgrounds and display transfers use already-composited blocks.
/// 
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

template<PEColorSpace TColorSpace>
static void WriteTransformedRAMPixels(PDisplayBitmap& bitmap, const PIRect& bounds, std::span<const PColor> pixels, PDrawingMode mode)
{
    uint8_t* row = bitmap.Raster + size_t(bounds.top) * bitmap.BytesPerLine;
    for (int32_t x = bounds.left; x < bounds.right; ++x)
    {
        PColor color = pixels[size_t(x - bounds.left)];
        if (mode != PDrawingMode::Copy && color.GetAlpha() == 0) {
            continue;
        }
        if (mode == PDrawingMode::Blend)
        {
            const PColor background = KDisplayBitmapUtils::ReadPixel<TColorSpace>(bitmap, x, bounds.top, PColor(), PDrawingMode::Copy);
            color = KDisplayBrush::Composite(color, background);
        }
        if constexpr (TColorSpace == PEColorSpace::RGB15) {
            reinterpret_cast<uint16_t*>(row)[x] = color.GetColor15();
        } else if constexpr (TColorSpace == PEColorSpace::RGB16) {
            reinterpret_cast<uint16_t*>(row)[x] = color.GetColor16();
        } else {
            reinterpret_cast<uint32_t*>(row)[x] = color.GetColor32();
        }
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

static void WriteTransformedRAMBlock(PDisplayBitmap& destination, const PIRect& bounds, std::span<const PColor> pixels, PDrawingMode mode)
{
    switch (destination.ColorSpace)
    {
        case PEColorSpace::RGB15:
        case PEColorSpace::RGBA15:
            WriteTransformedRAMPixels<PEColorSpace::RGB15>(destination, bounds, pixels, mode);
            break;
        case PEColorSpace::RGB16:
            WriteTransformedRAMPixels<PEColorSpace::RGB16>(destination, bounds, pixels, mode);
            break;
        case PEColorSpace::RGB32:
        case PEColorSpace::RGBA32:
            WriteTransformedRAMPixels<PEColorSpace::RGBA32>(destination, bounds, pixels, mode);
            break;
        default:
            PERROR_THROW_CODE(PErrorCode::NOSYS);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// Transform source colors in bounded blocks. Reverse overlapping RAM copies
/// before reading the next block, retaining the original source pixels.
/// 
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void KDisplayDriver::CopyRectTransformed(
    PDisplayBitmap* destination,
    PDisplayBitmap* source,
    PColor background,
    PColor foreground,
    const PIRect& sourceRect,
    const PIPoint& position,
    PDrawingMode mode,
    const PColorTransform& colorTransform)
{
    if (colorTransform.IsIdentity())
    {
        CopyRect(destination, source, background, foreground, sourceRect, position, mode);
        return;
    }
    if (mode != PDrawingMode::Copy && mode != PDrawingMode::Overlay && mode != PDrawingMode::Blend) {
        PERROR_THROW_CODE(PErrorCode::NOSYS);
    }
    if (source->VideoMemory) {
        PERROR_THROW_CODE(PErrorCode::NOSYS);
    }
    const PIRect sourceBounds = sourceRect & PIRect(PIPoint(0, 0), source->Size);
    const PIPoint offset = position - sourceRect.TopLeft();
    const PIRect bounds = (sourceBounds + offset) & PIRect(PIPoint(0, 0), destination->Size);
    if (!bounds.IsValid()) {
        return;
    }
    const bool reverse = source->Raster == destination->Raster && (offset.y > 0 || (offset.y == 0 && offset.x > 0));
    const bool hasBrush = !m_Brush.IsEmpty();
    const bool compositeBackground = destination->VideoMemory || source->ColorSpace == PEColorSpace::MONO1 || hasBrush;
    for (int32_t rowIndex = 0; rowIndex < bounds.Height(); ++rowIndex)
    {
        const int32_t y = reverse ? bounds.bottom - rowIndex - 1 : bounds.top + rowIndex;
        for (int32_t column = 0; column < bounds.Width();)
        {
            const int32_t width = std::min<int32_t>(bounds.Width() - column, int32_t(DISPLAY_BRUSH_BLOCK_PIXELS));
            const int32_t x = reverse ? bounds.right - column - width : bounds.left + column;
            const PIRect block(x, y, x + width, y + 1);
            const std::span<PColor> pixels = std::span(m_BrushPixels).first(size_t(width));
            if (hasBrush) {
                m_Brush.RenderSpan(x, y, pixels);
            }
            ReadTransformSourceSpan(*source, x - offset.x, y - offset.y, pixels, background, foreground, mode, colorTransform, compositeBackground, hasBrush);
            if (compositeBackground) {
                WriteBrushBlock(destination, block, pixels);
            } else {
                WriteTransformedRAMBlock(*destination, block, pixels, mode);
            }
            column += width;
        }
    }
}

///////////////////////////////////////////////////////////////////////////////
/// Retain each existing scaling convention: brush-backed drawing uses image
/// mapping, while a flat background uses the direct bilinear blitter.
/// 
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void KDisplayDriver::ScaleRectTransformed(
    PDisplayBitmap* destination,
    PDisplayBitmap* source,
    PColor background,
    PColor foreground,
    const PIRect& sourceOriginal,
    const PIRect& destinationOriginal,
    const PRect& sourceRect,
    const PIRect& destinationRect,
    PDrawingMode mode,
    const PColorTransform& colorTransform)
{
    if (colorTransform.IsIdentity())
    {
        ScaleRect(destination, source, background, foreground, sourceOriginal, destinationOriginal, sourceRect, destinationRect, mode);
        return;
    }
    if (mode != PDrawingMode::Copy && mode != PDrawingMode::Overlay && mode != PDrawingMode::Blend) {
        PERROR_THROW_CODE(PErrorCode::NOSYS);
    }
    if (source->VideoMemory) {
        PERROR_THROW_CODE(PErrorCode::NOSYS);
    }
    if (!sourceOriginal.IsValid() || !destinationOriginal.IsValid() || !destinationRect.IsValid()) {
        return;
    }
    if (!m_Brush.IsEmpty())
    {
        PDisplayBrushLayer layer;
        layer.Bitmap = *source;
        layer.Image.IsOpaque = source->ColorSpace != PEColorSpace::RGBA32;
        layer.Image.OpaqueSlices = 0;
        layer.Data.Type = PBrushType::Image;
        layer.Data.Style = PBrushStyle::TexturePattern;
        layer.Image.SourceRect = sourceOriginal;
        layer.Image.SliceRect = PRect(sourceOriginal);
        layer.Image.LayoutSize = PPoint(destinationOriginal.Size());
        layer.Bounds = destinationOriginal;
        DrawTransformedBrushBitmap(destination, layer, destinationRect, mode, colorTransform);
        return;
    }
    const PIRect sourceBounds = sourceOriginal & PIRect(PIPoint(0, 0), source->Size);
    if (!sourceBounds.IsValid()) {
        return;
    }
    const PIRect clipped = destinationRect & PIRect(PIPoint(0, 0), destination->Size);
    if (!clipped.IsValid()) {
        return;
    }
    const float scaleX = float(sourceOriginal.Width() - 1) / float(destinationOriginal.Width());
    const float scaleY = float(sourceOriginal.Height() - 1) / float(destinationOriginal.Height());
    const PRect clippedSource(
        sourceRect.left + float(clipped.left - destinationRect.left) * scaleX,
        sourceRect.top + float(clipped.top - destinationRect.top) * scaleY,
        sourceRect.right + float(clipped.right - destinationRect.right) * scaleX,
        sourceRect.bottom + float(clipped.bottom - destinationRect.bottom) * scaleY);
    // Direct scaling uses a sampled RGB565 key, including RGB32 sources.
    const bool colorKeyed = mode == PDrawingMode::Overlay && source->ColorSpace != PEColorSpace::RGBA32;
    size_t count = 0;
    int32_t blockLeft = clipped.left;
    auto writePixel = [this, destination, background, mode, colorKeyed, &colorTransform, &count, &blockLeft, &clipped](
        int32_t x,
        int32_t y,
        PColor pixel)
    {
        const PColor source = PrepareBitmapSample(pixel, mode, &colorTransform, colorKeyed);
        m_BrushPixels[count++] = CompositeBitmapSample(source, background, mode);
        if (count == m_BrushPixels.size() || x == clipped.right - 1)
        {
            const PIRect block(blockLeft, y, x + 1, y + 1);
            WriteBrushBlock(destination, block, std::span(m_BrushPixels).first(count));
            count = 0;
            blockLeft = (x == clipped.right - 1) ? clipped.left : x + 1;
        }
    };
    switch (source->ColorSpace)
    {
        case PEColorSpace::RGB16:
        {
            auto readPixel = [source](int32_t x, int32_t y)
            {
                return KDisplayBitmapUtils::ReadPixel<PEColorSpace::RGB16>(*source, x, y, PColor(), PDrawingMode::Copy);
            };
            PBlitterUtils::ScaleBitmapBilinear(readPixel, writePixel, sourceOriginal, destinationOriginal, clippedSource, clipped, sourceBounds);
            break;
        }
        case PEColorSpace::RGB32:
        case PEColorSpace::RGBA32:
        {
            auto readPixel = [source](int32_t x, int32_t y)
            {
                return KDisplayBitmapUtils::ReadPixel<PEColorSpace::RGBA32>(*source, x, y, PColor(), PDrawingMode::Copy);
            };
            PBlitterUtils::ScaleBitmapBilinear(readPixel, writePixel, sourceOriginal, destinationOriginal, clippedSource, clipped, sourceBounds);
            break;
        }
        default:
            PERROR_THROW_CODE(PErrorCode::NOSYS);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// Sample the resolved background in destination coordinates, preserving the
/// brush mapping when clipped. Render into fixed-capacity blocks and pass each
/// completed block to the destination-specific writer.
/// 
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void KDisplayDriver::FillBrushRect(PDisplayBitmap* bitmap, const PIRect& bounds)
{
    const PIRect clipped = bounds & PIRect(PIPoint(0, 0), bitmap->Size);
    if (m_Brush.IsEmpty() || !clipped.IsValid()) {
        return;
    }
    for (int32_t top = clipped.top; top < clipped.bottom;)
    {
        const int32_t width = std::min<int32_t>(clipped.Width(), int32_t(DISPLAY_BRUSH_BLOCK_PIXELS));
        const int32_t height = std::min<int32_t>(clipped.bottom - top, int32_t(DISPLAY_BRUSH_BLOCK_PIXELS / size_t(width)));
        for (int32_t left = clipped.left; left < clipped.right; left += width)
        {
            const PIRect block(left, top, std::min<int32_t>(left + width, clipped.right), top + height);
            const size_t rowWidth = size_t(block.Width());
            for (int32_t y = block.top; y < block.bottom; ++y) {
                m_Brush.RenderSpan(block.left, y, std::span(m_BrushPixels).subspan(size_t(y - block.top) * rowWidth, rowWidth));
            }
            WriteBrushBlock(bitmap, block, std::span(m_BrushPixels).first(rowWidth * size_t(height)));
        }
        top += height;
    }
}

///////////////////////////////////////////////////////////////////////////////
/// Write an already-composited block to RAM using a compile-time pixel format.
/// Convert visible colors without reading destination pixels; zero-alpha
/// entries are skip markers and leave the destination unchanged.
/// 
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

template<PEColorSpace COLOR_SPACE>
static void WriteBrushPixels(PDisplayBitmap& bitmap, const PIRect& bounds, std::span<const PColor> pixels)
{
    size_t index = 0;
    for (int32_t y = bounds.top; y < bounds.bottom; ++y)
    {
        uint8_t* row = bitmap.Raster + size_t(y) * bitmap.BytesPerLine;
        for (int32_t x = bounds.left; x < bounds.right; ++x)
        {
            const PColor color = pixels[index++];
            if (color.GetAlpha() != 0)
            {
                if constexpr (COLOR_SPACE == PEColorSpace::RGB15) {
                    reinterpret_cast<uint16_t*>(row)[x] = color.GetColor15();
                } else if constexpr (COLOR_SPACE == PEColorSpace::RGB16) {
                    reinterpret_cast<uint16_t*>(row)[x] = color.GetColor16();
                } else {
                    reinterpret_cast<uint32_t*>(row)[x] = color.GetColor32();
                }
            }
        }
    }
}

///////////////////////////////////////////////////////////////////////////////
/// Dispatch a prepared block to the RAM writer for the bitmap's color space.
/// Format selection occurs once per block, outside the pixel loops. Display
/// drivers override this method to transfer blocks to video memory.
/// 
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void KDisplayDriver::WriteBrushBlock(PDisplayBitmap* bitmap, const PIRect& bounds, std::span<const PColor> pixels)
{
    if (bitmap->VideoMemory) {
        PERROR_THROW_CODE(PErrorCode::INVAL);
    }
    switch (bitmap->ColorSpace)
    {
        case PEColorSpace::RGB15:
            WriteBrushPixels<PEColorSpace::RGB15>(*bitmap, bounds, pixels);
            break;
        case PEColorSpace::RGB16:
            WriteBrushPixels<PEColorSpace::RGB16>(*bitmap, bounds, pixels);
            break;
        case PEColorSpace::RGB32:
        case PEColorSpace::RGBA32:
            WriteBrushPixels<PEColorSpace::RGB32>(*bitmap, bounds, pixels);
            break;
        default:
            PERROR_THROW_CODE(PErrorCode::INVAL);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// Layout and clipping are shared by buffered RAM and streaming display
/// renderers; each renderer combines glyph coverage within the clipped span.
/// 
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void KDisplayDriver::WriteBrushString(
    PDisplayBitmap* bitmap,
    const PIPoint& position,
    std::string_view text,
    const PDisplayFontCache& font,
    std::span<const int32_t> kernings,
    std::span<const PIRect> clipRects,
    PColor foreground,
    PPoint advance,
    PDrawingMode mode,
    float width)
{
    if (mode == PDrawingMode::Overlay && foreground.GetAlpha() == 0) {
        return;
    }
    const PIRect bitmapBounds(PIPoint(0, 0), bitmap->Size);
    m_FontText.Begin(font, text, position, bitmapBounds, kernings, advance, mode, width);
    PScopeExit releaseText([this] { m_FontText.End(); });
    while (m_FontText.NextSpan())
    {
        for (const PIRect& clip : clipRects)
        {
            const PIRect bounds = m_FontText.GetSpan().Bounds & clip & bitmapBounds;
            if (!bounds.IsValid()) {
                continue;
            }
            WriteBrushTextSpan(bitmap, bounds, foreground, mode);
        }
    }
}

///////////////////////////////////////////////////////////////////////////////
/// Glyph coverage and background mapping use the clipped span's destination
/// coordinates, including pixels shared by overlapping glyphs.
/// 
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void KDisplayDriver::WriteBrushTextSpan(PDisplayBitmap* bitmap, const PIRect& bounds, PColor foreground, PDrawingMode mode)
{
    for (int32_t top = bounds.top; top < bounds.bottom;)
    {
        const int32_t blockWidth = std::min<int32_t>(bounds.Width(), int32_t(DISPLAY_BRUSH_BLOCK_PIXELS));
        const int32_t height = std::min<int32_t>(bounds.bottom - top, int32_t(DISPLAY_BRUSH_BLOCK_PIXELS / size_t(blockWidth)));
        for (int32_t left = bounds.left; left < bounds.right; left += blockWidth)
        {
            const PIRect block(left, top, std::min<int32_t>(left + blockWidth, bounds.right), top + height);
            const size_t rowWidth = size_t(block.Width());
            for (int32_t y = block.top; y < block.bottom; ++y)
            {
                const std::span<PColor> row = std::span(m_BrushPixels).subspan(size_t(y - block.top) * rowWidth, rowWidth);
                m_Brush.RenderSpan(block.left, y, row);
                const KDisplayTextGlyph* single = m_FontText.GetSpan().SingleGlyph;
                const uint8_t* source = nullptr;
                std::span<const uint8_t*> sources;
                if (single != nullptr)
                {
                    source = single->Glyph->Raster + size_t(y - single->Bounds.top) * size_t(single->Bounds.Width())
                        + size_t(block.left - single->Bounds.left);
                }
                else if (m_FontText.GetSpan().HasGlyphs)
                {
                    sources = m_FontText.GetRowSources(block.left, y);
                }
                for (PColor& pixel : row)
                {
                    const uint8_t coverage = (source != nullptr) ? *source++ : KDisplayText::ReadCoverage(sources);
                    const uint8_t alpha = uint8_t((uint32_t(coverage) * foreground.GetAlpha() + 127) / 255);
                    if (mode == PDrawingMode::Overlay && alpha == 0)
                    {
                        pixel = PColor(0, 0, 0, 0);
                    }
                    else
                    {
                        const PColor covered(foreground.GetRed(), foreground.GetGreen(), foreground.GetBlue(), alpha);
                        pixel = KDisplayBrush::Composite(covered, pixel);
                    }
                }
            }
            WriteBrushBlock(bitmap, block, std::span(m_BrushPixels).first(rowWidth * size_t(height)));
        }
        top += height;
    }
}

///////////////////////////////////////////////////////////////////////////////
/// Prepare the source mapping once, then sample source and background rows in
/// fixed-capacity blocks using destination coordinates. Composite each source
/// sample over the background; Overlay leaves transparent source pixels
/// unwritten, while Copy writes the background through them.
/// 
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void KDisplayDriver::DrawBrushBitmap(PDisplayBitmap* destination, const PDisplayBrushLayer& source, const PIRect& bounds, PDrawingMode mode)
{
    if (mode != PDrawingMode::Copy && mode != PDrawingMode::Overlay) {
        PERROR_THROW_CODE(PErrorCode::NOSYS);
    }
    const PIRect clipped = bounds & PIRect(PIPoint(0, 0), destination->Size);
    if (!clipped.IsValid()) {
        return;
    }
    const KDisplayBrushSampler sourceSampler(source);
    for (int32_t top = clipped.top; top < clipped.bottom;)
    {
        const int32_t width = std::min<int32_t>(clipped.Width(), int32_t(DISPLAY_BRUSH_BLOCK_PIXELS));
        const int32_t height = std::min<int32_t>(clipped.bottom - top, int32_t(DISPLAY_BRUSH_BLOCK_PIXELS / size_t(width)));
        for (int32_t left = clipped.left; left < clipped.right; left += width)
        {
            const PIRect block(left, top, std::min<int32_t>(left + width, clipped.right), top + height);
            const size_t rowWidth = size_t(block.Width());
            for (int32_t y = block.top; y < block.bottom; ++y)
            {
                const std::span<PColor> row = std::span(m_BrushPixels).subspan(size_t(y - block.top) * rowWidth, rowWidth);
                m_Brush.RenderSpan(block.left, y, row);
                CompositeBrushBitmapSpan(sourceSampler, block.left, y, row, mode, nullptr, false);
            }
            WriteBrushBlock(destination, block, std::span(m_BrushPixels).first(rowWidth * size_t(height)));
        }
        top += height;
    }
}

///////////////////////////////////////////////////////////////////////////////
/// Sample the same image mapping as ordinary brush-backed bitmap drawing.
/// Transform each source before composing over the resolved background.
/// 
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void KDisplayDriver::DrawTransformedBrushBitmap(
    PDisplayBitmap* destination,
    const PDisplayBrushLayer& source,
    const PIRect& bounds,
    PDrawingMode mode,
    const PColorTransform& colorTransform)
{
    const PIRect clipped = bounds & PIRect(PIPoint(0, 0), destination->Size);
    if (!clipped.IsValid()) {
        return;
    }
    const KDisplayBrushSampler sampler(source);
    const bool hasBrush = !m_Brush.IsEmpty();
    // Match the direct scaler's RGB565 transparency key before changing sampled RGB.
    const bool colorKeyed = hasBrush && mode == PDrawingMode::Overlay && source.Bitmap.ColorSpace != PEColorSpace::RGBA32;
    for (int32_t y = clipped.top; y < clipped.bottom; ++y)
    {
        for (int32_t x = clipped.left; x < clipped.right;)
        {
            const int32_t width = std::min<int32_t>(clipped.right - x, int32_t(DISPLAY_BRUSH_BLOCK_PIXELS));
            const PIRect block(x, y, x + width, y + 1);
            const std::span<PColor> pixels = std::span(m_BrushPixels).first(size_t(width));
            if (hasBrush) {
                m_Brush.RenderSpan(x, y, pixels);
            } else {
                std::fill(pixels.begin(), pixels.end(), PColor());
            }
            CompositeBrushBitmapSpan(sampler, x, y, pixels, mode, &colorTransform, colorKeyed);
            WriteBrushBlock(destination, block, pixels);
            x += width;
        }
    }
}

} // namespace kernel
