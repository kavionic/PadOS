// This file is part of PadOS.
//
// Copyright (c) 2026 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////

#pragma once

#include <cstdint>

#include <sys/pados_types.h>

// IDs identify a single attachment within a connection. The sign bit is
// reserved so INVALID_HANDLE remains distinct from every valid ID.
using PViewID = int32_t;

namespace PViewIDs
{
    inline constexpr uint32_t   IndexBits       = 24;
    inline constexpr uint32_t   IndexMask       = 0x00ffffff;
    inline constexpr uint32_t   GenerationStep  = 0x01u << IndexBits;
    inline constexpr uint32_t   GenerationMask  = 0x7f000000;
}

constexpr uint32_t view_id_index(PViewID id) noexcept
{
    return uint32_t(id) & PViewIDs::IndexMask;
}

constexpr bool view_id_needs_barrier(PViewID id) noexcept
{
    return (uint32_t(id) & PViewIDs::GenerationMask) == PViewIDs::GenerationMask;
}
