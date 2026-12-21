// This file is part of PadOS.
//
// Copyright (c) 2026 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////

#include <array>
#include <span>
#include <system_error>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

#include <ApplicationServer/FontProtocol.h>

TEST(FontProtocol, CopiesEveryFontFieldWithoutRetainingClientStrings)
{
    PFontDescription original;
    original.Family = "Family with UTF-8 \xc3\x85";
    original.Style = "Bold Oblique";
    original.PointSize = 19.5f;
    original.Rotation = 270.0f;
    original.Shear = 75.0f;
    original.RenderMode = PFontRenderMode::Monochrome;
    original.Hinting = false;
    const PFontDescription expected = original;
    alignas(uint32_t) std::array<uint8_t, 256> buffer{};
    const size_t length = PArgumentPacker<PFontDescription>::GetSize(original);
    ASSERT_LE(length, buffer.size());
    ASSERT_EQ(PArgumentPacker<PFontDescription>::Write(original, buffer.data(), length), ssize_t(length));
    original.Family.clear();
    original.Style.clear();
    PFontDescription restored;
    ASSERT_EQ(PArgumentPacker<PFontDescription>::Read(buffer.data(), length, &restored), ssize_t(length));
    EXPECT_EQ(restored, expected);
}

TEST(FontProtocol, RejectsTruncatedFieldsAndAlignmentPadding)
{
    const PFontDescription original;
    alignas(uint32_t) std::array<uint8_t, 256> buffer{};
    const size_t length = PArgumentPacker<PFontDescription>::GetSize(original);
    ASSERT_LE(length, buffer.size());
    ASSERT_EQ(PArgumentPacker<PFontDescription>::Write(original, buffer.data(), length), ssize_t(length));
    PFontDescription restored;
    EXPECT_EQ(PArgumentPacker<PFontDescription>::Read(buffer.data(), sizeof(uint32_t), &restored), -1);
    EXPECT_EQ(PArgumentPacker<PFontDescription>::Read(buffer.data(), length - 1, &restored), -1);
    EXPECT_EQ(PArgumentPacker<PFontDescription>::Read(buffer.data(), length - sizeof(uint32_t), &restored), -1);
}

TEST(FontProtocol, GroupsStylesAcrossReplyBoundaries)
{
    const std::array<PFontFaceInfo, 3> faces = {{
        {"Family \xc3\x85", "Bold", true, false},
        {"Family \xc3\x85", "Book", true, false},
        {"Mono", "Fixed", false, true}
    }};

    const std::vector<PFontFamilyInfo> expected = {
        {"Family \xc3\x85", {{"Bold", true, false}, {"Book", true, false}}},
        {"Mono", {{"Fixed", false, true}}}
    };

    using Packer = PArgumentPacker<MsgGetFontFamiliesReply>;
    alignas(uint32_t) std::array<uint8_t, 256>  buffer{};
    const std::span<const PFontFaceInfo>        catalog(faces);
    const size_t                                limit = Packer::GetSize(MsgGetFontFamiliesReply::MakePage(catalog.first(1), 0, buffer.size()));

    std::vector<PFontFamilyInfo> families;
    for (size_t index = 0; index < faces.size(); ++index)
    {
        const MsgGetFontFamiliesReply   page    = MsgGetFontFamiliesReply::MakePage(faces, index, limit);
        const size_t                    length  = Packer::GetSize(page);
        ASSERT_LE(length, limit);
        ASSERT_EQ(Packer::Write(page, buffer.data(), length), ssize_t(length));

        MsgGetFontFamiliesReply decoded;
        EXPECT_EQ(Packer::Read(buffer.data(), length - 1, &decoded), -1);
        ASSERT_EQ(Packer::Read(buffer.data(), length, &decoded), ssize_t(length));
        EXPECT_EQ(decoded.Error, PErrorCode::Success);
        EXPECT_EQ(decoded.NextFace, (index + 1 < faces.size()) ? index + 1 : 0);
        std::move(decoded).AppendTo(families);
    }
    EXPECT_EQ(families, expected);
    EXPECT_EQ(MsgGetFontFamiliesReply::MakePage(faces, 0, buffer.size()).Families, expected);
    EXPECT_THROW(MsgGetFontFamiliesReply::MakePage(faces, 0, limit - 1), std::system_error);
    EXPECT_THROW(MsgGetFontFamiliesReply::MakePage(faces, faces.size() + 1, limit), std::system_error);
    EXPECT_TRUE(MsgGetFontFamiliesReply::MakePage({}, 0, limit).Families.empty());
}
