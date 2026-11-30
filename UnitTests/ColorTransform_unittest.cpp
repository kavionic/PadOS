// This file is part of PadOS.
//
// Copyright (c) 2026 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <type_traits>

#include <gtest/gtest.h>

#include <GUI/ColorTransform.h>
#include <RPC/ArgumentPacker.h>
#include <Utils/XMLObjectParser.h>

static_assert(std::is_trivially_copyable_v<PColorTransform>);
static_assert(sizeof(PColorTransform) == 52);
static_assert(PColorTransform().IsIdentity());
static_assert(PColorTransform(PColorTransform().GetMatrix()).IsIdentity());

TEST(PColorTransform, IdentityPreservesEveryChannelAndAlpha)
{
    const PColorTransform transform;
    EXPECT_TRUE(transform.IsIdentity());
    EXPECT_TRUE(transform.IsFinite());
    for (uint32_t value = 0; value <= 255; ++value)
    {
        const PColor color(uint8_t(value), uint8_t(255 - value), uint8_t(value / 2), uint8_t(value));
        EXPECT_EQ(transform.Transform(color).GetColor32(), color.GetColor32());
    }
}

TEST(PColorTransform, IdentityStateFollowsConstructionAssignmentAndComposition)
{
    const PColorTransform& identity = PColorTransform::identity;
    for (size_t index = 0; index < identity.GetMatrix().size(); ++index)
    {
        std::array<float, 12> matrix = identity.GetMatrix();
        matrix[index] += 0.5f;
        const PColorTransform changed(matrix);
        EXPECT_FALSE(changed.IsIdentity());
        PColorTransform copied = changed;
        EXPECT_FALSE(copied.IsIdentity());
        copied = identity;
        EXPECT_TRUE(copied.IsIdentity());
    }

    std::array<float, 12> matrix = identity.GetMatrix();
    matrix[3] = 0.25f;
    const PColorTransform offset(matrix);
    matrix[3] = -0.25f;
    const PColorTransform inverse(matrix);
    EXPECT_FALSE((offset * offset).IsIdentity());
    EXPECT_TRUE((offset * inverse).IsIdentity());
    EXPECT_TRUE((inverse * offset).IsIdentity());
}

TEST(PColorTransform, SerializationPreservesIdentityStateAndMatrix)
{
    const PColorTransform& identity = PColorTransform::identity;
    std::array<float, 12> matrix = identity.GetMatrix();
    matrix[7] = 0.25f;
    const PColorTransform offset(matrix);
    alignas(PColorTransform) std::array<std::byte, sizeof(PColorTransform)> buffer;
    PColorTransform decoded = offset;
    for (const PColorTransform& transform : std::array{identity, offset, identity})
    {
        ASSERT_EQ(PArgumentPacker<PColorTransform>::Write(transform, buffer.data(), buffer.size()), ssize_t(buffer.size()));
        ASSERT_EQ(PArgumentPacker<PColorTransform>::Read(buffer.data(), buffer.size(), &decoded), ssize_t(buffer.size()));
        EXPECT_EQ(decoded.GetMatrix(), transform.GetMatrix());
        EXPECT_EQ(decoded.IsIdentity(), transform.IsIdentity());
        EXPECT_EQ(decoded.Transform(PColor(32, 64, 96, 123)), transform.Transform(PColor(32, 64, 96, 123)));
    }
}

TEST(PColorTransform, OffsetsTintBlackAndClampWithoutChangingAlpha)
{
    const PColorTransform transform(std::array<float, 12>{
        1.0f, 0.0f, 0.0f, 0.5f,
        0.0f, 1.0f, 0.0f, -0.25f,
        0.0f, 0.0f, 1.0f, 1.5f
    });
    EXPECT_FALSE(transform.IsIdentity());
    EXPECT_TRUE(transform.IsFinite());
    EXPECT_EQ(transform.Transform(PColor(0, 0, 0, 37)).GetColor32(), PColor(128, 0, 255, 37).GetColor32());
    EXPECT_EQ(transform.Transform(PColor(255, 255, 255, 0)).GetColor32(), PColor(255, 191, 255, 0).GetColor32());
}

TEST(PColorTransform, GrayscaleMixesChannels)
{
    const PColorTransform transform(std::array<float, 12>{
        1.0f / 3.0f, 1.0f / 3.0f, 1.0f / 3.0f, 0.0f,
        1.0f / 3.0f, 1.0f / 3.0f, 1.0f / 3.0f, 0.0f,
        1.0f / 3.0f, 1.0f / 3.0f, 1.0f / 3.0f, 0.0f
    });
    EXPECT_EQ(transform.Transform(PColor(60, 120, 180, 123)).GetColor32(), PColor(120, 120, 120, 123).GetColor32());
}

TEST(PColorTransform, CompositionAppliesRightHandTransformFirst)
{
    const PColorTransform offset(std::array<float, 12>{
        1.0f, 0.0f, 0.0f, 0.25f,
        0.0f, 1.0f, 0.0f, 0.0f,
        0.0f, 0.0f, 1.0f, 0.0f
    });
    const PColorTransform scale(std::array<float, 12>{
        0.5f, 0.0f, 0.0f, 0.0f,
        0.0f, 0.5f, 0.0f, 0.0f,
        0.0f, 0.0f, 0.5f, 0.0f
    });
    const PColor color(0, 0, 0, 97);
    EXPECT_EQ((scale * offset).Transform(color).GetColor32(), PColor(32, 0, 0, 97).GetColor32());
    EXPECT_EQ((offset * scale).Transform(color).GetColor32(), PColor(64, 0, 0, 97).GetColor32());
    EXPECT_EQ(offset * PColorTransform::identity, offset);
    EXPECT_EQ(PColorTransform::identity * offset, offset);
}

