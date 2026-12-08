// This file is part of PadOS.
//
// Copyright (c) 2026 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////

#pragma once

#include <cstddef>
#include <vector>


// Row geometry uses measured heights where available and a sampled average
// elsewhere. Queries never measure rows or change the estimated layout.
class PMVCRowLayout
{
public:
    void Clear();
    void InsertItem(size_t index);
    void RemoveItem(size_t index);
    size_t GetItemCount() const { return m_Heights.size(); }

    // A positive height selects uniform layout; zero restores variable heights.
    void SetUniformHeight(float height);
    float GetUniformHeight() const { return m_UniformHeight; }

    void SetItemSpacing(float spacing);
    float GetItemSpacing() const { return m_ItemSpacing; }

    // Used until measured rows supply an average, and after all are invalidated.
    void SetEstimatedHeight(float height);
    float GetEstimatedHeight() const;

    void SetItemHeight(size_t index, float height);
    float GetItemHeight(size_t index) const;
    bool IsItemMeasured(size_t index) const;
    float GetItemPosition(size_t index) const;
    float GetContentHeight() const;

    // Returns size_t(-1) outside the content. Gaps belong to the preceding row.
    size_t GetItemIndexAtPosition(float position) const;

    void InvalidateItem(size_t index);
    void InvalidateAllHeights();

private:
    struct Aggregate
    {
        double MeasuredHeight = 0.0;
        size_t UnmeasuredCount = 0;
    };

    void RebuildIndex();
    void AppendToIndex();
    void UpdateIndexedHeight(size_t index, float oldHeight, float newHeight);
    Aggregate GetPrefixAggregate(size_t chunkCount) const;
    static double GetAggregateHeight(const Aggregate& aggregate, float estimatedHeight);

    static constexpr size_t CHUNK_SIZE = 64;

    std::vector<float> m_Heights;
    std::vector<Aggregate> m_HeightIndex;
    double m_MeasuredHeight = 0.0;
    size_t m_MeasuredCount = 0;
    float m_UniformHeight = 0.0f;
    float m_ItemSpacing = 0.0f;
    float m_EstimatedHeight = 20.0f;
};
