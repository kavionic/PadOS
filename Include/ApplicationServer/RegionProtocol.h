// This file is part of PadOS.
//
// Copyright (c) 2026 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////

#pragma once

#include <vector>

#include <GUI/Region.h>
#include <RPC/ArgumentPacker.h>

template<>
struct PArgumentPacker<PRegion>
{
    static size_t GetSize(const PRegion& region) noexcept
    {
        return PArgumentPacker<std::vector<PIRect>>::GetSize(region.m_Rects);
    }

    static ssize_t Write(const PRegion& region, void* buffer, size_t length)
    {
        return PArgumentPacker<std::vector<PIRect>>::Write(region.m_Rects, buffer, length);
    }

    static ssize_t Read(const void* buffer, size_t length, PRegion* region)
    {
        return PArgumentPacker<std::vector<PIRect>>::Read(buffer, length, &region->m_Rects);
    }
};
