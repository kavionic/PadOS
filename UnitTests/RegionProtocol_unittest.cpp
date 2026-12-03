// This file is part of PadOS.
//
// Copyright (c) 2026 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////

#include <array>
#include <cstring>
#include <vector>

#include <gtest/gtest.h>

#include <ApplicationServer/RegionProtocol.h>
#include <Ptr/WeakPtr.h>

TEST(RegionProtocol, RoundTripsRectanglesWithIndependentOwnership)
{
    PRegion original(PIRect(1, 2, 11, 12));
    original.m_Rects.emplace_back(21, 22, 31, 32);
    const std::vector<PIRect> expected = original.m_Rects;
    alignas(uint32_t) std::array<uint8_t, 128> buffer{};
    const size_t length = PArgumentPacker<PRegion>::GetSize(original);
    ASSERT_LE(length, buffer.size());
    ASSERT_EQ(PArgumentPacker<PRegion>::Write(original, buffer.data(), length), ssize_t(length));
    original.Clear();

    PRegion restored;
    ASSERT_EQ(PArgumentPacker<PRegion>::Read(buffer.data(), length, &restored), ssize_t(length));
    buffer.fill(0);
    EXPECT_EQ(restored.m_Rects, expected);
    EXPECT_TRUE(original.IsEmpty());
}

TEST(RegionProtocol, EmptyRegionClearsExistingRectangles)
{
    const PRegion original;
    alignas(uint32_t) std::array<uint8_t, 128> buffer{};
    const size_t length = PArgumentPacker<PRegion>::GetSize(original);
    ASSERT_EQ(length, sizeof(uint32_t));
    ASSERT_EQ(PArgumentPacker<PRegion>::Write(original, buffer.data(), length), ssize_t(length));

    PRegion restored(PIRect(1, 2, 11, 12));
    ASSERT_EQ(PArgumentPacker<PRegion>::Read(buffer.data(), length, &restored), ssize_t(length));
    EXPECT_TRUE(restored.IsEmpty());
}

TEST(RegionProtocol, UsesTheRectangleVectorWireFormat)
{
    PRegion original(PIRect(1, 2, 11, 12));
    original.m_Rects.emplace_back(21, 22, 31, 32);
    alignas(uint32_t) std::array<uint8_t, 128> regionBuffer{};
    alignas(uint32_t) std::array<uint8_t, 128> vectorBuffer{};
    const size_t length = PArgumentPacker<PRegion>::GetSize(original);
    ASSERT_LE(length, regionBuffer.size());
    ASSERT_EQ(length, PArgumentPacker<std::vector<PIRect>>::GetSize(original.m_Rects));
    ASSERT_EQ(PArgumentPacker<PRegion>::Write(original, regionBuffer.data(), length), ssize_t(length));
    ASSERT_EQ(PArgumentPacker<std::vector<PIRect>>::Write(original.m_Rects, vectorBuffer.data(), length), ssize_t(length));
    EXPECT_EQ(std::memcmp(regionBuffer.data(), vectorBuffer.data(), length), 0);

    PRegion restoredRegion;
    std::vector<PIRect> restoredRectangles;
    ASSERT_EQ(PArgumentPacker<PRegion>::Read(vectorBuffer.data(), length, &restoredRegion), ssize_t(length));
    ASSERT_EQ(PArgumentPacker<std::vector<PIRect>>::Read(regionBuffer.data(), length, &restoredRectangles), ssize_t(length));
    EXPECT_EQ(restoredRegion.m_Rects, original.m_Rects);
    EXPECT_EQ(restoredRectangles, original.m_Rects);
}

TEST(RegionProtocol, RejectsTruncatedDataAndShortWrites)
{
    PRegion original(PIRect(1, 2, 11, 12));
    original.m_Rects.emplace_back(21, 22, 31, 32);
    alignas(uint32_t) std::array<uint8_t, 128> buffer{};
    alignas(uint32_t) std::array<uint8_t, 128> shortBuffer{};
    shortBuffer.fill(0xa5);
    const std::array<uint8_t, 128> unchangedBuffer = shortBuffer;
    const size_t length = PArgumentPacker<PRegion>::GetSize(original);
    ASSERT_LE(length, buffer.size());
    ASSERT_EQ(PArgumentPacker<PRegion>::Write(original, buffer.data(), length), ssize_t(length));

    PRegion restored;
    for (size_t shortLength = 0; shortLength < length; ++shortLength)
    {
        EXPECT_EQ(PArgumentPacker<PRegion>::Read(buffer.data(), shortLength, &restored), -1);
        EXPECT_EQ(PArgumentPacker<PRegion>::Write(original, shortBuffer.data(), shortLength), -1);
        EXPECT_EQ(shortBuffer, unchangedBuffer);
    }
}

TEST(RegionProtocol, DecodingPreservesManagedObjectIdentity)
{
    PRegion original(PIRect(1, 2, 11, 12));
    original.m_Rects.emplace_back(21, 22, 31, 32);
    alignas(uint32_t) std::array<uint8_t, 128> buffer{};
    const size_t length = PArgumentPacker<PRegion>::GetSize(original);
    ASSERT_LE(length, buffer.size());
    ASSERT_EQ(PArgumentPacker<PRegion>::Write(original, buffer.data(), length), ssize_t(length));

    Ptr<PRegion> restored = ptr_new<PRegion>(PIRect(41, 42, 51, 52));
    Ptr<PRegion> secondOwner = restored;
    const WeakPtr<PRegion> weak(restored);
    ASSERT_EQ(restored->GetPtrCount(), 2);
    ASSERT_EQ(PArgumentPacker<PRegion>::Read(buffer.data(), length, &*restored), ssize_t(length));
    EXPECT_EQ(restored->m_Rects, original.m_Rects);
    EXPECT_EQ(weak.Lock(), restored);
    EXPECT_EQ(restored->GetPtrCount(), 2);

    secondOwner.Reset();
    EXPECT_EQ(restored->GetPtrCount(), 1);
    restored.Reset();
    EXPECT_EQ(weak.Lock(), nullptr);
}
