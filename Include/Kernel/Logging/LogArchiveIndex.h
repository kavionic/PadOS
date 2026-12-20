// This file is part of PadOS.
//
// Copyright (c) 2026 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////

#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>
#include <vector>

namespace kernel
{

// Slots sort newest first. Negative slots represent .0a through .0z (-1
// through -26). A sequence identifies the same file across all its renames.
class KLogArchiveIndex
{
public:
    struct Move
    {
        int                 Source;
        std::optional<int>  Destination; // Empty for an expired archive.
    };

    struct Range
    {
        int64_t Oldest;
        int64_t Current;
    };

    void    Initialize(size_t capacity);
    void    AddSuffix(std::string_view suffix);

    bool                HasPending() const { return !m_Slots.empty() && m_Slots.front() < 0; }
    std::optional<int>  NextSlot() const;
    void                ArchiveCurrent(int slot);

    Range   GetRange() const;
    int     GetSlot(int64_t sequence) const;

    std::vector<Move>   PlanRotation() const;
    void                Apply(const Move& move);

    static constexpr char FIRST_LETTER = 'a';

private:
    static constexpr int LETTER_COUNT = 'z' - FIRST_LETTER + 1;

    int64_t             m_CurrentSequence   = 0;
    std::vector<int>    m_Slots;
    size_t              m_Capacity          = 0;
};

} // namespace kernel
