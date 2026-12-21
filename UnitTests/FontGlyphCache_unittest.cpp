// This file is part of PadOS.
//
// Copyright (c) 2026 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////

#include <algorithm>
#include <array>
#include <cstdint>
#include <limits>
#include <stdexcept>
#include <string_view>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

#include <App/Application.h>
#include <ApplicationServer/Fonts/FontGlyphCache.h>
#include <ApplicationServer/Fonts/ServerFontGlyphTable.h>
#include <GUI/Bitmap.h>
#include <GUI/Color.h>
#include <GUI/Font.h>
#include <GUI/View.h>
#include <Math/Misc.h>
#include <System/ExceptionHandling.h>
#include <Utils/String.h>

#include "GUITest.h"

class FontGlyphCacheTest : public ::testing::Test
{
protected:
    Ptr<PServerFontGlyph> MakeGlyph(PServerFontGlyphTable& owner, FT_UInt glyphIndex, bool empty = false)
    {
        FT_GlyphSlotRec slot{};
        slot.glyph_index = glyphIndex;
        slot.advance.x = 256;
        slot.advance.y = -64;
        slot.metrics.horiAdvance = 192;
        slot.bitmap_left = -1;
        slot.bitmap_top = 2;
        if (!empty)
        {
            slot.bitmap.width = 2;
            slot.bitmap.rows = 2;
            slot.bitmap.pitch = 3;
            slot.bitmap.pixel_mode = FT_PIXEL_MODE_GRAY;
            slot.bitmap.num_grays = 256;
            slot.bitmap.buffer = m_Raster.data();
        }
        return PServerFontGlyph::Create(owner, &slot, false);
    }

    static size_t GetMemoryBudget(size_t glyphCount, size_t fontCount = 1, size_t rasterSize = 4)
    {
        const size_t buckets = PServerFontGlyphTable::INITIAL_BUCKET_COUNT * sizeof(Ptr<PServerFontGlyph>);
        return fontCount * (sizeof(PServerFontGlyphTable) + PFontGlyphCache::GetAllocationMemorySize(buckets))
            + glyphCount * PFontGlyphCache::GetAllocationMemorySize(sizeof(PServerFontGlyph) + rasterSize);
    }

    static std::vector<uint32_t> FindBucketCharacters(size_t count, size_t bucketCount, size_t index)
    {
        std::vector<uint32_t> characters;
        for (uint32_t character = 128; characters.size() < count; ++character)
        {
            if (PDisplayFontCache::GetBucketIndex(character, bucketCount) == index) {
                characters.push_back(character);
            }
        }
        return characters;
    }

    std::array<uint8_t, 6> m_Raster = {0, 128, 17, 255, 64, 19};
};

TEST_F(FontGlyphCacheTest, CopiesPackedCoverageIntoTheSharedDisplayRecord)
{
    Ptr<PFontGlyphCache> cache = ptr_new<PFontGlyphCache>();
    PServerFontGlyphTable table(cache);
    Ptr<PServerFontGlyph> glyph = MakeGlyph(table, 2);
    m_Raster.fill(42);
    ASSERT_EQ(glyph->GetRasterSize(), 4);
    EXPECT_EQ(glyph->GetMemorySize(), PFontGlyphCache::GetAllocationMemorySize(sizeof(PServerFontGlyph) + 4));
    EXPECT_EQ(glyph->Bounds, PIRect(-1, -2, 1, 0));
    EXPECT_EQ(glyph->Advance, PPoint(4.0f, 1.0f));
    EXPECT_FLOAT_EQ(glyph->Width, 3.0f);
    EXPECT_EQ(glyph->GlyphIndex, 2);
    const uint8_t expected[] = {0, 128, 255, 64};
    for (size_t index = 0; index < std::size(expected); ++index) {
        EXPECT_EQ(glyph->Raster[index], expected[index]);
    }
    table.StoreGlyph(glyph);
    table.AddCharacter(*glyph, 'A');
    EXPECT_EQ(table.FindGlyph('A'), static_cast<const PDisplayFontGlyph*>(ptr_raw_pointer_cast(glyph)));
    EXPECT_EQ(table.FindGlyphIndex(2), glyph);
}

TEST_F(FontGlyphCacheTest, EmptyRenderedGlyphsKeepTheirAdvanceWithoutRasterStorage)
{
    Ptr<PFontGlyphCache> cache = ptr_new<PFontGlyphCache>();
    PServerFontGlyphTable table(cache);
    Ptr<PServerFontGlyph> glyph = MakeGlyph(table, 3, true);
    table.StoreGlyph(glyph);
    table.AddCharacter(*glyph, ' ');
    ASSERT_NE(table.FindGlyph(' '), nullptr);
    EXPECT_EQ(glyph->Raster, nullptr);
    EXPECT_EQ(glyph->GetRasterSize(), 0);
    EXPECT_EQ(glyph->GetMemorySize(), PFontGlyphCache::GetAllocationMemorySize(sizeof(PServerFontGlyph)));
    EXPECT_FALSE(glyph->Bounds.IsValid());
    EXPECT_EQ(table.FindGlyph(' ')->Advance, PPoint(4.0f, 1.0f));
}

TEST_F(FontGlyphCacheTest, GlyphsWithoutRastersStillConsumeTheMemoryBudget)
{
    const size_t budget = GetMemoryBudget(1, 1, 0);
    Ptr<PFontGlyphCache> cache = ptr_new<PFontGlyphCache>(budget);
    PServerFontGlyphTable table(cache);
    Ptr<PServerFontGlyph> first = MakeGlyph(table, 1, true);
    Ptr<PServerFontGlyph> second = MakeGlyph(table, 2, true);
    table.StoreGlyph(first);
    table.AddCharacter(*first, ' ');
    EXPECT_EQ(cache->GetMemoryUsage(), budget);
    table.StoreGlyph(second);
    table.AddCharacter(*second, '\t');
    EXPECT_GT(cache->GetMemoryUsage(), budget);
    cache->Trim();
    EXPECT_EQ(table.FindCharacter(' '), nullptr);
    EXPECT_EQ(table.FindCharacter('\t'), second);
    EXPECT_EQ(cache->GetMemoryUsage(), budget);
}

