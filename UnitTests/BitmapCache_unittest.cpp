// This file is part of PadOS.
//
// Copyright (c) 2026 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////

#include <cstdint>
#include <cstdlib>

#include <GUI/Bitmap.h>
#include <Storage/Path.h>
#include <Storage/StandardPaths.h>
#include <System/AppDefinition.h>

#include "GUITest.h"
#include "GUITestProcess.h"

namespace pados_tests_bitmap_cache
{

struct BitmapPeerInfo
{
    uintptr_t       Raster;
    int             Width;
    int             Height;
    int             BytesPerRow;
    PEColorSpace    ColorSpace;
};

static int bitmap_peer_main(int argumentCount, char* arguments[])
{
    if (argumentCount != 3) {
        return 1;
    }
    const int   requestDescriptor   = atoi(arguments[1]);
    const int   replyDescriptor     = atoi(arguments[2]);

    Ptr<PApplication> application = ptr_new<PApplication>("bitmap_cache_peer");
    application->SetGUIStyle(nullptr);
    const PPath             path(PStandardPaths::GetPath(PStandardPath::GUI, "Styles/Skinned/Normal/Button/ButtonNormal.png"));
    Ptr<const PBitmap>      bitmap  = application->LoadBitmap(path);
    const PBitmapRasterRO   raster  = bitmap->LockRaster();
    const BitmapPeerInfo     info
    {
        reinterpret_cast<uintptr_t>(raster.Get()),
        bitmap->GetBounds().Width(),
        bitmap->GetBounds().Height(),
        bitmap->GetBytesPerRow(),
        bitmap->GetColorSpace()
    };
    if (!pados_tests_gui_process::write_value(replyDescriptor, info)) {
        return 2;
    }
    uint8_t firstPixel;
    if (!pados_tests_gui_process::read_value(requestDescriptor, firstPixel)) {
        return 3;
    }
    const bool rasterPreserved = raster[0] == firstPixel;
    if (!pados_tests_gui_process::write_value(replyDescriptor, rasterPreserved)) {
        return 4;
    }
    return 0;
}

static PAppDefinition g_bitmap_peer_application("gui_bitmap_peer", "", bitmap_peer_main);

}

TEST(BitmapCache, SharesRasterStorageThroughIndependentApplicationHandles)
{
    RunGUITest([](PApplication& application)
    {
        const PPath                                 path(PStandardPaths::GetPath(PStandardPath::GUI, "Styles/Skinned/Normal/Button/ButtonNormal.png"));
        Ptr<const PBitmap>                          first       = application.LoadBitmap(path);
        Ptr<const PBitmap>                          repeated    = application.LoadBitmap(path);
        PGUITestProcess                             peer("/bin/gui_bitmap_peer");
        pados_tests_bitmap_cache::BitmapPeerInfo    info;
        ASSERT_TRUE(peer.Receive(info));
        ASSERT_NE(first, nullptr);
        ASSERT_NE(repeated, nullptr);
        EXPECT_NE(first->GetHandle(), repeated->GetHandle());
        EXPECT_EQ(first->GetApplication(), &application);
        EXPECT_EQ(first->GetBounds().Width(), info.Width);
        EXPECT_EQ(first->GetBounds().Height(), info.Height);
        EXPECT_EQ(first->GetColorSpace(), info.ColorSpace);
        EXPECT_EQ(first->GetBytesPerRow(), info.BytesPerRow);
        uint8_t firstPixel;
        {
            const PBitmapRasterRO   firstRaster     = first->LockRaster();
            const PBitmapRasterRO   repeatedRaster  = repeated->LockRaster();
            ASSERT_NE(firstRaster, nullptr);
            EXPECT_EQ(firstRaster.Get(), repeatedRaster.Get());
            EXPECT_EQ(reinterpret_cast<uintptr_t>(firstRaster.Get()), info.Raster);
            firstPixel = firstRaster[0];
        }

        first.Reset();
        repeated.Reset();
        application.Sync();
        ASSERT_TRUE(peer.Send(firstPixel));
        bool rasterPreserved = false;
        ASSERT_TRUE(peer.Receive(rasterPreserved));
        EXPECT_TRUE(rasterPreserved);
        EXPECT_EQ(peer.Wait(), 0);
    });
}
