// This file is part of PadOS.
//
// Copyright (c) 2026 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////

#include <algorithm>
#include <bit>
#include <cmath>

#include <GUI/Widgets/MVCRowLayout.h>
#include <Math/Misc.h>


///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PMVCRowLayout::Clear()
{
    m_Heights.clear();
    m_HeightIndex.clear();
    m_MeasuredHeight = 0.0;
    m_MeasuredCount = 0;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PMVCRowLayout::InsertItem(size_t index)
{
    index = std::min(index, m_Heights.size());
    const size_t requiredCapacity = (m_Heights.size() + CHUNK_SIZE) / CHUNK_SIZE + 1;
    if (requiredCapacity > m_HeightIndex.capacity()) {
        m_HeightIndex.reserve(std::max(requiredCapacity, m_HeightIndex.capacity() * 2));
    }
    m_Heights.insert(m_Heights.begin() + index, 0.0f);

    if (index + 1 == m_Heights.size()) {
        AppendToIndex();
    } else {
        RebuildIndex();
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PMVCRowLayout::RemoveItem(size_t index)
{
    if (index < m_Heights.size())
    {
        m_Heights.erase(m_Heights.begin() + index);
        RebuildIndex();
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PMVCRowLayout::SetUniformHeight(float height)
{
    m_UniformHeight = (PMath::is_finite(height) && height > 0.0f) ? height : 0.0f;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PMVCRowLayout::SetItemSpacing(float spacing)
{
    m_ItemSpacing = PMath::is_finite(spacing) ? std::max(spacing, 0.0f) : 0.0f;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PMVCRowLayout::SetEstimatedHeight(float height)
{
    if (PMath::is_finite(height) && height > 0.0f) {
        m_EstimatedHeight = height;
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

float PMVCRowLayout::GetEstimatedHeight() const
{
    return (m_MeasuredCount != 0) ? float(m_MeasuredHeight / double(m_MeasuredCount)) : m_EstimatedHeight;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PMVCRowLayout::SetItemHeight(size_t index, float height)
{
    if (index < m_Heights.size() && PMath::is_finite(height))
    {
        height = std::max(height, 1.0f);
        const float oldHeight = m_Heights[index];
        m_Heights[index] = height;
        UpdateIndexedHeight(index, oldHeight, height);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

float PMVCRowLayout::GetItemHeight(size_t index) const
{
    if (index >= m_Heights.size()) {
        return 0.0f;
    }
    if (m_UniformHeight > 0.0f) {
        return m_UniformHeight;
    }
    const float height = m_Heights[index];
    return (height > 0.0f) ? height : GetEstimatedHeight();
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

bool PMVCRowLayout::IsItemMeasured(size_t index) const
{
    return index < m_Heights.size() && (m_UniformHeight > 0.0f || m_Heights[index] > 0.0f);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

float PMVCRowLayout::GetItemPosition(size_t index) const
{
    index = std::min(index, m_Heights.size());

    if (m_UniformHeight > 0.0f) {
        return float(double(index) * (double(m_UniformHeight) + m_ItemSpacing));
    }

    const float estimatedHeight = GetEstimatedHeight();
    const size_t chunkIndex = index / CHUNK_SIZE;
    double position = GetAggregateHeight(GetPrefixAggregate(chunkIndex), estimatedHeight) + double(index) * m_ItemSpacing;

    for (size_t i = chunkIndex * CHUNK_SIZE; i < index; ++i) {
        position += (m_Heights[i] > 0.0f) ? m_Heights[i] : estimatedHeight;
    }
    return float(position);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

float PMVCRowLayout::GetContentHeight() const
{
    if (m_Heights.empty()) {
        return 0.0f;
    }

    const double height = (m_UniformHeight > 0.0f) ? double(m_UniformHeight) * double(m_Heights.size()) :
        m_MeasuredHeight + double(m_Heights.size() - m_MeasuredCount) * GetEstimatedHeight();
    return float(height + double(m_Heights.size() - 1) * m_ItemSpacing);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

size_t PMVCRowLayout::GetItemIndexAtPosition(float position) const
{
    if (!PMath::is_finite(position) || position < 0.0f || position >= GetContentHeight()) {
        return size_t(-1);
    }

    if (m_UniformHeight > 0.0f)
    {
        const double stride = double(m_UniformHeight) + m_ItemSpacing;
        size_t index = std::min(size_t(double(position) / stride), m_Heights.size() - 1);
        if (index + 1 < m_Heights.size() && float(double(index + 1) * stride) <= position) {
            ++index;
        }
        return index;
    }

    // The index keeps measured sums and unknown counts separate so changing the
    // average does not require updating every chunk that contains unknown rows.
    const size_t chunkCount = m_HeightIndex.size() - 1;
    const float estimatedHeight = GetEstimatedHeight();
    size_t chunkIndex = 0;
    Aggregate prefix;

    for (size_t step = std::bit_floor(chunkCount); step != 0; step >>= 1)
    {
        const size_t nextChunk = chunkIndex + step;
        if (nextChunk <= chunkCount)
        {
            const Aggregate candidate{prefix.MeasuredHeight + m_HeightIndex[nextChunk].MeasuredHeight,
                prefix.UnmeasuredCount + m_HeightIndex[nextChunk].UnmeasuredCount};
            const size_t rowCount = std::min(nextChunk * CHUNK_SIZE, m_Heights.size());
            const double candidatePosition = GetAggregateHeight(candidate, estimatedHeight) + double(rowCount) * m_ItemSpacing;

            if (float(candidatePosition) <= position)
            {
                prefix = candidate;
                chunkIndex = nextChunk;
            }
        }
    }

    const size_t firstRow = chunkIndex * CHUNK_SIZE;
    const size_t lastRow = std::min(firstRow + CHUNK_SIZE, m_Heights.size());
    double rowPosition = GetAggregateHeight(prefix, estimatedHeight) + double(firstRow) * m_ItemSpacing;

    for (size_t i = firstRow; i < lastRow; ++i)
    {
        rowPosition += ((m_Heights[i] > 0.0f) ? m_Heights[i] : estimatedHeight) + double(m_ItemSpacing);
        if (position < float(rowPosition)) {
            return i;
        }
    }
    return m_Heights.size() - 1;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PMVCRowLayout::InvalidateItem(size_t index)
{
    if (index < m_Heights.size() && m_Heights[index] > 0.0f)
    {
        const float oldHeight = m_Heights[index];
        m_Heights[index] = 0.0f;
        UpdateIndexedHeight(index, oldHeight, 0.0f);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PMVCRowLayout::InvalidateAllHeights()
{
    std::fill(m_Heights.begin(), m_Heights.end(), 0.0f);
    m_MeasuredHeight = 0.0;
    m_MeasuredCount = 0;
    for (size_t i = 1; i < m_HeightIndex.size(); ++i)
    {
        const size_t firstRow = (i - (i & (~i + 1))) * CHUNK_SIZE;
        const size_t lastRow = std::min(i * CHUNK_SIZE, m_Heights.size());
        m_HeightIndex[i] = Aggregate{0.0, lastRow - firstRow};
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PMVCRowLayout::RebuildIndex()
{
    const size_t chunkCount = (m_Heights.size() + CHUNK_SIZE - 1) / CHUNK_SIZE;
    m_HeightIndex.assign(chunkCount + 1, Aggregate{});
    m_MeasuredHeight = 0.0;
    m_MeasuredCount = 0;

    for (size_t i = 0; i < m_Heights.size(); ++i)
    {
        Aggregate& chunk = m_HeightIndex[i / CHUNK_SIZE + 1];
        if (m_Heights[i] > 0.0f)
        {
            chunk.MeasuredHeight += m_Heights[i];
            m_MeasuredHeight += m_Heights[i];
            ++m_MeasuredCount;
        }
        else
        {
            ++chunk.UnmeasuredCount;
        }
    }

    for (size_t i = 1; i <= chunkCount; ++i)
    {
        const size_t parentIndex = i + (i & (~i + 1));
        if (parentIndex <= chunkCount)
        {
            m_HeightIndex[parentIndex].MeasuredHeight += m_HeightIndex[i].MeasuredHeight;
            m_HeightIndex[parentIndex].UnmeasuredCount += m_HeightIndex[i].UnmeasuredCount;
        }
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PMVCRowLayout::AppendToIndex()
{
    const size_t rowIndex = m_Heights.size() - 1;
    const size_t treeIndex = rowIndex / CHUNK_SIZE + 1;

    if (m_HeightIndex.empty()) {
        m_HeightIndex.emplace_back();
    }

    if (treeIndex == m_HeightIndex.size())
    {
        const size_t precedingChunkCount = treeIndex - (treeIndex & (~treeIndex + 1));
        const Aggregate prefixEnd = GetPrefixAggregate(treeIndex - 1);
        const Aggregate prefixStart = GetPrefixAggregate(precedingChunkCount);
        m_HeightIndex.push_back(Aggregate{prefixEnd.MeasuredHeight - prefixStart.MeasuredHeight,
            prefixEnd.UnmeasuredCount - prefixStart.UnmeasuredCount + 1});
    }
    else
    {
        ++m_HeightIndex[treeIndex].UnmeasuredCount;
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PMVCRowLayout::UpdateIndexedHeight(size_t index, float oldHeight, float newHeight)
{
    const size_t oldMeasured = (oldHeight > 0.0f) ? 1 : 0;
    const size_t newMeasured = (newHeight > 0.0f) ? 1 : 0;
    const double heightDelta = double(newHeight) - oldHeight;
    m_MeasuredHeight += heightDelta;
    m_MeasuredCount = m_MeasuredCount - oldMeasured + newMeasured;

    for (size_t i = index / CHUNK_SIZE + 1; i < m_HeightIndex.size(); i += i & (~i + 1))
    {
        m_HeightIndex[i].MeasuredHeight += heightDelta;
        m_HeightIndex[i].UnmeasuredCount = m_HeightIndex[i].UnmeasuredCount + oldMeasured - newMeasured;
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PMVCRowLayout::Aggregate PMVCRowLayout::GetPrefixAggregate(size_t chunkCount) const
{
    Aggregate aggregate;
    for (size_t i = chunkCount; i != 0; i -= i & (~i + 1))
    {
        aggregate.MeasuredHeight += m_HeightIndex[i].MeasuredHeight;
        aggregate.UnmeasuredCount += m_HeightIndex[i].UnmeasuredCount;
    }
    return aggregate;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

double PMVCRowLayout::GetAggregateHeight(const Aggregate& aggregate, float estimatedHeight)
{
    return aggregate.MeasuredHeight + double(aggregate.UnmeasuredCount) * estimatedHeight;
}