TEST_F(FontGlyphCacheTest, MemoryBudgetAllowsMoreThan4096Glyphs)
{
    constexpr size_t MEMORY_BUDGET = 2 * 1024 * 1024;
    constexpr FT_UInt GLYPH_COUNT = 4097;
    Ptr<PFontGlyphCache> cache = ptr_new<PFontGlyphCache>(MEMORY_BUDGET);
    PServerFontGlyphTable table(cache);
    for (FT_UInt glyphIndex = 1; glyphIndex <= GLYPH_COUNT; ++glyphIndex) {
        table.StoreGlyph(MakeGlyph(table, glyphIndex, true));
    }
    ASSERT_LE(cache->GetMemoryUsage(), MEMORY_BUDGET);
    const size_t memoryUsage = cache->GetMemoryUsage();
    cache->Trim();
    EXPECT_EQ(cache->GetMemoryUsage(), memoryUsage);
    for (FT_UInt glyphIndex = 1; glyphIndex <= GLYPH_COUNT; ++glyphIndex) {
        EXPECT_NE(table.FindGlyphIndex(glyphIndex), nullptr);
    }
}

TEST_F(FontGlyphCacheTest, EmptyIndexesReleaseTheirAllocatedMemory)
{
    Ptr<PFontGlyphCache> cache = ptr_new<PFontGlyphCache>();
    EXPECT_EQ(cache->GetMemoryUsage(), 0);
    {
        PServerFontGlyphTable table(cache);
        EXPECT_EQ(cache->GetMemoryUsage(), sizeof(PServerFontGlyphTable));
        Ptr<PServerFontGlyph> ascii = MakeGlyph(table, 1);
        table.StoreGlyph(ascii);
        table.AddCharacter(*ascii, 'A');
        const size_t asciiUsage = cache->GetMemoryUsage();
        Ptr<PServerFontGlyph> unicode = MakeGlyph(table, 2);
        table.StoreGlyph(unicode);
        table.AddCharacter(*unicode, 0x100);
        ASSERT_NE(table.GetCharacters(), nullptr);
        EXPECT_GT(cache->GetMemoryUsage(), asciiUsage + unicode->GetMemorySize());
        table.EraseGlyph(*unicode);
        EXPECT_EQ(table.GetCharacters(), nullptr);
        EXPECT_EQ(table.GetCharacterBucketCount(), 0);
        EXPECT_EQ(cache->GetMemoryUsage(), asciiUsage);
        EXPECT_EQ(table.FindCharacter('A'), ascii);
        table.EraseGlyph(*ascii);
        EXPECT_EQ(table.GetMemorySize(), sizeof(PServerFontGlyphTable));
        EXPECT_EQ(cache->GetMemoryUsage(), sizeof(PServerFontGlyphTable));
    }
    EXPECT_EQ(cache->GetMemoryUsage(), 0);
}

TEST_F(FontGlyphCacheTest, EvictionRemovesInlineAndOverflowAliasesIncludingAscii)
{
    Ptr<PFontGlyphCache> cache = ptr_new<PFontGlyphCache>(GetMemoryBudget(1));
    PServerFontGlyphTable table(cache);
    Ptr<PServerFontGlyph> shared = MakeGlyph(table, 2);
    table.StoreGlyph(shared);
    const uint32_t aliases[] = {0, 'A', 0x100, 0x200, 0x300, 0x400, 0x500};
    for (uint32_t character : aliases)
    {
        table.AddCharacter(*shared, character);
        EXPECT_EQ(table.FindCharacter(character), shared);
    }
    ASSERT_EQ(shared->GetCharacters().size(), std::size(aliases));
    for (size_t index = 0; index < std::size(aliases); ++index) {
        EXPECT_EQ(shared->GetCharacters()[index].Character, aliases[index]);
    }
    Ptr<PServerFontGlyph> replacement = MakeGlyph(table, 1);
    table.StoreGlyph(replacement);
    table.AddCharacter(*replacement, 'B');
    cache->Trim();
    for (uint32_t character : aliases) {
        EXPECT_EQ(table.FindGlyph(character), nullptr);
    }
    EXPECT_EQ(table.FindGlyphIndex(2), nullptr);
    EXPECT_EQ(table.FindCharacter('B'), replacement);
    EXPECT_EQ(shared->GetNextCachedGlyph(), nullptr);
    EXPECT_EQ(shared->Raster[2], 255);
}

