// This file is part of PadOS.
//
// Copyright (c) 2026 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////

#include <algorithm>
#include <cerrno>
#include <cstring>
#include <limits>
#include <utility>

#include <ApplicationServer/Fonts/ServerFontFace.h>
#include <ApplicationServer/Fonts/ServerFontLibrary.h>
#include <System/ExceptionHandling.h>

PServerFontFace::PServerFontFace(Ptr<PServerFontLibrary> library, const PString& path, FT_Long faceIndex)
    : m_Library(std::move(library))
{
    if (!m_File.Open(path)) {
        PERROR_THROW_CODE(PErrorCode(errno));
    }
    const off64_t length = m_File.GetSize(false);

    if (length <= 0 || length > std::numeric_limits<FT_ULong>::max()) {
        PERROR_THROW_CODE(PErrorCode::INVAL);
    }
    m_Stream.size = FT_ULong(length);
    m_Stream.descriptor.pointer = this;
    m_Stream.read = ReadStream;

    // Every valid block starts before EOF. Unused blocks stay at the tail.
    for (CacheBlock& block : m_Blocks)
    {
        block.Offset = m_Stream.size;
        block.Next = m_MostRecent;
        m_MostRecent = &block;
    }
    FT_Open_Args args{};

    args.flags = FT_OPEN_STREAM;
    args.stream = &m_Stream;

    PServerFontLibrary::CheckError(FT_Open_Face(m_Library->GetHandle(), &args, faceIndex, &m_Face));
    PScopeFail rollback([this] { FT_Done_Face(m_Face); });

    PServerFontLibrary::CheckError(FT_Select_Charmap(m_Face, FT_ENCODING_UNICODE));
}

PServerFontFace::~PServerFontFace()
{
    FT_Done_Face(m_Face);
}

FT_ULong PServerFontFace::ReadStream(FT_Stream stream, FT_ULong offset, FT_Byte* buffer, FT_ULong count) noexcept
{
    // FreeType uses zero-length requests to seek. ReadPos needs no file cursor.
    if (count == 0) {
        return (offset > stream->size) ? 1 : 0;
    }
    if (offset >= stream->size) {
        return 0;
    }
    PServerFontFace&    face    = *static_cast<PServerFontFace*>(stream->descriptor.pointer);
    const FT_ULong      length  = std::min(count, stream->size - offset);
    FT_ULong            copied  = 0;

    while (copied < length)
    {
        const FT_ULong  position    = offset + copied;
        const FT_ULong  inBlock     = position % BLOCK_SIZE;
        const FT_Byte*  block       = face.GetBlock(position - inBlock);

        if (block == nullptr) {
            break;
        }
        const FT_ULong chunk = std::min(length - copied, BLOCK_SIZE - inBlock);

        std::memcpy(buffer + copied, block + inBlock, chunk);
        copied += chunk;
    }
    return copied;
}

const FT_Byte* PServerFontFace::GetBlock(FT_ULong offset) noexcept
{
    CacheBlock* previous    = nullptr;
    CacheBlock* block       = m_MostRecent;

    // On a miss the search ends at the least recently used block.
    while (block->Offset != offset && block->Next != nullptr)
    {
        previous = block;
        block = block->Next;
    }
    FT_Byte* data = m_Data[block - m_Blocks];

    if (block->Offset != offset)
    {
        const FT_ULong length = std::min(BLOCK_SIZE, m_Stream.size - offset);

        if (m_File.ReadPos(offset, data, length) != ssize_t(length))
        {
            // A short read may have overwritten part of the previous block.
            block->Offset = m_Stream.size;
            return nullptr;
        }
        block->Offset = offset;
    }
    if (previous != nullptr)
    {
        previous->Next = block->Next;
        block->Next = m_MostRecent;
        m_MostRecent = block;
    }
    return data;
}
