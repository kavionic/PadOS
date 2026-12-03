// This file is part of PadOS.
//
// Copyright (c) 2026 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////

#include <type_traits>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

#include <GUI/Region.h>
#include <Ptr/WeakPtr.h>

namespace pados_tests_region
{

static_assert(std::is_nothrow_move_constructible_v<PRegion>);
static_assert(std::is_nothrow_move_assignable_v<PRegion>);

void ExpectRegionIdentity(const Ptr<PRegion>& region, const WeakPtr<PRegion>& weakRegion, int referenceCount)
{
    EXPECT_EQ(weakRegion.Lock(), region);
    EXPECT_EQ(region->GetPtrCount(), referenceCount);
}

TEST(Region, CopiesRectanglesIndependently)
{
    PRegion source;
    source.m_Rects = {PIRect(1, 2, 30, 40), PIRect(50, 60, 70, 80)};
    const std::vector<PIRect> expected = source.m_Rects;
    PRegion constructed(source);
    PRegion assigned(PIRect(100, 110, 120, 130));
    assigned = source;
    PRegion set(PIRect(200, 210, 220, 230));
    set.Set(source);
    source.Clear();
    EXPECT_EQ(constructed.m_Rects, expected);
    EXPECT_EQ(assigned.m_Rects, expected);
    EXPECT_EQ(set.m_Rects, expected);
    constructed.Clear();
    EXPECT_EQ(assigned.m_Rects, expected);
    EXPECT_EQ(set.m_Rects, expected);
}

TEST(Region, MovesAndSwapTransferRectangleStorage)
{
    PRegion source;
    source.m_Rects = {PIRect(1, 2, 30, 40), PIRect(50, 60, 70, 80)};
    const std::vector<PIRect> expected = source.m_Rects;
    const PIRect* storage = source.m_Rects.data();
    PRegion constructed(std::move(source));
    EXPECT_EQ(constructed.m_Rects.data(), storage);
    EXPECT_EQ(constructed.m_Rects, expected);
    EXPECT_TRUE(source.IsEmpty());
    PRegion assigned(PIRect(100, 110, 120, 130));
    assigned = std::move(constructed);
    EXPECT_EQ(assigned.m_Rects.data(), storage);
    EXPECT_EQ(assigned.m_Rects, expected);
    EXPECT_TRUE(constructed.IsEmpty());
    PRegion separate;
    assigned.Swap(separate);
    EXPECT_EQ(separate.m_Rects.data(), storage);
    EXPECT_EQ(separate.m_Rects, expected);
    EXPECT_TRUE(assigned.IsEmpty());
}

TEST(Region, CopiesMovesAndSwapPreserveReferenceIdentity)
{
    Ptr<PRegion> first = ptr_new<PRegion>(PIRect(1, 2, 30, 40));
    const Ptr<PRegion> firstAlias = first;
    const WeakPtr<PRegion> firstWeak(first);
    Ptr<PRegion> second = ptr_new<PRegion>(PIRect(50, 60, 70, 80));
    const Ptr<PRegion> secondAlias = second;
    const WeakPtr<PRegion> secondWeak(second);
    const PIRect* firstStorage = first->m_Rects.data();
    Ptr<PRegion> copied = ptr_new<PRegion>(*first);
    EXPECT_NE(copied->m_Rects.data(), firstStorage);
    EXPECT_EQ(first->m_Rects.data(), firstStorage);
    const WeakPtr<PRegion> copiedWeak(copied);
    ExpectRegionIdentity(first, firstWeak, 2);
    ExpectRegionIdentity(copied, copiedWeak, 1);
    copied.Reset();
    EXPECT_EQ(copiedWeak.Lock(), nullptr);
    ExpectRegionIdentity(first, firstWeak, 2);
    Ptr<PRegion> moved = ptr_new<PRegion>(std::move(*first));
    EXPECT_EQ(moved->m_Rects.data(), firstStorage);
    EXPECT_TRUE(first->IsEmpty());
    const WeakPtr<PRegion> movedWeak(moved);
    ExpectRegionIdentity(first, firstWeak, 2);
    ExpectRegionIdentity(moved, movedWeak, 1);
    moved.Reset();
    EXPECT_EQ(movedWeak.Lock(), nullptr);
    ExpectRegionIdentity(first, firstWeak, 2);
    *first = *second;
    ExpectRegionIdentity(first, firstWeak, 2);
    ExpectRegionIdentity(second, secondWeak, 2);
    *first = std::move(*second);
    ExpectRegionIdentity(first, firstWeak, 2);
    ExpectRegionIdentity(second, secondWeak, 2);
    first->Swap(*second);
    ExpectRegionIdentity(first, firstWeak, 2);
    ExpectRegionIdentity(second, secondWeak, 2);
    first->Set(*second);
    ExpectRegionIdentity(first, firstWeak, 2);
    ExpectRegionIdentity(second, secondWeak, 2);
}

TEST(Region, EqualityUsesStoredOrderAndSelfOperationsPreserveContents)
{
    const PIRect first(1, 2, 30, 40);
    const PIRect second(50, 60, 70, 80);
    PRegion region;
    region.m_Rects = {first, second};
    const PRegion expected(region);
    PRegion reordered;
    reordered.m_Rects = {second, first};
    EXPECT_EQ(region, expected);
    EXPECT_NE(region, reordered);
    EXPECT_EQ(PRegion(), PRegion());
    PRegion& alias = region;
    region = alias;
    EXPECT_EQ(region, expected);
    region = std::move(alias);
    EXPECT_EQ(region, expected);
    region.Swap(alias);
    EXPECT_EQ(region, expected);
    region.Set(alias);
    EXPECT_EQ(region, expected);
}

} // namespace pados_tests_region