TEST_F(FontGlyphCacheTest, MissingCharactersDoNotGrowIndexesOrConsumeAdditionalMemory)
{
    Ptr<PFontGlyphCache> cache = ptr_new<PFontGlyphCache>(GetMemoryBudget(2));
    PServerFontGlyphTable table(cache);
    Ptr<PServerFontGlyph> supported = MakeGlyph(table, 1);
    Ptr<PServerFontGlyph> missing = MakeGlyph(table, 0);
    table.StoreGlyph(supported);
    table.AddCharacter(*supported, 'A');
    table.StoreGlyph(missing);
    const size_t memoryUsage = cache->GetMemoryUsage();
    cache->PinGlyph(*missing);
    PScopeExit releasePin([cache, missing] { cache->UnpinGlyph(*missing); });
    table.AddCharacter(*missing, 0);
    table.AddCharacter(*missing, 127);
    for (uint32_t character = 0x1000; character < 0x3000; ++character) {
        table.AddCharacter(*missing, character);
    }
    cache->Trim();
    EXPECT_EQ(table.GetMissingGlyph(), &*missing);
    EXPECT_TRUE(missing->GetCharacters().empty());
    EXPECT_EQ(table.GetCharacterBucketCount(), 0);
    EXPECT_EQ(table.GetCharacters(), nullptr);
    EXPECT_EQ(table.FindGlyphIndex(0), missing);
    EXPECT_EQ(table.FindCharacter('A'), supported);
    EXPECT_EQ(table.FindCharacter('B'), nullptr);
    EXPECT_EQ(table.FindCharacter(0), nullptr);
    EXPECT_EQ(table.FindCharacter(0x1000), nullptr);
    EXPECT_EQ(cache->GetMemoryUsage(), memoryUsage);
}

TEST_F(FontGlyphCacheTest, MissingGlyphFallbackSurvivesPinningAndClearsOnEviction)
{
    Ptr<PFontGlyphCache> cache = ptr_new<PFontGlyphCache>(GetMemoryBudget(1));
    PServerFontGlyphTable table(cache);
    EXPECT_EQ(table.GetMissingGlyph(), nullptr);
    Ptr<PServerFontGlyph> missing = MakeGlyph(table, 0);
    table.StoreGlyph(missing);
    table.AddCharacter(*missing, 0xfdd0);
    cache->PinGlyph(*missing);
    PScopeExit releasePin([cache, missing]
    {
        if (missing->IsPinned()) {
            cache->UnpinGlyph(*missing);
        }
    });
    Ptr<PServerFontGlyph> other = MakeGlyph(table, 1);
    table.StoreGlyph(other);
    table.AddCharacter(*other, 'A');
    cache->Trim();
    EXPECT_EQ(table.GetMissingGlyph(), &*missing);
    EXPECT_EQ(table.FindGlyphIndex(1), nullptr);
    cache->UnpinGlyph(*missing);
    Ptr<PServerFontGlyph> replacement = MakeGlyph(table, 2);
    table.StoreGlyph(replacement);
    table.AddCharacter(*replacement, 'B');
    cache->Trim();
    EXPECT_EQ(table.GetMissingGlyph(), nullptr);
    EXPECT_EQ(table.FindGlyphIndex(0), nullptr);
    EXPECT_EQ(table.FindCharacter('B'), replacement);
    Ptr<PServerFontGlyph> reloaded = MakeGlyph(table, 0);
    table.StoreGlyph(reloaded);
    table.AddCharacter(*reloaded, 0xfdd1);
    cache->Trim();
    EXPECT_EQ(table.GetMissingGlyph(), &*reloaded);
    EXPECT_TRUE(reloaded->GetCharacters().empty());
}

TEST_F(FontGlyphCacheTest, OneLruEvictsAcrossIndependentFontTables)
{
    Ptr<PFontGlyphCache> cache = ptr_new<PFontGlyphCache>(GetMemoryBudget(2, 2));
    PServerFontGlyphTable firstFont(cache);
    PServerFontGlyphTable secondFont(cache);
    Ptr<PServerFontGlyph> first = MakeGlyph(firstFont, 7);
    Ptr<PServerFontGlyph> second = MakeGlyph(secondFont, 7);
    Ptr<PServerFontGlyph> third = MakeGlyph(firstFont, 8);
    firstFont.StoreGlyph(first);
    firstFont.AddCharacter(*first, 'A');
    secondFont.StoreGlyph(second);
    secondFont.AddCharacter(*second, 'A');
    EXPECT_EQ(firstFont.FindGlyphIndex(7), first);
    EXPECT_EQ(secondFont.FindGlyphIndex(7), second);
    cache->TouchGlyph(*first);
    firstFont.StoreGlyph(third);
    firstFont.AddCharacter(*third, 'B');
    cache->Trim();
    EXPECT_EQ(firstFont.FindCharacter('A'), first);
    EXPECT_EQ(firstFont.FindCharacter('B'), third);
    EXPECT_EQ(secondFont.FindCharacter('A'), nullptr);
    EXPECT_EQ(secondFont.FindGlyphIndex(7), nullptr);
}

TEST_F(FontGlyphCacheTest, RetainsPinnedGlyphsAndTheirAliasesUntilRelease)
{
    Ptr<PFontGlyphCache> cache = ptr_new<PFontGlyphCache>(GetMemoryBudget(1));
    PServerFontGlyphTable table(cache);
    Ptr<PServerFontGlyph> first = MakeGlyph(table, 1);
    Ptr<PServerFontGlyph> second = MakeGlyph(table, 2);
    Ptr<PServerFontGlyph> third = MakeGlyph(table, 3);
    PScopeExit releasePins([cache, first, third]
    {
        if (first->IsPinned()) {
            cache->UnpinGlyph(*first);
        }
        if (third->IsPinned()) {
            cache->UnpinGlyph(*third);
        }
        cache->Trim();
    });
    table.StoreGlyph(first);
    table.AddCharacter(*first, 'A');
    cache->PinGlyph(*first);
    table.StoreGlyph(second);
    table.AddCharacter(*second, 'B');
    cache->Trim();
    EXPECT_EQ(table.FindCharacter('A'), first);
    EXPECT_EQ(table.FindCharacter('B'), nullptr);
    table.StoreGlyph(third);
    table.AddCharacter(*third, 'C');
    cache->PinGlyph(*third);
    cache->Trim();
    EXPECT_EQ(table.FindCharacter('A'), first);
    EXPECT_EQ(table.FindCharacter('C'), third);
    cache->UnpinGlyph(*first);
    cache->Trim();
    EXPECT_EQ(table.FindCharacter('A'), nullptr);
    EXPECT_EQ(first->Raster[2], 255);
    EXPECT_EQ(table.FindCharacter('C'), third);
}

