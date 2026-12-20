// This file is part of PadOS.
//
// Copyright (c) 2026 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////

#include <algorithm>
#include <charconv>

#include <Kernel/Logging/LogArchiveIndex.h>

namespace kernel
{

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void KLogArchiveIndex::Initialize(size_t capacity)
{
    m_Capacity = capacity;
    // Publishing a successful rename must never require an allocation.
    m_Slots.reserve(capacity + LETTER_COUNT);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void KLogArchiveIndex::AddSuffix(std::string_view suffix)
{
    int slot;
    if (suffix.size() == 2 && suffix.front() == '0' && suffix.back() >= FIRST_LETTER && suffix.back() < FIRST_LETTER + LETTER_COUNT)
    {
        slot = FIRST_LETTER - suffix.back() - 1;
    }
    else
    {
        if (suffix.empty() || (suffix.size() > 1 && suffix.front() == '0') || suffix.front() == '-') {
            return;
        }
        const char*                     end     = suffix.data() + suffix.size();
        const std::from_chars_result    result  = std::from_chars(suffix.data(), end, slot);
        if (result.ec != std::errc() || result.ptr != end || size_t(slot) >= m_Capacity) {
            return;
        }
    }
    m_Slots.insert(std::lower_bound(m_Slots.begin(), m_Slots.end(), slot), slot);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

std::optional<int> KLogArchiveIndex::NextSlot() const
{
    if (m_Slots.empty() || m_Slots.front() > 0) {
        return 0;
    }
    // A lower letter freed by a partial pass would sort behind newer files.
    if (m_Slots.front() == -LETTER_COUNT) {
        return std::nullopt;
    }
    return m_Slots.front() - 1;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void KLogArchiveIndex::ArchiveCurrent(int slot)
{
    m_Slots.insert(m_Slots.begin(), slot);
    ++m_CurrentSequence;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

KLogArchiveIndex::Range KLogArchiveIndex::GetRange() const
{
    return {m_CurrentSequence - int64_t(std::min(m_Capacity, m_Slots.size())), m_CurrentSequence};
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

int KLogArchiveIndex::GetSlot(int64_t sequence) const
{
    return m_Slots[size_t(m_CurrentSequence - sequence - 1)];
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

std::vector<KLogArchiveIndex::Move> KLogArchiveIndex::PlanRotation() const
{
    std::vector<Move> moves;
    moves.reserve(m_Slots.size());

    // Expire the oldest files first. Overwriting them during a multi-slot shift
    // would temporarily put an older file before one already moved.
    for (size_t i = m_Slots.size(); i > m_Capacity; --i) {
        moves.push_back({m_Slots[i - 1], std::nullopt});
    }

    // Each surviving file belongs at its chronological rank. Move towards
    // higher numbers from the oldest end and close any gaps from the other
    // end. The order on disk remains recoverable after every completed move.
    const size_t count = std::min(m_Capacity, m_Slots.size());
    for (size_t i = count; i > 0; --i)
    {
        const int destination = int(i - 1);
        if (m_Slots[i - 1] < destination) {
            moves.push_back({m_Slots[i - 1], destination});
        }
    }
    for (size_t i = 0; i < count; ++i)
    {
        if (m_Slots[i] > int(i)) {
            moves.push_back({m_Slots[i], int(i)});
        }
    }
    return moves;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void KLogArchiveIndex::Apply(const Move& move)
{
    // The writer can prepend a newer letter while this batch is in progress.
    if (move.Destination) {
        *std::lower_bound(m_Slots.begin(), m_Slots.end(), move.Source) = *move.Destination;
    } else {
        m_Slots.pop_back();
    }
}

} // namespace kernel
