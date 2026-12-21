// This file is part of PadOS.
//
// Copyright (c) 2026 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////

#pragma once

#include <span>
#include <utility>
#include <vector>

#include <GUI/FontDescription.h>
#include <RPC/ArgumentSerializer.h>
#include <System/ExceptionHandling.h>
#include <System/Types.h>
#include <sys/pados_error_codes.h>

template<>
struct PArgumentPacker<PFontDescription>
{
    using Fields = PArgumentSerializer<void, const PString&, const PString&, float, float, float, PFontRenderMode, bool>;

    static size_t GetSize(const PFontDescription& description) noexcept
    {
        return Fields::GetSize(
            description.Family,
            description.Style,
            description.PointSize,
            description.Rotation,
            description.Shear,
            description.RenderMode,
            description.Hinting);
    }

    static ssize_t Write(const PFontDescription& description, void* buffer, size_t length)
    {
        return Fields::WriteArg(
            buffer,
            length,
            description.Family,
            description.Style,
            description.PointSize,
            description.Rotation,
            description.Shear,
            description.RenderMode,
            description.Hinting);
    }

    static ssize_t Read(const void* buffer, size_t length, PFontDescription* description)
    {
        const uint8_t* source = static_cast<const uint8_t*>(buffer);
        size_t offset = 0;
        const auto readField = [source, length, &offset]<typename T>(T& field)
        {
            const ssize_t size = PArgumentPacker<T>::Read(source + offset, length - offset, &field);
            if (size < 0 || align_argument_size(size_t(size)) > length - offset) {
                return false;
            }
            offset += align_argument_size(size_t(size));
            return true;
        };
        if (!readField(description->Family) || !readField(description->Style) || !readField(description->PointSize)
            || !readField(description->Rotation) || !readField(description->Shear)
            || !readField(description->RenderMode) || !readField(description->Hinting)) {
            return -1;
        }
        return ssize_t(offset);
    }
};

inline constexpr size_t FONT_MEASUREMENT_CHUNK_BYTES = 4096;

struct MsgCreateFontReply
{
    PErrorCode Error = PErrorCode::Success;
    handle_id FontHandle = INVALID_HANDLE;
    PFontHeight Height{};
};

struct MsgMeasureFontReply
{
    PErrorCode Error = PErrorCode::Success;
    PFontTextMetrics Metrics;
    uint32_t PreviousGlyph = 0;
};

struct MsgGetFontFamiliesReply
{
    static MsgGetFontFamiliesReply  MakePage(std::span<const PFontFaceInfo> faces, size_t firstFace, size_t maxSize);
    void                            AppendTo(std::vector<PFontFamilyInfo>& families) &&;

    PErrorCode                      Error       = PErrorCode::Success;
    size_t                          NextFace    = 0; // Zero marks the last page.
    std::vector<PFontFamilyInfo>    Families;
};

template<typename TRecord, auto... TMembers>
struct PFontCatalogPacker
{
    using Fields = PArgumentSerializer<void, decltype((std::declval<const TRecord&>().*TMembers))...>;

    static size_t GetSize(const TRecord& record) noexcept
    {
        return Fields::GetSize(record.*TMembers...);
    }

    static ssize_t Write(const TRecord& record, void* buffer, size_t length)
    {
        return Fields::WriteArg(buffer, length, record.*TMembers...);
    }

    static ssize_t Read(const void* buffer, size_t length, TRecord* record)
    {
        const uint8_t*  source  = static_cast<const uint8_t*>(buffer);
        size_t          offset  = 0;

        const auto readField = [source, length, &offset]<typename T>(T& field)
        {
            const ssize_t size = PArgumentPacker<T>::Read(source + offset, length - offset, &field);
            if (size < 0 || align_argument_size(size_t(size)) > length - offset) {
                return false;
            }
            offset += align_argument_size(size_t(size));
            return true;
        };
        return (readField(record->*TMembers) && ...) ? ssize_t(offset) : -1;
    }
};

template<>
struct PArgumentPacker<PFontStyleInfo> : PFontCatalogPacker<PFontStyleInfo, &PFontStyleInfo::Style, &PFontStyleInfo::Scalable, &PFontStyleInfo::FixedWidth>
{
};

template<>
struct PArgumentPacker<PFontFamilyInfo> : PFontCatalogPacker<PFontFamilyInfo, &PFontFamilyInfo::Family, &PFontFamilyInfo::Styles>
{
};

template<>
struct PArgumentPacker<MsgGetFontFamiliesReply> : PFontCatalogPacker<
    MsgGetFontFamiliesReply,
    &MsgGetFontFamiliesReply::Error,
    &MsgGetFontFamiliesReply::NextFace,
    &MsgGetFontFamiliesReply::Families>
{
};

inline MsgGetFontFamiliesReply MsgGetFontFamiliesReply::MakePage(std::span<const PFontFaceInfo> faces, size_t firstFace, size_t maxSize)
{
    if (firstFace > faces.size()) {
        PERROR_THROW_CODE(PErrorCode::INVAL);
    }

    MsgGetFontFamiliesReply reply;
    size_t                  size = PArgumentPacker<MsgGetFontFamiliesReply>::GetSize(reply);

    // Index the sorted faces so that a family can span several replies.
    for (size_t index = firstFace; index < faces.size(); ++index)
    {
        const PFontFaceInfo&    face        = faces[index];
        const bool              newFamily   = reply.Families.empty() || reply.Families.back().Family != face.Family;
        PFontStyleInfo          style{face.Style, face.Scalable, face.FixedWidth};

        if (newFamily)
        {
            reply.Families.push_back({face.Family, {}});
            size += PArgumentPacker<PFontFamilyInfo>::GetSize(reply.Families.back());
        }
        size += PArgumentPacker<PFontStyleInfo>::GetSize(style);
        if (size > maxSize)
        {
            if (index == firstFace) {
                PERROR_THROW_CODE(PErrorCode::OVERFLOW);
            }
            if (newFamily) {
                reply.Families.pop_back();
            }
            reply.NextFace = index;
            break;
        }
        reply.Families.back().Styles.push_back(std::move(style));
    }
    return reply;
}

inline void MsgGetFontFamiliesReply::AppendTo(std::vector<PFontFamilyInfo>& families) &&
{
    if (families.empty())
    {
        families = std::move(Families);
    }
    else
    {
        for (PFontFamilyInfo& family : Families)
        {
            if (families.back().Family == family.Family)
            {
                for (PFontStyleInfo& style : family.Styles) {
                    families.back().Styles.push_back(std::move(style));
                }
            }
            else
            {
                families.push_back(std::move(family));
            }
        }
    }
}