TEST_F(FontGlyphCacheTest, AliasCapacityCountsAgainstMemoryBudgetEvenForOneGlyph)
{
    const size_t characterBuckets = PServerFontGlyphTable::INITIAL_BUCKET_COUNT * sizeof(const PDisplayFontGlyph*);
    const size_t budget = GetMemoryBudget(1) + PFontGlyphCache::GetAllocationMemorySize(characterBuckets)
        + PFontGlyphCache::GetAllocationMemorySize(2 * sizeof(PDisplayFontCharacter));
    Ptr<PFontGlyphCache> cache = ptr_new<PFontGlyphCache>(budget);
    PServerFontGlyphTable table(cache);
    Ptr<PServerFontGlyph> shared = MakeGlyph(table, 2);
    table.StoreGlyph(shared);
    cache->PinGlyph(*shared);
    PScopeExit releasePin([cache, shared]
    {
        if (shared->IsPinned()) {
            cache->UnpinGlyph(*shared);
        }
    });
    for (uint32_t character = 0x100; character < 0x103; ++character) {
        table.AddCharacter(*shared, character);
    }
    // Three aliases reserve four slots; charge the unused slot as well.
    const size_t expectedSize = PFontGlyphCache::GetAllocationMemorySize(sizeof(PServerFontGlyph) + 4)
        + PFontGlyphCache::GetAllocationMemorySize(4 * sizeof(PDisplayFontCharacter));
    EXPECT_EQ(shared->GetMemorySize(), expectedSize);
    EXPECT_EQ(cache->GetMemoryUsage(), table.GetMemorySize() + expectedSize);
    EXPECT_GT(cache->GetMemoryUsage(), budget);
    cache->Trim();
    EXPECT_EQ(table.FindCharacter(0x100), shared);
    cache->UnpinGlyph(*shared);
    cache->Trim();
    for (uint32_t character = 0x100; character < 0x103; ++character) {
        EXPECT_EQ(table.FindCharacter(character), nullptr);
    }
    EXPECT_EQ(table.FindGlyphIndex(2), nullptr);
    Ptr<PServerFontGlyph> replacement = MakeGlyph(table, 1);
    table.StoreGlyph(replacement);
    for (uint32_t character = 0x200; character < 0x202; ++character) {
        table.AddCharacter(*replacement, character);
    }
    cache->Trim();
    EXPECT_EQ(table.FindCharacter(0x201), replacement);
    EXPECT_EQ(cache->GetMemoryUsage(), budget);
}

TEST_F(FontGlyphCacheTest, DeletionPreservesCollidingGlyphChains)
{
    Ptr<PFontGlyphCache> cache = ptr_new<PFontGlyphCache>();
    PServerFontGlyphTable table(cache);
    std::array<uint32_t, 4> characters;
    size_t count = 0;
    for (uint32_t character = 128; count < characters.size(); ++character)
    {
        if (PDisplayFontCache::GetBucketIndex(character, 16) == 15) {
            characters[count++] = character;
        }
    }
    std::array<Ptr<PServerFontGlyph>, 4> glyphs;
    for (size_t index = 0; index < glyphs.size(); ++index)
    {
        glyphs[index] = MakeGlyph(table, characters[index]);
        table.StoreGlyph(glyphs[index]);
        table.AddCharacter(*glyphs[index], characters[index]);
    }
    ASSERT_EQ(table.GetCharacterBucketCount(), 16);
    table.EraseGlyph(*glyphs[1]);
    table.EraseGlyph(*glyphs[0]);
    EXPECT_EQ(table.FindCharacter(characters[0]), nullptr);
    EXPECT_EQ(table.FindCharacter(characters[1]), nullptr);
    for (size_t index = 2; index < glyphs.size(); ++index)
    {
        EXPECT_EQ(table.FindCharacter(characters[index]), glyphs[index]);
        EXPECT_EQ(table.FindGlyphIndex(characters[index]), glyphs[index]);
    }
    Ptr<PServerFontGlyph> replacement = MakeGlyph(table, characters[0]);
    table.StoreGlyph(replacement);
    table.AddCharacter(*replacement, characters[0]);
    table.EraseGlyph(*glyphs[2]);
    EXPECT_EQ(table.FindCharacter(characters[0]), replacement);
    EXPECT_EQ(table.FindCharacter(characters[3]), glyphs[3]);
}

