// This file is part of PadOS.
//
// Copyright (c) 2026 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////

#include <algorithm>

#include <Kernel/Drivers/Video/KDisplayBrush.h>

namespace kernel
{

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void KDisplayBrush::SetLayers(std::span<const KDisplayBrushLayer> layers)
{
    m_Layers.assign(layers.begin(), layers.end());
    m_PreparedRuns.resize(m_Layers.size());
    for (KDisplayBrushLayer& layer : m_Layers)
    {
        const bool transformed = !layer.ColorTransform.IsIdentity();
        layer.TransformPixels = transformed && layer.Style == PBrushStyle::TexturePattern;
        if (transformed && layer.Style == PBrushStyle::SolidPattern) {
            layer.Color = layer.ColorTransform.Transform(layer.Color);
        }
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void KDisplayBrush::RenderSpan(int32_t x, int32_t y, std::span<PColor> pixels) const
{
    if (pixels.size() > m_LayerPixels.size()) {
        PERROR_THROW_CODE(PErrorCode::INVAL);
    }
    // Keep uniform backgrounds as a color until a texture needs per-pixel data.
    PColor solidBackground(255, 255, 255);
    bool hasPixelBackground = false;
    const std::span<PColor> layerPixels(m_LayerPixels.data(), pixels.size());
    for (const KDisplayBrushLayer& layer : m_Layers)
    {
        if (layer.Style == PBrushStyle::None) {
            continue;
        }
        if (layer.Style == PBrushStyle::SolidPattern)
        {
            if (!hasPixelBackground || layer.Color.GetAlpha() == 255)
            {
                solidBackground = Composite(layer.Color, solidBackground);
                hasPixelBackground = false;
            }
            else if (layer.Color.GetAlpha() != 0)
            {
                for (PColor& pixel : pixels) {
                    pixel = Composite(layer.Color, pixel);
                }
            }
        }
        else
        {
            const bool isOpaque = layer.Sampler->IsOpaque();
            if (!hasPixelBackground || isOpaque)
            {
                layer.Sampler->SampleSpan(x - layer.Origin.x, y - layer.Origin.y, pixels);
                if (layer.TransformPixels)
                {
                    if (!hasPixelBackground && !isOpaque)
                    {
                        for (PColor& pixel : pixels) {
                            pixel = Composite(layer.ColorTransform.Transform(pixel), solidBackground);
                        }
                    }
                    else
                    {
                        for (PColor& pixel : pixels) {
                            pixel = layer.ColorTransform.Transform(pixel);
                        }
                    }
                }
                else if (!hasPixelBackground && !isOpaque)
                {
                    for (PColor& pixel : pixels) {
                        pixel = Composite(pixel, solidBackground);
                    }
                }
                hasPixelBackground = true;
            }
            else
            {
                layer.Sampler->SampleSpan(x - layer.Origin.x, y - layer.Origin.y, layerPixels);
                if (layer.TransformPixels)
                {
                    for (size_t i = 0; i < pixels.size(); ++i) {
                        pixels[i] = Composite(layer.ColorTransform.Transform(layerPixels[i]), pixels[i]);
                    }
                }
                else
                {
                    for (size_t i = 0; i < pixels.size(); ++i) {
                        pixels[i] = Composite(layerPixels[i], pixels[i]);
                    }
                }
            }
        }
    }
    if (!hasPixelBackground) {
        std::fill(pixels.begin(), pixels.end(), solidBackground);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

size_t KDisplayBrush::PrepareRun(int32_t x, int32_t y, size_t count) const
{
    m_PreparedColor = PColor(255, 255, 255);
    m_PreparedLayerBegin = m_Layers.size();
    size_t runLength = count;
    bool hasPixelBackground = false;
    for (size_t index = 0; index < m_Layers.size(); ++index)
    {
        const KDisplayBrushLayer& layer = m_Layers[index];
        if (layer.Style == PBrushStyle::SolidPattern)
        {
            if (!hasPixelBackground || layer.Color.GetAlpha() == 255)
            {
                m_PreparedColor = Composite(layer.Color, m_PreparedColor);
                m_PreparedLayerBegin = index + 1;
                hasPixelBackground = false;
                runLength = count;
            }
        }
        else if (layer.Style == PBrushStyle::TexturePattern)
        {
            KDisplayBrushSampleRun& run = m_PreparedRuns[index];
            run = layer.Sampler->PrepareRun(x - layer.Origin.x, y - layer.Origin.y, count);
            const bool isOpaque = run.Constant ? run.Color.GetAlpha() == 255 : run.ColorSpace != PEColorSpace::RGBA32;
            // Covered layers impose neither pixel reads nor run boundaries.
            if (!hasPixelBackground || isOpaque)
            {
                m_PreparedLayerBegin = index;
                if (isOpaque) {
                    runLength = count;
                }
            }
            runLength = std::min(runLength, run.Count);
            hasPixelBackground = true;
        }
    }
    return runLength;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PColor KDisplayBrush::Composite(PColor foreground, PColor background)
{
    return PBrushUtils::Composite(foreground, background);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void KDisplayBrush::SampleSpan(const PDisplayBrushLayer& layer, int32_t x, int32_t y, std::span<PColor> pixels)
{
    KDisplayBrushSampler(layer).SampleSpan(x, y, pixels);
}

} // namespace kernel