TEST(PColorTransform, CompositionClampsOnlyAfterBothTransforms)
{
    const PColorTransform local(std::array<float, 12>{
        2.0f, 0.0f, 0.0f, -0.25f,
        0.0f, 1.0f, 0.0f, 0.0f,
        0.0f, 0.0f, 1.0f, 0.0f
    });
    const PColorTransform parent(std::array<float, 12>{
        0.5f, 0.0f, 0.0f, 0.25f,
        0.0f, 1.0f, 0.0f, 0.0f,
        0.0f, 0.0f, 1.0f, 0.0f
    });
    const PColor color(0, 0, 0);
    EXPECT_EQ((parent * local).Transform(color).GetRed(), 32);
    EXPECT_EQ(parent.Transform(local.Transform(color)).GetRed(), 64);
}

TEST(PColorTransform, CompositionPreservesChannelMixing)
{
    const PColorTransform local(std::array<float, 12>{
        0.0f, 0.0f, 1.0f, 0.0f,
        1.0f, 0.0f, 0.0f, 0.0f,
        0.0f, 1.0f, 0.0f, 0.0f
    });
    const PColorTransform parent(std::array<float, 12>{
        0.5f, 0.5f, 0.0f, 0.0f,
        0.0f, 0.5f, 0.5f, 0.0f,
        0.5f, 0.0f, 0.5f, 0.0f
    });
    const PColor color(80, 120, 200, 91);
    EXPECT_EQ((parent * local).Transform(color).GetColor32(), PColor(140, 100, 160, 91).GetColor32());
}

TEST(PColorTransform, NonFiniteCoefficientsAreRejectedByValidation)
{
    const PColorTransform& identity = PColorTransform::identity;
    for (size_t index = 0; index < identity.GetMatrix().size(); ++index)
    {
        std::array<float, 12> matrix = identity.GetMatrix();
        matrix[index] = std::numeric_limits<float>::infinity();
        EXPECT_FALSE(PColorTransform(matrix).IsFinite());
        matrix[index] = std::numeric_limits<float>::quiet_NaN();
        EXPECT_FALSE(PColorTransform(matrix).IsFinite());
    }
}

TEST(PColorTransform, ExtremeArithmeticClampsBeforeIntegerConversion)
{
    const float maximum = std::numeric_limits<float>::max();
    const PColorTransform transform(std::array<float, 12>{
        maximum, 0.0f, 0.0f, maximum,
        0.0f, -maximum, 0.0f, -maximum,
        maximum, maximum, 0.0f, 0.0f
    });
    EXPECT_TRUE(transform.IsFinite());
    EXPECT_EQ(transform.Transform(PColor(255, 255, 255, 83)).GetColor32(), PColor(255, 0, 255, 83).GetColor32());
}

TEST(PColorTransform, XMLParserPreservesMatrixOrderAndIdentityState)
{
    const std::array<float, 12> matrix = {
        1.0f, 2.0f, 3.0f, 0.25f,
        4.0f, 5.0f, 6.0f, -0.5f,
        7.0f, 8.0f, 9.0f, 0.125f
    };
    PColorTransform transform;
    ASSERT_TRUE(p_xml_object_parser::parse(" \tColorTransform(1, 2, 3, 0.25, 4, 5, 6, -0.5, 7, 8, 9, 0.125)\n", transform));
    EXPECT_EQ(transform.GetMatrix(), matrix);
    EXPECT_FALSE(transform.IsIdentity());
    EXPECT_TRUE(transform.IsFinite());

    ASSERT_TRUE(p_xml_object_parser::parse("ColorTransform(1e0, 0, 0, 0, 0, 1.0, 0, 0, 0, 0, 1, 0)", transform));
    EXPECT_EQ(transform, PColorTransform::identity);
    EXPECT_TRUE(transform.IsIdentity());
}

TEST(PColorTransform, XMLParserRejectsInvalidMatricesWithoutChangingTheOutput)
{
    const PColorTransform original(std::array<float, 12>{
        1.0f, 0.0f, 0.0f, 0.25f,
        0.0f, 1.0f, 0.0f, 0.0f,
        0.0f, 0.0f, 1.0f, 0.0f
    });
    for (const char* text : {
        "",
        "Matrix(1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0)",
        "ColorTransform(1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1)",
        "ColorTransform(1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0)",
        "ColorTransform(1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0",
        "ColorTransform(1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0) trailing",
        "ColorTransform(1 0 0 0 0 1 0 0 0 0 1 0)",
        "ColorTransform(nan, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0)",
        "ColorTransform(1, 0, 0, 0, 0, inf, 0, 0, 0, 0, 1, 0)",
        "ColorTransform(1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, -inf)",
        "ColorTransform(1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1e39, 0)"})
    {
        SCOPED_TRACE(text);
        PColorTransform transform = original;
        EXPECT_FALSE(p_xml_object_parser::parse(text, transform));
        EXPECT_EQ(transform, original);
    }
}