TEST_F(FontGlyphCacheTest, SameBucketAliasesKeepOneGlyphInTheChain)
{
    Ptr<PFontGlyphCache> cache = ptr_new<PFontGlyphCache>();
    PServerFontGlyphTable table(cache);
    const std::vector<uint32_t> characters = FindBucketCharacters(6, 16, 15);
    Ptr<PServerFontGlyph> tail = MakeGlyph(table, 1);
    Ptr<PServerFontGlyph> shared = MakeGlyph(table, 2);
    Ptr<PServerFontGlyph> head = MakeGlyph(table, 3);
    table.StoreGlyph(tail);
    table.StoreGlyph(shared);
    table.StoreGlyph(head);
    table.AddCharacter(*tail, characters[0]);
    uint32_t ascii = 0;
    while (PDisplayFontCache::GetBucketIndex(ascii, 16) != 15) {
        ++ascii;
    }
    ASSERT_LT(ascii, PDisplayFontCache::ASCII_COUNT);
    table.AddCharacter(*shared, ascii);
    table.AddCharacter(*shared, characters[1]);
    table.AddCharacter(*head, characters[2]);
    table.AddCharacter(*shared, characters[3]);
    table.AddCharacter(*shared, characters[4]);

    ASSERT_EQ(table.GetCharacterBucketCount(), 16);
    ASSERT_EQ(table.GetCharacters()[15], &*head);
    ASSERT_EQ(head->GetCharacters()[0].NextGlyph, &*shared);
    ASSERT_EQ(shared->GetCharacters()[1].NextGlyph, &*tail);
    ASSERT_EQ(tail->GetCharacters()[0].NextGlyph, nullptr);
    EXPECT_EQ(shared->GetCharacters()[0].NextGlyph, nullptr);
    EXPECT_EQ(shared->GetCharacters()[2].NextGlyph, nullptr);
    EXPECT_EQ(shared->GetCharacters()[3].NextGlyph, nullptr);
    EXPECT_EQ(table.FindCharacter(ascii), shared);
    EXPECT_EQ(table.FindCharacter(characters[0]), tail);
    EXPECT_EQ(table.FindCharacter(characters[1]), shared);
    EXPECT_EQ(table.FindCharacter(characters[2]), head);
    EXPECT_EQ(table.FindCharacter(characters[3]), shared);
    EXPECT_EQ(table.FindCharacter(characters[4]), shared);
    EXPECT_EQ(table.FindCharacter(characters[5]), nullptr);

    table.EraseGlyph(*shared);
    ASSERT_EQ(head->GetCharacters()[0].NextGlyph, &*tail);
    EXPECT_EQ(table.FindCharacter(ascii), nullptr);
    EXPECT_EQ(table.FindCharacter(characters[1]), nullptr);
    EXPECT_EQ(table.FindCharacter(characters[3]), nullptr);
    EXPECT_EQ(table.FindCharacter(characters[4]), nullptr);
    EXPECT_EQ(table.FindCharacter(characters[0]), tail);
    table.EraseGlyph(*head);
    ASSERT_EQ(table.GetCharacters()[15], &*tail);
    table.EraseGlyph(*tail);
    EXPECT_EQ(table.GetCharacters(), nullptr);
    EXPECT_EQ(table.GetCharacterBucketCount(), 0);
}

TEST_F(FontGlyphCacheTest, AliasStorageGrowthPreservesLinksInDifferentBuckets)
{
    Ptr<PFontGlyphCache> cache = ptr_new<PFontGlyphCache>();
    PServerFontGlyphTable table(cache);
    const std::vector<uint32_t> firstBucket = FindBucketCharacters(5, 16, 0);
    const std::vector<uint32_t> secondBucket = FindBucketCharacters(4, 16, 1);
    Ptr<PServerFontGlyph> firstTail = MakeGlyph(table, 1);
    Ptr<PServerFontGlyph> secondTail = MakeGlyph(table, 2);
    Ptr<PServerFontGlyph> shared = MakeGlyph(table, 3);
    Ptr<PServerFontGlyph> firstHead = MakeGlyph(table, 4);
    Ptr<PServerFontGlyph> secondHead = MakeGlyph(table, 5);
    table.StoreGlyph(firstTail);
    table.StoreGlyph(secondTail);
    table.StoreGlyph(shared);
    table.StoreGlyph(firstHead);
    table.StoreGlyph(secondHead);
    table.AddCharacter(*firstTail, firstBucket[0]);
    table.AddCharacter(*secondTail, secondBucket[0]);
    table.AddCharacter(*shared, firstBucket[1]);
    ASSERT_EQ(shared->GetCharacters().data(), shared->Characters.Inline);
    table.AddCharacter(*firstHead, firstBucket[2]);
    table.AddCharacter(*shared, secondBucket[1]);
    ASSERT_EQ(shared->GetCharacters().data(), shared->Characters.Heap);
    table.AddCharacter(*secondHead, secondBucket[2]);
    table.AddCharacter(*shared, firstBucket[3]);

    ASSERT_EQ(table.GetCharacterBucketCount(), 16);
    ASSERT_EQ(firstHead->GetCharacters()[0].NextGlyph, &*shared);
    ASSERT_EQ(secondHead->GetCharacters()[0].NextGlyph, &*shared);
    ASSERT_EQ(shared->GetCharacters()[0].NextGlyph, &*firstTail);
    ASSERT_EQ(shared->GetCharacters()[1].NextGlyph, &*secondTail);
    EXPECT_EQ(table.FindCharacter(firstBucket[0]), firstTail);
    EXPECT_EQ(table.FindCharacter(firstBucket[1]), shared);
    EXPECT_EQ(table.FindCharacter(firstBucket[2]), firstHead);
    EXPECT_EQ(table.FindCharacter(firstBucket[3]), shared);
    EXPECT_EQ(table.FindCharacter(secondBucket[0]), secondTail);
    EXPECT_EQ(table.FindCharacter(secondBucket[1]), shared);
    EXPECT_EQ(table.FindCharacter(secondBucket[2]), secondHead);
    EXPECT_EQ(table.FindCharacter(firstBucket[4]), nullptr);
    EXPECT_EQ(table.FindCharacter(secondBucket[3]), nullptr);

    table.EraseGlyph(*shared);
    EXPECT_EQ(firstHead->GetCharacters()[0].NextGlyph, &*firstTail);
    EXPECT_EQ(secondHead->GetCharacters()[0].NextGlyph, &*secondTail);
    EXPECT_EQ(table.FindCharacter(firstBucket[1]), nullptr);
    EXPECT_EQ(table.FindCharacter(firstBucket[3]), nullptr);
    EXPECT_EQ(table.FindCharacter(secondBucket[1]), nullptr);
}

