// This file is part of PadOS.
//
// Copyright (c) 2026 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////

#pragma once

#include <array>
#include <span>
#include <vector>

#include <Kernel/Drivers/Video/KDisplayBrushSampler.h>

namespace kernel
{

struct KDisplayBrushLayer
{
    Ptr<const KDisplayBrushSampler> Sampler;
    PIPoint Origin;
    PColor Color;
    PBrushStyle Style = PBrushStyle::SolidPattern;
    bool TransformPixels = false;
    PColorTransform ColorTransform = {};
};

class KDisplayBrush
{
public:
    void SetLayers(std::span<const KDisplayBrushLayer> layers);
    void Clear() noexcept { m_Layers.clear(); }
    bool IsEmpty() const noexcept { return m_Layers.empty(); }
    void RenderSpan(int32_t x, int32_t y, std::span<PColor> pixels) const;
    size_t PrepareRun(int32_t x, int32_t y, size_t count) const;
    PColor ReadPixel(size_t offset) const
    {
        PColor pixel = m_PreparedColor;
        for (size_t index = m_PreparedLayerBegin; index < m_Layers.size(); ++index)
        {
            const KDisplayBrushLayer& layer = m_Layers[index];
            if (layer.Style == PBrushStyle::TexturePattern)
            {
                PColor sample = m_PreparedRuns[index].ReadPixel(offset);
                if (layer.TransformPixels) {
                    sample = layer.ColorTransform.Transform(sample);
                }
                pixel = PBrushUtils::Composite(sample, pixel);
            }
            else if (layer.Style == PBrushStyle::SolidPattern)
            {
                pixel = PBrushUtils::Composite(layer.Color, pixel);
            }
        }
        return pixel;
    }

    static PColor Composite(PColor foreground, PColor background);
    static void SampleSpan(const PDisplayBrushLayer& layer, int32_t x, int32_t y, std::span<PColor> pixels);

private:
    std::vector<KDisplayBrushLayer> m_Layers;
    mutable std::vector<KDisplayBrushSampleRun> m_PreparedRuns;
    mutable size_t m_PreparedLayerBegin = 0;
    mutable PColor m_PreparedColor = PColor(255, 255, 255);
    mutable std::array<PColor, DISPLAY_BRUSH_BLOCK_PIXELS> m_LayerPixels;
};

} // namespace kernel
