// This file is part of PadOS.
//
// Copyright (c) 2026 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////

#pragma once

#include <cstddef>

#include <ft2build.h>
#include FT_FREETYPE_H

#include <Ptr/Ptr.h>
#include <Storage/File.h>
#include <Utils/String.h>

class PServerFontLibrary;

class PServerFontFace : public PtrTarget
{
public:
    PServerFontFace(Ptr<PServerFontLibrary> library, const PString& path, FT_Long faceIndex);
    ~PServerFontFace();

    FT_Face GetHandle() const { return m_Face; }

private:
    struct CacheBlock
    {
        FT_ULong    Offset;
        CacheBlock* Next;
    };

    static FT_ULong ReadStream(FT_Stream stream, FT_ULong offset, FT_Byte* buffer, FT_ULong count) noexcept;
    const FT_Byte*  GetBlock(FT_ULong offset) noexcept;

    static constexpr size_t     BLOCK_COUNT = 16;
    static constexpr FT_ULong   BLOCK_SIZE  = 1024;

    Ptr<PServerFontLibrary> m_Library;
    PFile                   m_File;
    FT_StreamRec            m_Stream{};
    FT_Face                 m_Face = nullptr;

    CacheBlock* m_MostRecent = nullptr;
    CacheBlock  m_Blocks[BLOCK_COUNT];
    FT_Byte     m_Data[BLOCK_COUNT][BLOCK_SIZE];
};