TEST_F(FontGlyphCacheTest, RehashSplitsAliasesIntoIndependentGlyphChains)
{
    Ptr<PFontGlyphCache> cache = ptr_new<PFontGlyphCache>();
    PServerFontGlyphTable table(cache);
    const std::vector<uint32_t> firstBucket = FindBucketCharacters(6, 32, 15);
    const std::vector<uint32_t> secondBucket = FindBucketCharacters(6, 32, 31);
    Ptr<PServerFontGlyph> firstTail = MakeGlyph(table, 1);
    Ptr<PServerFontGlyph> secondTail = MakeGlyph(table, 2);
    Ptr<PServerFontGlyph> shared = MakeGlyph(table, 3);
    table.StoreGlyph(firstTail);
    table.StoreGlyph(secondTail);
    table.StoreGlyph(shared);
    table.AddCharacter(*firstTail, firstBucket[0]);
    table.AddCharacter(*secondTail, secondBucket[0]);
    for (size_t index = 1; index < 4; ++index)
    {
        table.AddCharacter(*shared, firstBucket[index]);
        table.AddCharacter(*shared, secondBucket[index]);
    }
    ASSERT_EQ(table.GetCharacterBucketCount(), 16);
    table.AddCharacter(*shared, firstBucket[4]);
    table.AddCharacter(*shared, secondBucket[4]);
    ASSERT_EQ(table.GetCharacterBucketCount(), 32);
    for (size_t index = 1; index < 5; ++index)
    {
        EXPECT_EQ(table.FindCharacter(firstBucket[index]), shared);
        EXPECT_EQ(table.FindCharacter(secondBucket[index]), shared);
    }
    EXPECT_EQ(table.FindCharacter(firstBucket[0]), firstTail);
    EXPECT_EQ(table.FindCharacter(secondBucket[0]), secondTail);
    EXPECT_EQ(table.FindCharacter(firstBucket[5]), nullptr);
    EXPECT_EQ(table.FindCharacter(secondBucket[5]), nullptr);
    table.EraseGlyph(*shared);
    EXPECT_EQ(table.FindCharacter(firstBucket[0]), firstTail);
    EXPECT_EQ(table.FindCharacter(secondBucket[0]), secondTail);
    for (size_t index = 1; index < 5; ++index)
    {
        EXPECT_EQ(table.FindCharacter(firstBucket[index]), nullptr);
        EXPECT_EQ(table.FindCharacter(secondBucket[index]), nullptr);
    }
}

TEST_F(FontGlyphCacheTest, GrowingBothIndexesPreservesPinnedGlyphAddresses)
{
    Ptr<PFontGlyphCache> cache = ptr_new<PFontGlyphCache>();
    PServerFontGlyphTable table(cache);
    const PDisplayFontCache* view = &table;
    Ptr<PServerFontGlyph> pinned = MakeGlyph(table, 1);
    table.StoreGlyph(pinned);
    table.AddCharacter(*pinned, 'A');
    table.AddCharacter(*pinned, 0x100);
    cache->PinGlyph(*pinned);
    PScopeExit releasePin([cache, pinned] { cache->UnpinGlyph(*pinned); });
    const PDisplayFontGlyph* before = view->FindGlyph(0x100);
    for (FT_UInt index = 2; index <= 96; ++index)
    {
        Ptr<PServerFontGlyph> glyph = MakeGlyph(table, index);
        table.StoreGlyph(glyph);
        table.AddCharacter(*glyph, 0xff + index);
    }
    size_t glyphBytes = 0;
    for (FT_UInt index = 1; index <= 96; ++index)
    {
        const PServerFontGlyph* cached = table.FindGlyphIndex(index);
        ASSERT_NE(cached, nullptr);
        glyphBytes += cached->GetMemorySize();
        const PDisplayFontGlyph* glyph = view->FindGlyph(0xff + index);
        ASSERT_NE(glyph, nullptr);
        EXPECT_EQ(glyph->GlyphIndex, index);
        EXPECT_EQ(glyph->Raster[1], 128);
        EXPECT_EQ(table.FindGlyphIndex(index), glyph);
    }
    EXPECT_EQ(view->FindGlyph(0x100), before);
    EXPECT_EQ(view->FindGlyph('A'), before);
    EXPECT_TRUE(pinned->IsPinned());
    EXPECT_EQ(table.GetCharacterBucketCount(), 256);
    const size_t tableBytes = sizeof(PServerFontGlyphTable)
        + PFontGlyphCache::GetAllocationMemorySize(128 * sizeof(Ptr<PServerFontGlyph>))
        + PFontGlyphCache::GetAllocationMemorySize(256 * sizeof(const PDisplayFontGlyph*));
    EXPECT_EQ(table.GetMemorySize(), tableBytes);
    EXPECT_EQ(cache->GetMemoryUsage(), tableBytes + glyphBytes);
}

TEST_F(FontGlyphCacheTest, DestroyingAFontUnregistersItsGlyphsFromTheGlobalLru)
{
    Ptr<PFontGlyphCache> cache = ptr_new<PFontGlyphCache>(GetMemoryBudget(1));
    PServerFontGlyphTable survivor(cache);
    Ptr<PServerFontGlyph> glyph = MakeGlyph(survivor, 1);
    survivor.StoreGlyph(glyph);
    survivor.AddCharacter(*glyph, 'A');
    const size_t memoryUsage = cache->GetMemoryUsage();
    {
        PServerFontGlyphTable temporary(cache);
        Ptr<PServerFontGlyph> other = MakeGlyph(temporary, 1);
        temporary.StoreGlyph(other);
        temporary.AddCharacter(*other, 'A');
    }
    cache->Trim();
    EXPECT_EQ(survivor.FindCharacter('A'), glyph);
    EXPECT_EQ(cache->GetMemoryUsage(), memoryUsage);
}

