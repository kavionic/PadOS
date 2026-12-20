// This file is part of PadOS.
//
// Copyright (c) 2026 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////

#include <gtest/gtest.h>

#include <Kernel/Logging/LogArchiveIndex.h>

namespace kernel
{

TEST(LogArchiveIndex, KeepsHistoryCursorsStableAcrossConcurrentRollovers)
{
    KLogArchiveIndex index;
    index.Initialize(4);
    const int64_t first = index.GetRange().Current;
    for (int slot : {0, -1, -2})
    {
        ASSERT_EQ(index.NextSlot(), slot);
        index.ArchiveCurrent(slot);
    }

    const std::vector<KLogArchiveIndex::Move> batch = index.PlanRotation();
    ASSERT_EQ(batch.size(), 3u);
    EXPECT_EQ(batch[0].Source, 0);
    EXPECT_EQ(batch[0].Destination, 2);
    index.Apply(batch[0]);
    EXPECT_EQ(index.GetSlot(first), 2);

    // A new rollover cannot use .0 while earlier letters are pending.
    ASSERT_EQ(index.NextSlot(), -3);
    index.ArchiveCurrent(-3);
    index.Apply(batch[1]);
    EXPECT_EQ(index.GetSlot(first + 1), 1);
    EXPECT_EQ(index.NextSlot(), -4);
    index.Apply(batch[2]);
    EXPECT_EQ(index.GetSlot(first + 2), 0);
    EXPECT_EQ(index.GetSlot(first + 3), -3);
    EXPECT_TRUE(index.HasPending());

    for (const KLogArchiveIndex::Move& move : index.PlanRotation()) {
        index.Apply(move);
    }
    EXPECT_FALSE(index.HasPending());
    EXPECT_EQ(index.GetRange().Oldest, first);
    EXPECT_EQ(index.GetRange().Current, first + 4);
    for (int i = 0; i < 4; ++i) {
        EXPECT_EQ(index.GetSlot(first + i), 3 - i);
    }
}

TEST(LogArchiveIndex, ExpiresOldestFilesBeforeShiftingMultipleSlots)
{
    KLogArchiveIndex index;
    index.Initialize(4);
    for (const char* suffix : {"3", "0a", "1", "2", "0b", "0"}) {
        index.AddSuffix(suffix);
    }
    const std::vector<KLogArchiveIndex::Move> batch = index.PlanRotation();
    ASSERT_EQ(batch.size(), 6u);
    EXPECT_EQ(index.GetRange().Oldest, -4);
    for (size_t i = 0; i < batch.size(); ++i)
    {
        if (i < 2)
        {
            EXPECT_EQ(batch[i].Source, 3 - int(i));
            EXPECT_FALSE(batch[i].Destination);
        }
        else
        {
            EXPECT_EQ(batch[i].Destination, 5 - int(i));
        }
        index.Apply(batch[i]);
        for (int64_t sequence = -4; sequence < -1; ++sequence) {
            EXPECT_GT(index.GetSlot(sequence), index.GetSlot(sequence + 1));
        }
    }
    EXPECT_TRUE(index.PlanRotation().empty());
}

TEST(LogArchiveIndex, RecoversGapsAndPartiallyInstalledLettersAfterRestart)
{
    KLogArchiveIndex index;
    index.Initialize(6);
    for (const char* suffix : {"0b", "0a", "0", "1", "4", "5", "6", "00", "0A", "0ba", "1c", "-1", "2.tmp", ""}) {
        index.AddSuffix(suffix);
    }
    const std::vector<KLogArchiveIndex::Move> batch = index.PlanRotation();
    ASSERT_EQ(batch.size(), 4u);
    EXPECT_EQ(batch.front().Source, 1);
    EXPECT_EQ(batch.front().Destination, 3);
    EXPECT_EQ(batch.back().Source, -2);
    EXPECT_EQ(batch.back().Destination, 0);

    KLogArchiveIndex restarted;
    restarted.Initialize(6);
    for (const char* suffix : {"0b", "1", "2", "3", "4", "5"}) {
        restarted.AddSuffix(suffix);
    }
    EXPECT_EQ(restarted.NextSlot(), -3);
    const std::vector<KLogArchiveIndex::Move> remaining = restarted.PlanRotation();
    ASSERT_EQ(remaining.size(), 1u);
    EXPECT_EQ(remaining[0].Source, -2);
    EXPECT_EQ(remaining[0].Destination, 0);
    restarted.Apply(remaining[0]);
    EXPECT_EQ(restarted.NextSlot(), -1);
}

TEST(LogArchiveIndex, ExhaustedLettersBecomeAvailableAfterDraining)
{
    KLogArchiveIndex index;
    index.Initialize(100);
    for (int i = 0; i <= 26; ++i)
    {
        ASSERT_EQ(index.NextSlot(), -i);
        index.ArchiveCurrent(-i);
    }
    EXPECT_FALSE(index.NextSlot());
    for (const KLogArchiveIndex::Move& move : index.PlanRotation()) {
        index.Apply(move);
    }
    EXPECT_FALSE(index.HasPending());
    EXPECT_EQ(index.NextSlot(), -1);
    EXPECT_EQ(index.GetSlot(0), 26);
    EXPECT_EQ(index.GetSlot(26), 0);
}

} // namespace kernel