namespace pados_tests_server_font_storage
{

static constexpr size_t BITMAP_WIDTH    = 64;
static constexpr size_t BITMAP_HEIGHT   = 28;
static constexpr size_t BASELINE_Y      = 20;

struct TextDrawing
{
    using Column = std::array<uint8_t, BITMAP_HEIGHT>;

    size_t InkRight() const
    {
        size_t right = Columns.size();
        while (right != 0 && Columns[right - 1] == Column{}) {
            --right;
        }
        return right;
    }

    void ExpectClipped(const TextDrawing& reference, float width) const
    {
        for (size_t x = 0; x < Columns.size(); ++x)
        {
            const Column expected = (float(x) + 0.5f < width) ? reference.Columns[x] : Column{};
            ASSERT_EQ(Columns[x], expected) << "Column " << x;
        }
    }

    std::vector<Column> Columns;
    float               PenX;
};

class FontCanvas
{
public:
    explicit FontCanvas(const PFontDescription& description = PFontDescription())
        : m_Bitmap(ptr_new<PBitmap>(BITMAP_WIDTH, BITMAP_HEIGHT, PEColorSpace::RGB32, PBitmap::ACCEPT_VIEWS | PBitmap::SHARE_FRAMEBUFFER))
        , m_View(ptr_new<PView>("font_test", PViewFlag::WillDraw))
    {
        if (!m_Bitmap->IsValid()) {
            throw std::runtime_error("Failed to create font test bitmap");
        }
        m_View->SetFrame(PRect(m_Bitmap->GetBounds()));
        m_View->SetFont(ptr_new<PFont>(description));
        m_View->SetBackgroundBrush(PNamedColors::black);
        m_Bitmap->AddChild(m_View);
    }

    PFontTextMetrics Measure(std::string_view text, float width = std::numeric_limits<float>::infinity(), bool includeLast = false) const
    {
        return m_Bitmap->GetApplication()->MeasureFont(m_View->GetFont()->GetHandle(), text, width, includeLast);
    }

    TextDrawing Draw(const PString& text, float width = std::numeric_limits<float>::infinity(), bool allowPartial = true)
    {
        m_View->FillRect(m_View->GetBounds(), PNamedColors::black);
        m_View->SetFgColor(PNamedColors::white);
        m_View->MovePenTo(0, BASELINE_Y);
        if (PMath::is_finite(width)) {
            m_View->DrawString(text, width, allowPartial);
        } else {
            m_View->DrawString(text);
        }

        // DrawString advances the server's pen. Draw a line from that position and use the green channel to isolate the text.
        m_View->SetFgColor(PNamedColors::red);
        m_View->DrawLine(BITMAP_WIDTH - 1, BASELINE_Y);
        m_Bitmap->Sync();
        return ReadDrawing();
    }

private:
    TextDrawing ReadDrawing() const
    {
        const PBitmapRasterRO   raster      = std::as_const(*m_Bitmap).LockRaster();
        const size_t            stride      = m_Bitmap->GetBytesPerRow();
        const uint32_t*         baseline    = reinterpret_cast<const uint32_t*>(raster.Get() + BASELINE_Y * stride);
        const uint32_t*         marker      = std::find(baseline, baseline + BITMAP_WIDTH, PColor(PNamedColors::red).GetColor32());
        EXPECT_NE(marker, baseline + BITMAP_WIDTH);

        TextDrawing drawing;
        drawing.PenX = float(marker - baseline);
        drawing.Columns.resize(BITMAP_WIDTH);
        for (size_t y = 0; y < BITMAP_HEIGHT; ++y)
        {
            const uint32_t* row = reinterpret_cast<const uint32_t*>(raster.Get() + y * stride);
            for (size_t x = 0; x < BITMAP_WIDTH; ++x) {
                drawing.Columns[x][y] = PColor(row[x]).GetGreen();
            }
        }
        return drawing;
    }

    Ptr<PBitmap>    m_Bitmap;
    Ptr<PView>      m_View;
};

TEST(ServerFontStorage, MeasurementAndDrawingStayConsistentAfterMissingAndPrintableCharacters)
{
    RunGUITest([](PApplication&)
    {
        FontCanvas canvas;

        const PString           text        = "A\xc3\x85 ";
        const PFontTextMetrics  expected    = canvas.Measure(text);
        const TextDrawing       before      = canvas.Draw(text);
        EXPECT_EQ(expected.ByteCount, text.size());
        EXPECT_FLOAT_EQ(before.PenX, expected.Advance.x);
        EXPECT_GT(float(before.InkRight()), canvas.Measure("A").Width);
        EXPECT_LT(float(before.InkRight()), before.PenX);

        PString characters;
        for (uint32_t character = 0xfdd0; character <= 0xfdef; ++character) {
            characters.append_utf32_char(character);
        }
        for (uint32_t character = 32; character < 127; ++character) {
            characters.push_back(char(character));
        }
        EXPECT_EQ(canvas.Measure(characters).ByteCount, characters.size());

        const PFontTextMetrics  actual  = canvas.Measure(text);
        const TextDrawing       after   = canvas.Draw(text);
        EXPECT_EQ(actual.ByteCount, text.size());
        EXPECT_EQ(actual.Advance, expected.Advance);
        EXPECT_FLOAT_EQ(actual.Width, expected.Width);
        EXPECT_FLOAT_EQ(after.PenX, before.PenX);
        EXPECT_EQ(after.Columns, before.Columns);

        const TextDrawing   missing     = canvas.Draw("\xef\xb7\x90");
        const TextDrawing   supported   = canvas.Draw("Z");
        EXPECT_GT(missing.InkRight(), 0u);
        EXPECT_GT(supported.InkRight(), 0u);
        EXPECT_EQ(missing.Columns, canvas.Draw("\xef\xb7\xaf").Columns);
        EXPECT_NE(supported.Columns, missing.Columns);
    });
}

TEST(ServerFontStorage, BoundedDrawingKeepsTheIncludedAdvanceAndUtf8Prefix)
{
    RunGUITest([](PApplication&)
    {
        FontCanvas canvas;

        const PString           text    = "A\xc3\x85V";
        const PFontTextMetrics  first   = canvas.Measure("A");
        const PFontTextMetrics  second  = canvas.Measure("A\xc3\x85");
        const float             width   = (first.Width + second.Width) * 0.5f;

        const PFontTextMetrics  partial = canvas.Measure(text, width, true);
        const TextDrawing       clipped = canvas.Draw(text, width, true);
        EXPECT_EQ(partial.ByteCount, 3u);
        EXPECT_EQ(partial.Advance, second.Advance);
        EXPECT_FLOAT_EQ(partial.Width, second.Width);
        EXPECT_FLOAT_EQ(clipped.PenX, second.Advance.x);
        EXPECT_GT(float(clipped.InkRight()), first.Width);
        clipped.ExpectClipped(canvas.Draw("A\xc3\x85"), width);

        const PFontTextMetrics  complete    = canvas.Measure(text, width, false);
        const TextDrawing       whole       = canvas.Draw(text, width, false);
        EXPECT_EQ(complete.ByteCount, 1u);
        EXPECT_EQ(complete.Advance, first.Advance);
        EXPECT_FLOAT_EQ(complete.Width, first.Width);
        EXPECT_FLOAT_EQ(whole.PenX, first.Advance.x);
        EXPECT_GT(whole.InkRight(), 0u);
        EXPECT_EQ(whole.Columns, canvas.Draw("A").Columns);
    });
}

TEST(ServerFontStorage, BoundedDrawingPreservesKerningAndMissingGlyphs)
{
    RunGUITest([](PApplication&)
    {
        FontCanvas canvas;

        const PString           text        = "AV\xef\xb7\x90";
        const PFontTextMetrics  pair        = canvas.Measure("AV");
        const PFontTextMetrics  expected    = canvas.Measure(text);
        const PFontTextMetrics  actual      = canvas.Measure(text, 100.0f, true);
        EXPECT_LT(pair.Width, canvas.Measure("A").Width + canvas.Measure("V").Width);
        EXPECT_EQ(actual.ByteCount, text.size());
        EXPECT_EQ(actual.Advance, expected.Advance);
        EXPECT_FLOAT_EQ(actual.Width, expected.Width);
        EXPECT_GT(actual.Width, pair.Width);

        const TextDrawing   unbounded   = canvas.Draw(text);
        const TextDrawing   bounded     = canvas.Draw(text, 100.0f);
        EXPECT_GT(float(bounded.InkRight()), pair.Width);
        EXPECT_EQ(bounded.Columns, unbounded.Columns);
        EXPECT_FLOAT_EQ(unbounded.PenX, expected.Advance.x);
        EXPECT_FLOAT_EQ(bounded.PenX, expected.Advance.x);
    });
}

TEST(ServerFontStorage, EmptyTextAndPaddingDoNotAddToThePenAdvance)
{
    RunGUITest([](PApplication&)
    {
        FontCanvas canvas;

        const PFontTextMetrics  space       = canvas.Measure(" ");
        const TextDrawing       padded      = canvas.Draw(" ", 100.0f);
        const TextDrawing       exact       = canvas.Draw("  ", space.Width);
        const TextDrawing       empty       = canvas.Draw("", 100.0f);
        const TextDrawing       zeroWidth   = canvas.Draw("A", 0.0f);
        EXPECT_GT(space.Advance.x, 0.0f);
        EXPECT_FLOAT_EQ(padded.PenX, space.Advance.x);
        EXPECT_FLOAT_EQ(exact.PenX, space.Advance.x);
        EXPECT_FLOAT_EQ(empty.PenX, 0.0f);
        EXPECT_FLOAT_EQ(zeroWidth.PenX, 0.0f);
        EXPECT_EQ(padded.InkRight(), 0u);
        EXPECT_EQ(exact.InkRight(), 0u);
        EXPECT_EQ(empty.InkRight(), 0u);
        EXPECT_EQ(zeroWidth.InkRight(), 0u);
    });
}

TEST(ServerFontStorage, WholeCharactersRequireTheirOverhangToFit)
{
    RunGUITest([](PApplication&)
    {
        PFontDescription description;
        description.Style = "Oblique";
        FontCanvas canvas(description);

        const PFontTextMetrics  metrics     = canvas.Measure("f");
        const TextDrawing       reference   = canvas.Draw("f");
        const float             right       = float(reference.InkRight());
        ASSERT_GT(right, metrics.Width);

        const TextDrawing   omitted = canvas.Draw("f", metrics.Width, false);
        const TextDrawing   partial = canvas.Draw("f", metrics.Width, true);
        const TextDrawing   fits    = canvas.Draw("f", right, false);
        EXPECT_EQ(omitted.InkRight(), 0u);
        EXPECT_FLOAT_EQ(omitted.PenX, 0.0f);
        EXPECT_GT(partial.InkRight(), 0u);
        EXPECT_FLOAT_EQ(partial.PenX, metrics.Advance.x);
        partial.ExpectClipped(reference, metrics.Width);
        EXPECT_EQ(fits.Columns, reference.Columns);
        EXPECT_FLOAT_EQ(fits.PenX, metrics.Advance.x);
    });
}

} // namespace pados_tests_server_font_storage
