// This file is part of PadOS.
//
// Copyright (c) 2018-2026 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////
// Created: 17.03.2018 20:45:16


#include <algorithm>
#include <cassert>
#include <cstddef>
#include <cstdio>
#include <pugixml.hpp>
#include <string_view>
#include <utility>

#include <errno.h>
#include <fcntl.h>
#include <string.h>
#include <unistd.h>

#include <sys/stat.h>
#include <sys/syslimits.h>

#include <ApplicationServer/ApplicationServer.h>
#include <ApplicationServer/DisplayDriver.h>
#include <ApplicationServer/Fonts/FontManager.h>
#include <ApplicationServer/Protocol.h>
#include <ApplicationServer/ServerBitmap.h>
#include <ApplicationServer/ServerView.h>
#include <DeviceControl/InputDevice.h>
#include <GUI/Style/GUIStyleFactory.h>
#include <GUI/View.h>
#include <Storage/Directory.h>
#include <Storage/File.h>
#include <Storage/Path.h>
#include <Storage/StandardPaths.h>
#include <System/AppDefinition.h>
#include <System/ExceptionHandling.h>
#include <System/SystemMessageIDs.h>
#include <Utils/Utils.h>

#include "CachedSrvBitmap.h"
#include "RenderTarget.h"
#include "ServerApplication.h"
#include "ServerBitmapLoader.h"


Ptr<PDisplayDriver> ApplicationServer::s_DisplayDriver;
Ptr<PSrvBitmap>     ApplicationServer::s_ScreenBitmap;

namespace
{
    constexpr PMouseCursorPixel GetMouseCursorPixel(char value)
    {
        switch (value)
        {
            case '1':
                return PMouseCursorPixel::Color1;
            case '2':
                return PMouseCursorPixel::Color2;
            case 'i':
            case 'I':
                return PMouseCursorPixel::Invert;
            default:
                return PMouseCursorPixel::Transparent;
        }
    }

    template<size_t Width, size_t Height>
    constexpr std::array<PMouseCursorPixel, Width * Height> MakeMouseCursorRaster(const std::array<std::string_view, Height>& rows)
    {
        std::array<PMouseCursorPixel, Width * Height> raster{};

        for (size_t y = 0; y < Height; ++y)
        {
            const size_t rowWidth = std::min(Width, rows[y].size());
            for (size_t x = 0; x < rowWidth; ++x) {
                raster[y * Width + x] = GetMouseCursorPixel(rows[y][x]);
            }
        }
        return raster;
    }

    static constexpr int32_t STANDARD_MOUSE_CURSOR_WIDTH = 32;
    static constexpr int32_t STANDARD_MOUSE_CURSOR_HEIGHT = 32;

    static constexpr auto s_PointerCursorRaster = MakeMouseCursorRaster<STANDARD_MOUSE_CURSOR_WIDTH, STANDARD_MOUSE_CURSOR_HEIGHT>(
        std::array<std::string_view, STANDARD_MOUSE_CURSOR_HEIGHT>{
            "11..............................",
            "111.............................",
            "1111............................",
            "11111...........................",
            "112111..........................",
            "1122111.........................",
            "11222111........................",
            "112222111.......................",
            "1122222111......................",
            "11222222111.....................",
            "112222222111....................",
            "1122222222111...................",
            "11222222222111..................",
            "112222222222111.................",
            "1122222222222111................",
            "11222222222222111...............",
            "112222222222222111..............",
            "1122222222222222111.............",
            "11222222221111111111............",
            "112222222221111111111...........",
            "11222211222211..................",
            "112221111122211.................",
            "1122111.1122211.................",
            "112111...1122211................",
            "11111....1122211................",
            "1111......11222211..............",
            "111.......11222211..............",
            "11.........11222211.............",
            "...........11222211.............",
            "............11222211............",
            "............1112211.............",
            "..............1111.............."
        }
    );

    static constexpr auto s_TextSelectCursorRaster = MakeMouseCursorRaster<STANDARD_MOUSE_CURSOR_WIDTH, STANDARD_MOUSE_CURSOR_HEIGHT>(
        std::array<std::string_view, STANDARD_MOUSE_CURSOR_HEIGHT>{
            "................................",
            "................................",
            "....111111111111111111111111....",
            "....111111111111111111111111....",
            "..............1111..............",
            "..............1111..............",
            "..............1111..............",
            "..............1111..............",
            "..............1111..............",
            "..............1111..............",
            "..............1111..............",
            "..............1111..............",
            "..............1111..............",
            "..............1111..............",
            "..............1111..............",
            "..............1111..............",
            "..............1111..............",
            "..............1111..............",
            "..............1111..............",
            "..............1111..............",
            "..............1111..............",
            "..............1111..............",
            "..............1111..............",
            "..............1111..............",
            "..............1111..............",
            "..............1111..............",
            "..............1111..............",
            "..............1111..............",
            "....111111111111111111111111....",
            "....111111111111111111111111....",
            "................................",
            "................................"
        }
    );

    static constexpr auto s_BusyCursorRaster = MakeMouseCursorRaster<STANDARD_MOUSE_CURSOR_WIDTH, STANDARD_MOUSE_CURSOR_HEIGHT>(
        std::array<std::string_view, STANDARD_MOUSE_CURSOR_HEIGHT>{
            "................................",
            "................................",
            "...11111111111111111111111111...",
            "...12222222222222222222222221...",
            "....122222222222222222222221....",
            ".....1222222222222222222221.....",
            "......12222222222222222221......",
            ".......122222222222222221.......",
            "........1222222222222221........",
            ".........12222222222221.........",
            "..........122222222221..........",
            "...........1222222221...........",
            "............12222221............",
            ".............122221.............",
            "..............1221..............",
            "...............11...............",
            "...............11...............",
            "..............1221..............",
            ".............12..21.............",
            "............12....21............",
            "...........12......21...........",
            "..........12........21..........",
            ".........12..........21.........",
            "........12............21........",
            ".......12..............21.......",
            "......12................21......",
            ".....12..................21.....",
            "....12....................21....",
            "...12222222222222222222222221...",
            "...11111111111111111111111111...",
            "................................",
            "................................"
        }
    );

    static constexpr auto s_CrosshairCursorRaster = MakeMouseCursorRaster<STANDARD_MOUSE_CURSOR_WIDTH, STANDARD_MOUSE_CURSOR_HEIGHT>(
        std::array<std::string_view, STANDARD_MOUSE_CURSOR_HEIGHT>{
            "...............11...............",
            "...............11...............",
            "...............11...............",
            "...............11...............",
            "...............11...............",
            "...............11...............",
            "...............11...............",
            "...............11...............",
            "...............11...............",
            "...............11...............",
            "...............11...............",
            "...............11...............",
            "...............11...............",
            "...............11...............",
            "...............11...............",
            "11111111111111111111111111111111",
            "11111111111111111111111111111111",
            "...............11...............",
            "...............11...............",
            "...............11...............",
            "...............11...............",
            "...............11...............",
            "...............11...............",
            "...............11...............",
            "...............11...............",
            "...............11...............",
            "...............11...............",
            "...............11...............",
            "...............11...............",
            "...............11...............",
            "...............11...............",
            "...............11..............."
        }
    );

    static constexpr auto s_ResizeHorizontalCursorRaster = MakeMouseCursorRaster<STANDARD_MOUSE_CURSOR_WIDTH, STANDARD_MOUSE_CURSOR_HEIGHT>(
        std::array<std::string_view, STANDARD_MOUSE_CURSOR_HEIGHT>{
            "................................",
            "................................",
            "................................",
            "................................",
            "................................",
            "................................",
            "................................",
            "................................",
            "................................",
            "................................",
            "1..............................1",
            "11............................11",
            "121..........................121",
            "1221........................1221",
            "12221......................12221",
            "12222111111111111111111111222221",
            "12222222222222222222222222222221",
            "12222111111111111111111111222221",
            "12221......................12221",
            "1221........................1221",
            "121..........................121",
            "11............................11",
            "1..............................1",
            "................................",
            "................................",
            "................................",
            "................................",
            "................................",
            "................................",
            "................................",
            "................................",
            "................................"
        }
    );

    static constexpr auto s_ResizeVerticalCursorRaster = MakeMouseCursorRaster<STANDARD_MOUSE_CURSOR_WIDTH, STANDARD_MOUSE_CURSOR_HEIGHT>(
        std::array<std::string_view, STANDARD_MOUSE_CURSOR_HEIGHT>{
            "...............11...............",
            "..............1221..............",
            ".............122221.............",
            "............12222221............",
            "...........1222222221...........",
            "..........122222222221..........",
            "..............1221..............",
            "..............1221..............",
            "..............1221..............",
            "..............1221..............",
            "..............1221..............",
            "..............1221..............",
            "..............1221..............",
            "..............1221..............",
            "..............1221..............",
            "..............1221..............",
            "..............1221..............",
            "..............1221..............",
            "..............1221..............",
            "..............1221..............",
            "..............1221..............",
            "..............1221..............",
            "..............1221..............",
            "..............1221..............",
            "..............1221..............",
            "..............1221..............",
            "..........122222222221..........",
            "...........1222222221...........",
            "............12222221............",
            ".............122221.............",
            "..............1221..............",
            "...............11..............."
        }
    );

    static constexpr auto s_ResizeDiagonalNWSECursorRaster = MakeMouseCursorRaster<STANDARD_MOUSE_CURSOR_WIDTH, STANDARD_MOUSE_CURSOR_HEIGHT>(
        std::array<std::string_view, STANDARD_MOUSE_CURSOR_HEIGHT>{
            "11..............................",
            "111.............................",
            "11221...........................",
            ".11221..........................",
            "..11221.........................",
            "...11221........................",
            "....11221.......................",
            ".....11221......................",
            "......11221.....................",
            ".......11221....................",
            "........11221...................",
            ".........11221..................",
            "..........11221.................",
            "...........11221................",
            "............11221...............",
            ".............11221..............",
            "..............11221.............",
            "...............11221............",
            "................11221...........",
            ".................11221..........",
            "..................11221.........",
            "...................11221........",
            "....................11221.......",
            ".....................11221......",
            "......................11221.....",
            ".......................11221....",
            "........................11221...",
            ".........................11221..",
            "..........................11221.",
            "............................121.",
            ".............................111",
            "..............................11"
        }
    );

    static constexpr auto s_ResizeDiagonalNESWCursorRaster = MakeMouseCursorRaster<STANDARD_MOUSE_CURSOR_WIDTH, STANDARD_MOUSE_CURSOR_HEIGHT>(
        std::array<std::string_view, STANDARD_MOUSE_CURSOR_HEIGHT>{
            "..............................11",
            ".............................111",
            "...........................12211",
            "..........................12211.",
            ".........................12211..",
            "........................12211...",
            ".......................12211....",
            "......................12211.....",
            ".....................12211......",
            "....................12211.......",
            "...................12211........",
            "..................12211.........",
            ".................12211..........",
            "................12211...........",
            "...............12211............",
            "..............12211.............",
            ".............12211..............",
            "............12211...............",
            "...........12211................",
            "..........12211.................",
            ".........12211..................",
            "........12211...................",
            ".......12211....................",
            "......12211.....................",
            ".....12211......................",
            "....12211.......................",
            "...12211........................",
            "..12211.........................",
            ".12211..........................",
            ".121............................",
            "111.............................",
            "11.............................."
        }
    );

    ///////////////////////////////////////////////////////////////////////////////
    /// \author Kurt Skauen
    ///////////////////////////////////////////////////////////////////////////////

    template<size_t PixelCount>
    PMouseCursorBitmap MakeStandardMouseCursorBitmap(const std::array<PMouseCursorPixel, PixelCount>& raster, PIPoint hotSpot)
    {
        return PMouseCursorBitmap{
            .Width = STANDARD_MOUSE_CURSOR_WIDTH,
            .Height = STANDARD_MOUSE_CURSOR_HEIGHT,
            .HotSpot = hotSpot,
            .Color1 = PColor(0xff000000),
            .Color2 = PColor(0xffffffff),
            .Raster = std::span<const PMouseCursorPixel>(raster.data(), raster.size())
        };
    }

    ///////////////////////////////////////////////////////////////////////////////
    /// \author Kurt Skauen
    ///////////////////////////////////////////////////////////////////////////////

    bool GetStandardMouseCursorBitmap(PMouseCursorID cursorID, PMouseCursorBitmap& outBitmap, bool& outVisible)
    {
        if (!IsStandardMouseCursorID(cursorID)) {
            return false;
        }

        outVisible = true;

        switch (PStandardMouseCursor(cursorID))
        {
            case PStandardMouseCursor::Pointer:
                outBitmap = MakeStandardMouseCursorBitmap(s_PointerCursorRaster, PIPoint(0, 0));
                return true;
            case PStandardMouseCursor::TextSelect:
                outBitmap = MakeStandardMouseCursorBitmap(s_TextSelectCursorRaster, PIPoint(15, 15));
                return true;
            case PStandardMouseCursor::Busy:
                outBitmap = MakeStandardMouseCursorBitmap(s_BusyCursorRaster, PIPoint(15, 15));
                return true;
            case PStandardMouseCursor::Crosshair:
                outBitmap = MakeStandardMouseCursorBitmap(s_CrosshairCursorRaster, PIPoint(15, 15));
                return true;
            case PStandardMouseCursor::ResizeHorizontal:
                outBitmap = MakeStandardMouseCursorBitmap(s_ResizeHorizontalCursorRaster, PIPoint(15, 15));
                return true;
            case PStandardMouseCursor::ResizeVertical:
                outBitmap = MakeStandardMouseCursorBitmap(s_ResizeVerticalCursorRaster, PIPoint(15, 15));
                return true;
            case PStandardMouseCursor::ResizeDiagonalNWSE:
                outBitmap = MakeStandardMouseCursorBitmap(s_ResizeDiagonalNWSECursorRaster, PIPoint(15, 15));
                return true;
            case PStandardMouseCursor::ResizeDiagonalNESW:
                outBitmap = MakeStandardMouseCursorBitmap(s_ResizeDiagonalNESWCursorRaster, PIPoint(15, 15));
                return true;
            case PStandardMouseCursor::Move:
                outBitmap = MakeStandardMouseCursorBitmap(s_CrosshairCursorRaster, PIPoint(15, 15));
                return true;
            case PStandardMouseCursor::Hand:
                outBitmap = MakeStandardMouseCursorBitmap(s_PointerCursorRaster, PIPoint(0, 0));
                return true;
            case PStandardMouseCursor::NotAllowed:
                outBitmap = MakeStandardMouseCursorBitmap(s_BusyCursorRaster, PIPoint(15, 15));
                return true;
            case PStandardMouseCursor::Hidden:
                outVisible = false;
                outBitmap = PMouseCursorBitmap{};
                return true;
            case PStandardMouseCursor::Count:
                break;
        }
        return false;
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

ApplicationServer::ApplicationServer(Ptr<PDisplayDriver> displayDriver)
    : PLooper("Appserver", 10, PAPPSERVER_MSG_BUFFER_SIZE)
    , m_KeyboardManager(*this)
{
    // Keep a writer open so the registration FIFO has no EOF between clients.
    m_RegistrationDescriptor = open(PAppserverTransport::REGISTRATION_PATH, O_RDWR | O_NONBLOCK | O_NOSIGPIPE | O_CLOEXEC);
    if (m_RegistrationDescriptor < 0) {
        PERROR_THROW_CODE(PErrorCode(errno));
    }
    PScopeFail registrationGuard([this]() { close(m_RegistrationDescriptor); });
    struct stat registrationStat;
    if (fstat(m_RegistrationDescriptor, &registrationStat) < 0) {
        PERROR_THROW_CODE(PErrorCode(errno));
    }
    if (!S_ISFIFO(registrationStat.st_mode)) {
        PERROR_THROW_CODE(PErrorCode::INVAL);
    }
    m_RegistrationDispatcher.AddHandler<ASRegisterApplication>(this, &ApplicationServer::RegisterApplication);

    s_DisplayDriver = displayDriver;
    if (!s_DisplayDriver->Open()) {
        PERROR_THROW_CODE(PErrorCode::NODEV);
    }
    s_ScreenBitmap = s_DisplayDriver->GetScreenBitmap();
    m_ScreenTarget = ptr_new<PRenderTarget>(*this, s_ScreenBitmap, nullptr);

    LoadGUIStyleConfiguration();

    m_KeyboardManager.SignalKeyEvent.Connect(this, &ApplicationServer::SlotVirtualKeyboardEvent);
    try {
        m_KeyboardManager.Initialize();
    }
    PERROR_CATCH([](PErrorCode error)
    {
        p_system_log<PLogSeverity::ERROR>(LogCategoryAppServer, "Keyboard initialization failed: {}", std::to_underlying(error));
    });

    m_MousePosition = GetScreenFrame().Center();
    s_DisplayDriver->SetMousePos(PIPoint(m_MousePosition));

    OpenInputDevices();
    m_WaitGroupReadyFlags.resize((FIRST_USER_WAIT_OBJECT_INDEX + m_InputDevices.size() + 1 + 7) / 8);
    if (!GetWaitGroup().AddFile(m_RegistrationDescriptor)) {
        PERROR_THROW_CODE(PErrorCode(errno));
    }
    PScopeFail registrationStreamWaitGuard([this]() { GetWaitGroup().RemoveFile(m_RegistrationDescriptor); });
    UpdateMouseCursor();
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

ApplicationServer::~ApplicationServer()
{
    while (!m_Applications.empty())
    {
        RemoveApplication(ptr_raw_pointer_cast(m_Applications.back()));
        m_Applications.pop_back();
    }
    GetWaitGroup().RemoveFile(m_RegistrationDescriptor);
    close(m_RegistrationDescriptor);
    while (!m_BitmapCache.empty())
    {
        Ptr<CachedSrvBitmap> bitmap = ptr_tmp_cast(m_BitmapCache.begin()->second);
        RemoveCachedBitmap(ptr_raw_pointer_cast(bitmap));
    }
    for (InputDevice& inputDevice : m_InputDevices)
    {
        GetWaitGroup().RemoveFile(inputDevice.FileDescriptor);
        close(inputDevice.FileDescriptor);
        inputDevice.FileDescriptor = -1;
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ApplicationServer::Idle()
{
    try
    {
        ReadInputEvents();

        // Route refresh uses the last dispatched position, so deliver pending motion first when the routes are invalid.
        DispatchPointerEvents(!m_PointerRoutesInvalid);
        RefreshPointerRoutes();
    }
    PERROR_CATCH([this](PErrorCode error)
    {
        p_system_log<PLogSeverity::ERROR>(
            LogCategoryAppServer,
            "Input event handling failed: {} ({}).",
            p_strerror(error),
            std::to_underlying(error));
        RecoverDisplayDriver();
    });
    if (m_RegistrationStreamReadReady) {
        AcceptApplications();
    }
    ProcessApplications();
    try
    {
        s_DisplayDriver->Flush();
    }
    PERROR_CATCH([](PErrorCode error)
    {
        p_system_log<PLogSeverity::ERROR>(LogCategoryAppServer, "Display operation failed: {}", p_strerror(error));
    });
    RecoverDisplayDriver();
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ApplicationServer::RecoverDisplayDriver()
{
    if (s_DisplayDriver->RequiresRecovery())
    {
        s_DisplayDriver->Close();
        try
        {
            if (!s_DisplayDriver->Open()) {
                PERROR_THROW_CODE(PErrorCode(get_last_error()));
            }
        }
        PERROR_CATCH([](PErrorCode reopenError)
        {
            p_system_log<PLogSeverity::FATAL>(
                LogCategoryAppServer,
                "Failed to reopen display driver: {} ({}). Application server cannot continue.",
                p_strerror(reopenError),
                std::to_underlying(reopenError));
            throw;
        });
        try
        {
            s_DisplayDriver->PowerLost(m_HasPower);
            // Force the current cursor to be uploaded again, including its colors and hotspot.
            m_CurrentMouseCursorID = PInvalidMouseCursorID;
            UpdateMouseCursor();
            s_DisplayDriver->SetMousePos(PIPoint(m_MousePosition));
            m_ScreenTarget->HandleDisplayDriverReset();
            for (const Ptr<ServerApplication>& application : m_Applications) {
                application->ResetRenderTargets();
            }
            s_DisplayDriver->Flush();
        }
        PERROR_CATCH([](PErrorCode restoreError)
        {
            p_system_log<PLogSeverity::ERROR>(
                LogCategoryAppServer,
                "Display state restoration failed: {} ({}). Application server will continue running.",
                strerror(std::to_underlying(restoreError)),
                std::to_underlying(restoreError));
        });
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PRect ApplicationServer::GetScreenFrame()
{
    return PRect(GetScreenIFrame());
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PIRect ApplicationServer::GetScreenIFrame()
{
    return PIRect(PIPoint(0), s_ScreenBitmap->m_Size);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PDisplayDriver* ApplicationServer::GetDisplayDriver()
{
    return ptr_raw_pointer_cast(s_DisplayDriver);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

Ptr<PServerView> ApplicationServer::GetTopView()
{
    return m_ScreenTarget->GetRootView();
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ApplicationServer::InvalidateAllBrushCaches()
{
    // A managed window can be awaiting placement outside the screen tree.
    m_ScreenTarget->GetRootView()->InvalidateBrushCaches();

    for (const Ptr<ServerApplication>& application : m_Applications) {
        application->InvalidateBrushCaches();
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

const std::vector<PFontFaceInfo>& ApplicationServer::GetFontFaces()
{
    return GetFontManager().GetFaces();
}

Ptr<PServerFontInstance> ApplicationServer::GetFont(const PFontDescription& description)
{
    return GetFontManager().GetFont(description);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

Ptr<PSrvBitmap> ApplicationServer::LoadBitmap(const PString& path)
{
    assert(!IsRunning() || GetMutex().IsLocked());

    PFile file(path);
    struct stat fileInfo;
    if (!file.IsValid() || !file.GetStat(&fileInfo, false)) {
        PERROR_THROW_CODE(PErrorCode(get_last_error()));
    }
    const CachedSrvBitmap::CacheKey key(fileInfo.st_dev, fileInfo.st_ino);
    const auto cached = m_BitmapCache.find(key);
    if (cached != m_BitmapCache.end())
    {
        CachedSrvBitmap* bitmap = cached->second;
        if (bitmap->IsListMember()) {
            m_UnusedBitmaps.Remove(bitmap);
        }
        return ptr_tmp_cast(bitmap);
    }

    Ptr<CachedSrvBitmap> bitmap = ServerBitmapLoader::Load(file, key);
    GetDisplayDriver()->RegisterBitmap(ptr_raw_pointer_cast(bitmap));
    m_BitmapCache.emplace(key, ptr_raw_pointer_cast(bitmap));
    bitmap->SetCacheOwner(this);
    m_BitmapCacheSize += bitmap->GetRasterSize();
    TrimBitmapCache();
    return bitmap;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

bool ApplicationServer::BitmapReleased(CachedSrvBitmap* bitmap) noexcept
{
    m_UnusedBitmaps.Append(bitmap);
    return TrimBitmapCache(bitmap);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ApplicationServer::ViewDetached(PServerView* view)
{
    if (view == m_KeyboardFocusView) {
        SetKeyboardFocus(ptr_tmp_cast(view), false);
    }

    for (auto& [pointerID, pointerState] : m_PointerRouteMap)
    {
        if (pointerState.DeliveredRootView == view) {
            pointerState.DeliveredRootView = nullptr;
        }
        if (pointerState.Capture.RootView == view)
        {
            const PointerCaptureState captureState = pointerState.Capture;
            pointerState.Capture = PointerCaptureState();
            if (captureState.Application != nullptr) {
                captureState.Application->HandlePointerCaptureLost(
                    pointerID, captureState.CaptureID, PPointerCaptureLostReason::ViewDetached);
            }
        }
    }
    InvalidatePointerRoutes();
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ApplicationServer::ServerApplicationDestructed(ServerApplication* application)
{
    try {
        RemoveMouseCursorStackEntries(application);
    }
    PERROR_CATCH([](PErrorCode error)
    {
        p_system_log<PLogSeverity::ERROR>(LogCategoryAppServer, "Updating mouse cursor during application removal failed: {}", p_strerror(error));
    });

    for (auto& pointerEntry : m_PointerRouteMap)
    {
        PointerRouteState& pointerState = pointerEntry.second;
        if (pointerState.Capture.Application == application) {
            pointerState.Capture = PointerCaptureState();
        }
        if (pointerState.DeliveredRootView != nullptr
            && pointerState.DeliveredRootView->GetOwnerApplication() == application) {
            pointerState.DeliveredRootView = nullptr;
        }
    }
    InvalidatePointerRoutes();
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ApplicationServer::InvalidatePointerRoutes()
{
    m_PointerRoutesInvalid = true;
    WakeupLooper();
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ApplicationServer::UpdateRegions()
{
    while (!m_PendingTargets.IsEmpty())
    {
        PRenderTarget* target = m_PendingTargets.GetFirst();
        target->UpdateRegions();
        m_PendingTargets.Remove(target);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ApplicationServer::UpdateLowestInvalidView(Ptr<PServerView> view)
{
    if (view != nullptr)
    {
        PRenderTarget& target = view->GetRenderTarget();
        target.UpdateLowestInvalidView(std::move(view));
        if (!target.IsListMember()) {
            m_PendingTargets.Append(&target);
        }
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ApplicationServer::PushMouseCursor(ServerApplication* owner, PMouseCursorToken token, PMouseCursorID cursorID)
{
    if (owner == nullptr || token == PInvalidMouseCursorToken) {
        return;
    }
    if (!IsStandardMouseCursorID(cursorID))
    {
        p_system_log<PLogSeverity::ERROR>(LogCategoryAppServer, "ApplicationServer::PushMouseCursor() invalid cursor ID: {}", cursorID);
        return;
    }

    const auto iterator = std::find_if(m_MouseCursorStack.begin(), m_MouseCursorStack.end(),
        [owner, token](const MouseCursorStackEntry& entry)
        {
            return entry.Owner == owner && entry.Token == token;
        });
    if (iterator != m_MouseCursorStack.end())
    {
        iterator->CursorID = cursorID;
        UpdateMouseCursor();
        return;
    }

    m_MouseCursorStack.push_back(MouseCursorStackEntry{ .Owner = owner, .Token = token, .CursorID = cursorID });
    UpdateMouseCursor();
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ApplicationServer::PopMouseCursor(ServerApplication* owner, PMouseCursorToken token)
{
    if (owner == nullptr || token == PInvalidMouseCursorToken) {
        return;
    }

    for (auto iterator = m_MouseCursorStack.begin(); iterator != m_MouseCursorStack.end(); ++iterator)
    {
        if (iterator->Owner == owner && iterator->Token == token)
        {
            m_MouseCursorStack.erase(iterator);
            UpdateMouseCursor();
            return;
        }
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ApplicationServer::RemoveMouseCursorStackEntries(ServerApplication* owner)
{
    if (owner == nullptr) {
        return;
    }

    bool wasChanged = false;
    for (auto iterator = m_MouseCursorStack.begin(); iterator != m_MouseCursorStack.end(); )
    {
        if (iterator->Owner == owner)
        {
            iterator = m_MouseCursorStack.erase(iterator);
            wasChanged = true;
        }
        else
        {
            ++iterator;
        }
    }
    if (wasChanged) {
        UpdateMouseCursor();
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ApplicationServer::RegisterViewWithWindowManager(PServerView& view, PViewDockType dockType)
{
    if (m_WindowManager == nullptr) {
        PERROR_THROW_CODE(PErrorCode::NOENT);
    }
    const PViewID windowID = m_WindowIDs.Allocate(&view);

    if (!m_WindowManager->SendEvent<ASWindowManagerRegisterView>(windowID, dockType, view.GetName(), view.GetFrame()))
    {
        m_WindowIDs.UnregisterWindow(windowID);
        m_WindowIDs.AcknowledgeWindow(windowID);
        PERROR_THROW_CODE(PErrorCode(errno));
    }
    view.SetWindowID(windowID);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ApplicationServer::UnregisterViewFromWindowManager(PServerView& view)
{
    const PViewID windowID = view.GetWindowID();

    if (m_WindowIDs.Find(windowID) != &view) {
        return;
    }
    m_WindowIDs.UnregisterWindow(windowID);
    view.SetWindowID(INVALID_HANDLE);
    m_WindowManager->RemoveProxy(view);

    if (!m_WindowManager->SendEvent<ASWindowManagerUnregisterView>(windowID)) {
        m_WindowManager->Disconnect();
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PServerView* ApplicationServer::FindWindow(ServerApplication* manager, PViewID windowID) const
{
    return (manager == m_WindowManager) ? m_WindowIDs.Find(windowID) : nullptr;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ApplicationServer::AcknowledgeWindow(ServerApplication* manager, PViewID windowID)
{
    if (manager == m_WindowManager) {
        m_WindowIDs.AcknowledgeWindow(windowID);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

bool ApplicationServer::NotifyWindowFrameChanged(PViewID managerHandle, const PRect& frame)
{
    if (m_WindowManager != nullptr)
    {
        if (m_WindowManager->SendEvent<ASViewFrameChanged>(managerHandle, frame)) {
            return true;
        }
        p_system_log<PLogSeverity::ERROR>(LogCategoryAppServer, "Unable to send window-manager notification: {}", strerror(errno));
    }
    return false;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ApplicationServer::AddEventStreamWriteWait(ServerApplication* application)
{
    AddApplicationStreamWait(application, application->GetEventDescriptor(), ObjectWaitMode::Write);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ApplicationServer::RemoveEventStreamWriteWait(ServerApplication* application)
{
    const auto entry = std::find_if(
        m_ApplicationStreamWaits.begin(),
        m_ApplicationStreamWaits.end(),
        [application](const ApplicationStreamWait& wait) { return wait.Application == application && wait.Mode == ObjectWaitMode::Write; });
    assert(entry != m_ApplicationStreamWaits.end());
    const bool removed = GetWaitGroup().RemoveFile(entry->Descriptor, entry->Mode);
    assert(removed);
    m_ApplicationStreamWaits.erase(entry);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ApplicationServer::RegisterWindowManager(ServerApplication* application)
{
    if (m_WindowManager != nullptr && m_WindowManager != application)
    {
        m_WindowManager->Disconnect();
        m_WindowManager->RemoveViews();
        m_WindowIDs.Clear();
    }
    application->SetWindowManager();
    m_WindowManager = application;
    if (!application->SendReply<ASRegisterWindowManagerReply>()) {
        p_system_log<PLogSeverity::ERROR>(LogCategoryAppServer, "Unable to send window-manager registration reply: {}", strerror(errno));
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ApplicationServer::SlotVirtualKeyboardEvent(const PKeyEvent& keyEvent, const PString& text)
{
    Ptr<PServerView> focusView = GetKeyboardFocus();
    if (focusView != nullptr)
    {
        DispatchPointerEvents(false);
        focusView->SendKeyboardEvent(keyEvent, text);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ApplicationServer::GetKeyboardLayouts(ServerApplication* application, uint32_t requestID, uint32_t firstIndex)
{
    PErrorCode error = PErrorCode::Success;
    uint32_t totalCount = 0;
    std::vector<PKeyboardLayoutInfo> page;
    try
    {
        const std::vector<PKeyboardLayoutInfo>& layouts = m_KeyboardManager.GetLayouts();
        totalCount = static_cast<uint32_t>(layouts.size());
        if (firstIndex > layouts.size()) {
            PERROR_THROW_CODE(PErrorCode::INVAL);
        }
        const size_t end = std::min(layouts.size(), size_t(firstIndex) + KEYBOARD_LAYOUT_PAGE_SIZE);
        for (size_t index = firstIndex; index < end; ++index)
        {
            page.push_back(layouts[index]);
            if (PAppserverInvoker<ASKeyboardLayoutsReply>::GetSize(requestID, error, firstIndex, totalCount, page) > PAPPSERVER_MSG_PAYLOAD_SIZE)
            {
                page.pop_back();
                if (page.empty()) {
                    PERROR_THROW_CODE(PErrorCode::OVERFLOW);
                }
                break;
            }
        }
    }
    PERROR_CATCH([&error](PErrorCode result) { error = result; });
    if (!application->SendEvent<ASKeyboardLayoutsReply>(requestID, error, firstIndex, totalCount, page)) {
        p_system_log<PLogSeverity::WARNING>(LogCategoryAppServer, "Could not send keyboard catalog reply.");
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ApplicationServer::GetKeyboardConfiguration(ServerApplication* application, uint32_t requestID)
{
    SendKeyboardConfiguration(application, requestID, m_KeyboardManager.IsConfigured() ? PErrorCode::Success : PErrorCode::NOENT);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ApplicationServer::SetKeyboardConfiguration(
    ServerApplication* application,
    uint32_t requestID,
    const PString& layout,
    const PString& variant,
    const PString& options)
{
    PErrorCode error = PErrorCode::Success;
    try {
        m_KeyboardManager.SetLayout(layout, variant, options);
    }
    PERROR_CATCH([&error](PErrorCode result) { error = result; });
    SendKeyboardConfiguration(application, requestID, error);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ApplicationServer::GetGUIStyles(ServerApplication* application, uint32_t requestID, size_t firstIndex)
{
    PErrorCode error = PErrorCode::Success;
    size_t totalCount = 0;
    std::vector<PGUIStyleInfo> page;
    try
    {
        const std::vector<PGUIStyleInfo> styles = PGUIStyleFactory::Get().GetStyles();
        totalCount = styles.size();
        if (firstIndex > styles.size()) {
            PERROR_THROW_CODE(PErrorCode::INVAL);
        }
        const size_t end = std::min(styles.size(), firstIndex + GUI_STYLE_PAGE_SIZE);
        for (size_t index = firstIndex; index < end; ++index)
        {
            page.push_back(styles[index]);
            if (PAppserverInvoker<ASGetGUIStylesReply>::GetSize(requestID, error, firstIndex, totalCount, page) > PAPPSERVER_MSG_PAYLOAD_SIZE)
            {
                page.pop_back();
                if (page.empty()) {
                    PERROR_THROW_CODE(PErrorCode::OVERFLOW);
                }
                break;
            }
        }
    }
    PERROR_CATCH([&error](PErrorCode result) { error = result; });
    if (!application->SendEvent<ASGetGUIStylesReply>(requestID, error, firstIndex, totalCount, page)) {
        p_system_log<PLogSeverity::WARNING>(LogCategoryAppServer, "Unable to send GUI style catalog reply.");
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ApplicationServer::GetGUIStyleConfiguration(ServerApplication* application, uint32_t requestID)
{
    SendGUIStyleConfiguration(application, requestID, PErrorCode::Success);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ApplicationServer::SetGUIStyleConfiguration(ServerApplication* application, uint32_t requestID, const PString& style, const PString& variant)
{
    PErrorCode error = PErrorCode::Success;
    try
    {
        if (!PGUIStyleFactory::Get().HasVariant(style, variant)) {
            PERROR_THROW_CODE(PErrorCode::INVAL);
        }
        PString selectedStyle = style;
        PString selectedVariant = variant;
        SaveGUIStyleConfiguration(selectedStyle, selectedVariant);
        m_GUIStyleName.swap(selectedStyle);
        m_GUIStyleVariant.swap(selectedVariant);
        BroadcastGUIStyleConfiguration();
    }
    PERROR_CATCH([&error](PErrorCode result) { error = result; });
    SendGUIStyleConfiguration(application, requestID, error);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ApplicationServer::SendKeyboardConfiguration(ServerApplication* application, uint32_t requestID, PErrorCode error)
{
    if (!application->SendEvent<ASKeyboardConfigurationReply>(
        requestID,
        error,
        m_KeyboardManager.GetLayout(),
        m_KeyboardManager.GetVariant(),
        m_KeyboardManager.GetOptions())) {
        p_system_log<PLogSeverity::WARNING>(LogCategoryAppServer, "Could not send keyboard configuration reply.");
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ApplicationServer::SendGUIStyleConfiguration(ServerApplication* application, uint32_t requestID, PErrorCode error)
{
    if (!application->SendEvent<ASGUIStyleConfigurationReply>(requestID, error, m_GUIStyleName, m_GUIStyleVariant)) {
        p_system_log<PLogSeverity::WARNING>(LogCategoryAppServer, "Unable to send GUI style configuration reply.");
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ApplicationServer::LoadGUIStyleConfiguration()
{
    try
    {
        const PString directory = PStandardPaths::GetPath(PStandardPath::Settings);
        pugi::xml_document document;
        if (!directory.empty() && document.load_file((directory + "/GUIStyle.xml").c_str()))
        {
            const pugi::xml_node configuration = document.child("GUIStyle");
            PString style = configuration.attribute("style").as_string(DEFAULT_GUI_STYLE_NAME);
            PString variant = configuration.attribute("variant").as_string(DEFAULT_GUI_STYLE_VARIANT);
            if (!PGUIStyleFactory::Get().HasVariant(style, variant)) {
                PERROR_THROW_CODE(PErrorCode::INVAL);
            }
            m_GUIStyleName.swap(style);
            m_GUIStyleVariant.swap(variant);
        }
    }
    PERROR_CATCH([](PErrorCode error)
    {
        p_system_log<PLogSeverity::WARNING>(LogCategoryAppServer, "Unable to load saved GUI style configuration: {}", strerror(std::to_underlying(error)));
    });
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ApplicationServer::SaveGUIStyleConfiguration(const PString& style, const PString& variant)
{
    const PString directory = PStandardPaths::GetPath(PStandardPath::Settings);
    if (directory.empty()) {
        PERROR_THROW_CODE(PErrorCode::NOENT);
    }
    const PString filename = directory + "/GUIStyle.xml";
    const PString temporary = filename + ".tmp";
    PPath(filename).CreateFolders(false);

    pugi::xml_document document;
    pugi::xml_node configuration = document.append_child("GUIStyle");
    configuration.append_attribute("style") = style.c_str();
    configuration.append_attribute("variant") = variant.c_str();
    PScopeFail cleanup([&temporary]() { unlink(temporary.c_str()); });
    if (!document.save_file(temporary.c_str())) {
        PERROR_THROW_CODE(PErrorCode::IO);
    }
    if (rename(temporary.c_str(), filename.c_str()) != 0) {
        PERROR_THROW_CODE(PErrorCode(errno));
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ApplicationServer::BroadcastGUIStyleConfiguration()
{
    for (const auto& [handle, handler] : GetHandlers())
    {
        const Ptr<ServerApplication> application = ptr_dynamic_cast<ServerApplication>(handler);
        if (application != nullptr)
        {
            if (!application->SendEvent<ASGUIStyleChanged>(m_GUIStyleName, m_GUIStyleVariant)) {
                p_system_log<PLogSeverity::WARNING>(LogCategoryAppServer, "Unable to send GUI style selection to application {}.", handle);
            }
        }
    }
}

PFontManager& ApplicationServer::GetFontManager()
{
    assert(!IsRunning() || GetMutex().IsLocked());

    if (m_FontManager == nullptr)
    {
        Ptr<PFontManager> manager = ptr_new<PFontManager>();
        manager->ScanFonts();
        m_FontManager = std::move(manager);
    }
    return *m_FontManager;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ApplicationServer::RegisterApplication(pid_t processID, const PString& name)
{
    if (processID <= 0) {
        PERROR_THROW_CODE(PErrorCode::INVAL);
    }
    const PString directoryPath = PString::format_string("{}/{}", PAppserverTransport::DIRECTORY_PATH, processID);
    const int directory = open(directoryPath.c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    if (directory < 0) {
        PERROR_THROW_CODE(PErrorCode(errno));
    }
    PScopeExit closeDirectory([directory]() { close(directory); });
    std::array<int, 3> descriptors{-1, -1, -1};
    PScopeExit closeDescriptors([&descriptors]()
    {
        for (int descriptor : descriptors)
        {
            if (descriptor >= 0) {
                close(descriptor);
            }
        }
    });
    // Open the reply endpoint first so later setup failures can reject registration.
    descriptors[1] = openat(directory, PAppserverTransport::REPLY_FIFO_NAME, O_WRONLY | O_NONBLOCK | O_NOSIGPIPE | O_CLOEXEC);
    if (descriptors[1] < 0) {
        PERROR_THROW_CODE(PErrorCode(errno));
    }
    PScopeFail rejectRegistration([&descriptors]()
    {
        const PString empty;
        const size_t argumentSize = PAppserverInvoker<ASRegisterApplicationReply>::GetSize(INVALID_HANDLE, empty, empty);
        alignas(std::max_align_t) uint8_t buffer[sizeof(AppserverMessage) + argumentSize];
        AppserverMessage* message = reinterpret_cast<AppserverMessage*>(buffer);
        *message = {uint32_t(sizeof(buffer)), ASRegisterApplicationReply::HandlerID};
        PAppserverInvoker<ASRegisterApplicationReply> invoker;
        invoker(message + 1, argumentSize, INVALID_HANDLE, empty, empty);
        ssize_t written;
        do {
            written = write(descriptors[1], buffer, sizeof(buffer));
        } while (written < 0 && errno == EINTR);
    });
    descriptors[0] = openat(directory, PAppserverTransport::REQUEST_FIFO_NAME, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
    descriptors[2] = openat(directory, PAppserverTransport::EVENT_FIFO_NAME, O_WRONLY | O_NONBLOCK | O_NOSIGPIPE | O_CLOEXEC);
    for (int descriptor : descriptors)
    {
        if (descriptor < 0) {
            PERROR_THROW_CODE(PErrorCode(errno));
        }
        struct stat descriptorStat;
        if (fstat(descriptor, &descriptorStat) < 0) {
            PERROR_THROW_CODE(PErrorCode(errno));
        }
        if (!S_ISFIFO(descriptorStat.st_mode)) {
            PERROR_THROW_CODE(PErrorCode::INVAL);
        }
    }
    const int replyFlags = fcntl(descriptors[1], F_GETFL);
    if (replyFlags < 0 || fcntl(descriptors[1], F_SETFL, replyFlags & ~O_NONBLOCK) < 0) {
        PERROR_THROW_CODE(PErrorCode(errno));
    }
    // The constructor takes the descriptors only after it completes successfully.
    Ptr<ServerApplication> application = ptr_new<ServerApplication>(this, name, descriptors[0], descriptors[1], descriptors[2]);

    descriptors.fill(-1);
    rejectRegistration.release();

    PScopeFail removeApplication([this, &application]()
    {
        application->SendReply<ASRegisterApplicationReply>(INVALID_HANDLE, PString(), PString());
        RemoveApplication(ptr_raw_pointer_cast(application), false);
        std::erase(m_Applications, application);
    });
    
    m_Applications.push_back(application);
    
    AddApplicationStreamWait(ptr_raw_pointer_cast(application), application->GetRequestDescriptor(), ObjectWaitMode::Read);
    
    if (!AddHandler(application)) {
        PERROR_THROW_CODE(PErrorCode(errno));
    }
    
    PScopeFail removeHandler([this, &application]() { RemoveHandler(application); });
    
    if (!application->SendReply<ASRegisterApplicationReply>(application->GetHandle(), m_GUIStyleName, m_GUIStyleVariant)) {
        PERROR_THROW_CODE(PErrorCode(errno));
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ApplicationServer::AcceptApplications()
{
    m_RegistrationStreamReadReady = false;
    bool readMore = true;
    for (;;)
    {
        bool haveMessage = false;
        try {
            haveMessage = m_RegistrationReader.ReadMessage(m_RegistrationDescriptor, readMore);
        }
        PERROR_CATCH([this](PErrorCode error)
        {
            m_RegistrationReader.Reset();
            p_system_log<PLogSeverity::WARNING>(LogCategoryAppServer, "Unable to read application registration: {}", p_strerror(error));
        });
    
        if (!haveMessage) {
            break;
        }
        
        readMore = false;
        
        try
        {
            const AppserverMessage& message = m_RegistrationReader.GetMessage();
            if (message.Length > PIPE_BUF) {
                PERROR_THROW_CODE(PErrorCode::INVAL);
            }
            m_RegistrationDispatcher.Dispatch(message.Code, &message + 1, message.Length - sizeof(message), nullptr, 0);
        }
        PERROR_CATCH([](PErrorCode error)
        {
            p_system_log<PLogSeverity::WARNING>(LogCategoryAppServer, "Unable to register application: {}", p_strerror(error));
        });
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ApplicationServer::AddApplicationStreamWait(ServerApplication* application, int descriptor, ObjectWaitMode mode)
{
    m_WaitGroupReadyFlags.resize((FIRST_USER_WAIT_OBJECT_INDEX + m_InputDevices.size() + 1 + m_ApplicationStreamWaits.size() + 1 + 7) / 8);
    m_ApplicationStreamWaits.push_back(ApplicationStreamWait{application, descriptor, mode});
    PScopeFail removeEntry([this]() { m_ApplicationStreamWaits.pop_back(); });
    if (!GetWaitGroup().AddFile(descriptor, mode)) {
        PERROR_THROW_CODE(PErrorCode(errno));
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ApplicationServer::ProcessApplications()
{
    for (const Ptr<ServerApplication>& application : m_Applications) {
        application->ProcessIO();
    }
    for (auto application = m_Applications.begin(); application != m_Applications.end();)
    {
        if ((*application)->IsTerminal())
        {
            RemoveApplication(ptr_raw_pointer_cast(*application));
            application = m_Applications.erase(application);
        }
        else
        {
            ++application;
        }
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ApplicationServer::RemoveApplication(ServerApplication* application, bool removeHandler)
{
    application->Disconnect();
    std::erase_if(m_ApplicationStreamWaits, [this, application](const ApplicationStreamWait& entry)
    {
        if (entry.Application != application) {
            return false;
        }
        const bool removed = GetWaitGroup().RemoveFile(entry.Descriptor, entry.Mode);
        assert(removed);
        return true;
    });
    if (removeHandler) {
        RemoveHandler(ptr_tmp_cast(application));
    }
    application->RemoveViews();

    if (m_WindowManager == application)
    {
        m_WindowManager = nullptr;
        m_WindowIDs.Clear();
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

bool ApplicationServer::TrimBitmapCache(const CachedSrvBitmap* releasingBitmap) noexcept
{
    // Unregistering a bitmap can release other queued bitmap references.
    // The outer trim consumes entries added by those nested releases.
    if (m_TrimmingBitmapCache) {
        return false;
    }
    m_TrimmingBitmapCache = true;
    PScopeExit finishTrim([this] { m_TrimmingBitmapCache = false; });
    bool releasingBitmapDeleted = false;
    while (m_BitmapCacheSize > m_BitmapCacheSizeLimit && !m_UnusedBitmaps.IsEmpty())
    {
        CachedSrvBitmap* bitmap = m_UnusedBitmaps.GetFirst();
        RemoveCachedBitmap(bitmap);
        if (bitmap == releasingBitmap) {
            releasingBitmapDeleted = true;
        }
        delete bitmap;
    }
    return releasingBitmapDeleted;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ApplicationServer::RemoveCachedBitmap(CachedSrvBitmap* bitmap) noexcept
{
    if (bitmap->IsListMember()) {
        m_UnusedBitmaps.Remove(bitmap);
    }
    [[maybe_unused]] const size_t erased = m_BitmapCache.erase(bitmap->GetCacheKey());
    assert(erased == 1);
    assert(m_BitmapCacheSize >= bitmap->GetRasterSize());
    m_BitmapCacheSize -= bitmap->GetRasterSize();
    bitmap->SetCacheOwner(nullptr);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ApplicationServer::WaitForEvents(TimeValNanos deadline)
{
    // Deliver the last pending move even if no further input arrives.
    if (!m_PointerEventQueue.empty()) {
        deadline = std::min(deadline, m_NextMouseMoveTime);
    }
    std::fill(m_WaitGroupReadyFlags.begin(), m_WaitGroupReadyFlags.end(), 0);
    GetWaitGroup().WaitDeadline(GetMutex(), deadline, m_WaitGroupReadyFlags.data(), m_WaitGroupReadyFlags.size());
    size_t waitIndex = FIRST_USER_WAIT_OBJECT_INDEX + m_InputDevices.size();
    m_RegistrationStreamReadReady = (m_WaitGroupReadyFlags[waitIndex / 8] & (0x01U << (waitIndex % 8))) != 0;
    ++waitIndex;
    // Capture transport readiness before timers and queued callbacks can change
    // the wait-group membership.
    for (const ApplicationStreamWait& entry : m_ApplicationStreamWaits)
    {
        if ((m_WaitGroupReadyFlags[waitIndex / 8] & (0x01U << (waitIndex % 8))) != 0) {
            entry.Application->MarkStreamReady(entry.Mode);
        }
        ++waitIndex;
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ApplicationServer::OpenInputDevices()
{
    PDirectory inputDirectory("/dev/input");
    if (!inputDirectory.IsValid())
    {
        p_system_log<PLogSeverity::ERROR>(LogCategoryAppServer, "ApplicationServer::OpenInputDevices() failed to open /dev/input: {}", strerror(errno));
        return;
    }

    PString deviceName;
    while (inputDirectory.GetNextEntry(deviceName))
    {
        if (deviceName.is_dot_or_dot_dot()) {
            continue;
        }

        const int inputDevice = openat(inputDirectory.GetFileDescriptor(), deviceName.c_str(), O_RDONLY | O_NONBLOCK);
        if (inputDevice == -1)
        {
            p_system_log<PLogSeverity::ERROR>(LogCategoryAppServer, "ApplicationServer::OpenInputDevices() failed to open {}: {}", deviceName, strerror(errno));
            continue;
        }

        if (!GetWaitGroup().AddFile(inputDevice))
        {
            p_system_log<PLogSeverity::ERROR>(LogCategoryAppServer, "ApplicationServer::OpenInputDevices() failed to add {} to wait group: {}", deviceName, strerror(errno));
            close(inputDevice);
            continue;
        }

        m_InputDevices.push_back(InputDevice{deviceName, inputDevice});
        ReadRegisteredInputDevices(inputDevice, deviceName);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ApplicationServer::ReadRegisteredInputDevices(int inputDevice, const PString& deviceName)
{
    try
    {
        PInputDeviceControl deviceControl(inputDevice);
        std::vector<PInputDeviceInfo> registeredDevices;

        for (;;)
        {
            const size_t registeredDeviceCount = deviceControl.GetRegisteredDevices(registeredDevices.data(), registeredDevices.size());
            if (registeredDeviceCount <= registeredDevices.size())
            {
                registeredDevices.resize(registeredDeviceCount);
                break;
            }
            registeredDevices.resize(registeredDeviceCount);
        }

        for (const PInputDeviceInfo& device : registeredDevices)
        {
            m_RegisteredInputDevices[device.SourceID] = device.ClassID;
            if (device.ClassID == PInputClass::Keyboard) {
                m_KeyboardManager.AddDevice(device.SourceID);
            }
        }
    }
    catch (const std::exception& error)
    {
        p_system_log<PLogSeverity::ERROR>(LogCategoryAppServer, "ApplicationServer::ReadRegisteredInputDevices() failed to query {}: {}", deviceName, error.what());
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ApplicationServer::ReadInputEvents()
{
    for (size_t i = 0; i < m_InputDevices.size(); ++i)
    {
        const size_t waitIndex = FIRST_USER_WAIT_OBJECT_INDEX + i;
        if ((m_WaitGroupReadyFlags[waitIndex / 8] & (0x01U << (waitIndex % 8))) != 0)
        {
            const InputDevice& inputDevice = m_InputDevices[i];
            ReadInputEvents(inputDevice.FileDescriptor, inputDevice.Name);
        }
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ApplicationServer::ReadInputEvents(int inputDevice, const PString& deviceName)
{
    if (inputDevice == -1) {
        return;
    }

    for (;;)
    {
        const ssize_t bytesRead = read(inputDevice, m_InputEventBuffer.data(), m_InputEventBuffer.size());

        if (bytesRead > 0)
        {
            const uint8_t* currentEventData = m_InputEventBuffer.data();
            size_t remainingLength = size_t(bytesRead);

            while (remainingLength > 0)
            {
                if (remainingLength < sizeof(PInputEvent))
                {
                    p_system_log<PLogSeverity::ERROR>(LogCategoryAppServer, "ApplicationServer::ReadInputEvents() received truncated {} input event header: {}", deviceName, remainingLength);
                    break;
                }

                const PInputEvent* eventHeader = reinterpret_cast<const PInputEvent*>(currentEventData);
                if (eventHeader->EventSize < sizeof(PInputEvent) || eventHeader->EventSize > remainingLength)
                {
                    p_system_log<PLogSeverity::ERROR>(LogCategoryAppServer, "ApplicationServer::ReadInputEvents() received invalid {} input event size: {} of {}", deviceName, eventHeader->EventSize, remainingLength);
                    break;
                }

                switch (eventHeader->EventType)
                {
                    case PInputEventType::DeviceEvent:
                        HandleInputDeviceEvent(*eventHeader, deviceName);
                        break;

                    case PInputEventType::MouseEvent:
                        if (eventHeader->ClassID != PInputClass::Mouse)
                        {
                            p_system_log<PLogSeverity::ERROR>(LogCategoryAppServer, "ApplicationServer::ReadInputEvents() received mouse event with input class {} from {}.", std::to_underlying(eventHeader->ClassID), deviceName);
                        }
                        else if (eventHeader->EventSize < sizeof(PMouseEvent))
                        {
                            p_system_log<PLogSeverity::ERROR>(LogCategoryAppServer, "ApplicationServer::ReadInputEvents() received truncated mouse event: {}", eventHeader->EventSize);
                        }
                        else
                        {
                            QueueMouseEvent(*reinterpret_cast<const PMouseEvent*>(currentEventData));
                        }
                        break;

                    case PInputEventType::TouchEvent:
                        if (eventHeader->ClassID != PInputClass::TouchScreen)
                        {
                            p_system_log<PLogSeverity::ERROR>(LogCategoryAppServer, "ApplicationServer::ReadInputEvents() received touch event with input class {} from {}.", std::to_underlying(eventHeader->ClassID), deviceName);
                        }
                        else if (eventHeader->EventSize < sizeof(PTouchEvent))
                        {
                            p_system_log<PLogSeverity::ERROR>(LogCategoryAppServer, "ApplicationServer::ReadInputEvents() received truncated touch event: {}", eventHeader->EventSize);
                        }
                        else
                        {
                            QueueTouchEvent(*reinterpret_cast<const PTouchEvent*>(currentEventData));
                        }
                        break;

                    case PInputEventType::RawKeyEvent:
                        if (eventHeader->ClassID != PInputClass::Keyboard)
                        {
                            p_system_log<PLogSeverity::ERROR>(LogCategoryAppServer, "ApplicationServer::ReadInputEvents() received key event with input class {} from {}.", std::to_underlying(eventHeader->ClassID), deviceName);
                        }
                        else if (eventHeader->EventSize < sizeof(PRawKeyEvent))
                        {
                            p_system_log<PLogSeverity::ERROR>(LogCategoryAppServer, "ApplicationServer::ReadInputEvents() received truncated key event: {}", eventHeader->EventSize);
                        }
                        else
                        {
                            const PRawKeyEvent& keyEvent = *reinterpret_cast<const PRawKeyEvent*>(currentEventData);
                            if (keyEvent.EventID == PInputEventID::KeyDown || keyEvent.EventID == PInputEventID::KeyUp) {
                                m_KeyboardManager.HandleKeyEvent(keyEvent);
                            } else {
                                p_system_log<PLogSeverity::ERROR>(LogCategoryAppServer, "ApplicationServer::ReadInputEvents() received invalid key event ID {} from {}.", std::to_underlying(keyEvent.EventID), deviceName);
                            }
                        }
                        break;

                    default:
                        break;
                }

                currentEventData += eventHeader->EventSize;
                remainingLength -= eventHeader->EventSize;
            }
            continue;
        }
        else if (bytesRead < 0)
        {
            if (errno == EINTR) {
                continue;
            }
            if (errno != EAGAIN && errno != EWOULDBLOCK) {
                p_system_log<PLogSeverity::ERROR>(LogCategoryAppServer, "ApplicationServer::ReadInputEvents() failed to read {} input: {}", deviceName, strerror(errno));
            }
            break;
        }
        else
        {
            break;
        }
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ApplicationServer::HandleInputDeviceEvent(const PInputEvent& event, const PString& deviceName)
{
    bool deviceListChanged = false;

    if (event.EventID == PInputEventID::DeviceAdded)
    {
        const auto [deviceIterator, inserted] = m_RegisteredInputDevices.emplace(event.SourceID, event.ClassID);
        deviceListChanged = inserted;
        if (event.ClassID == PInputClass::Keyboard) {
            m_KeyboardManager.AddDevice(event.SourceID);
        }

        if (!inserted && deviceIterator->second != event.ClassID)
        {
            p_system_log<PLogSeverity::ERROR>(LogCategoryAppServer, "ApplicationServer::HandleInputDeviceEvent() source {} changed class from {} to {} on {}.", event.SourceID, std::to_underlying(deviceIterator->second), std::to_underlying(event.ClassID), deviceName);
            deviceIterator->second = event.ClassID;
            deviceListChanged = true;
        }
    }
    else if (event.EventID == PInputEventID::DeviceRemoved)
    {
        const auto deviceIterator = m_RegisteredInputDevices.find(event.SourceID);
        if (deviceIterator != m_RegisteredInputDevices.end())
        {
            if (deviceIterator->second != event.ClassID)
            {
                p_system_log<PLogSeverity::ERROR>(LogCategoryAppServer, "ApplicationServer::HandleInputDeviceEvent() source {} removal has class {} instead of {} on {}.", event.SourceID, std::to_underlying(event.ClassID), std::to_underlying(deviceIterator->second), deviceName);
            }
            if (deviceIterator->second == PInputClass::Keyboard) {
                m_KeyboardManager.RemoveDevice(event.SourceID);
            }
            m_RegisteredInputDevices.erase(deviceIterator);
            deviceListChanged = true;
        }
    }
    else
    {
        p_system_log<PLogSeverity::ERROR>(LogCategoryAppServer, "ApplicationServer::HandleInputDeviceEvent() received invalid device event ID {} from {}.", std::to_underlying(event.EventID), deviceName);
    }

    if (deviceListChanged)
    {
        switch (event.ClassID)
        {
            case PInputClass::Keyboard: UpdateVirtualKeyboard();        break;
            case PInputClass::Mouse:    UpdateMouseCursorVisibility();  break;
            default: break;
        }
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

bool ApplicationServer::HasInputDevice(PInputClass classID) const
{
    return std::any_of(
        m_RegisteredInputDevices.begin(),
        m_RegisteredInputDevices.end(),
        [classID](const auto& device) { return device.second == classID; }
    );
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ApplicationServer::UpdateVirtualKeyboard()
{
    if (m_WindowManager != nullptr)
    {
        bool sent;
        if (m_KeyboardFocusView != nullptr
            && m_KeyboardFocusView->GetFocusKeyboardMode() != PFocusKeyboardMode::None
            && !HasInputDevice(PInputClass::Keyboard))
        {
            sent = m_WindowManager->SendEvent<ASWindowManagerEnableVKeyboard>(
                m_KeyboardFocusView->ConvertToScreen(m_KeyboardFocusView->GetBounds()),
                m_KeyboardFocusView->GetFocusKeyboardMode() == PFocusKeyboardMode::Numeric);
        }
        else
        {
            sent = m_WindowManager->SendEvent<ASWindowManagerDisableVKeyboard>();
        }
        if (!sent) {
            p_system_log<PLogSeverity::ERROR>(LogCategoryAppServer, "Unable to send virtual-keyboard notification: {}", strerror(errno));
        }
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ApplicationServer::QueuePointerEvent(const PPointerEvent& event)
{
    if (event.EventType == PPointerEventType::Invalid) {
        return;
    }

    const bool isMoveEvent = event.EventType == PPointerEventType::Move;
    const bool isWheelEvent = event.EventType == PPointerEventType::Wheel;

    if ((isMoveEvent || isWheelEvent) && !m_PointerEventQueue.empty())
    {
        PPointerEvent& queuedEvent = m_PointerEventQueue.back();
        if (queuedEvent.EventType == event.EventType && queuedEvent.PointerID == event.PointerID
            && queuedEvent.Qualifiers == event.Qualifiers && (!isMoveEvent || queuedEvent.Buttons == event.Buttons))
        {
            if (isMoveEvent)
            {
                queuedEvent = event;
                return;
            }

            const bool horizontalDirectionMatches =
                queuedEvent.WheelDelta.x == 0.0f
                || event.WheelDelta.x == 0.0f
                || (queuedEvent.WheelDelta.x < 0.0f) == (event.WheelDelta.x < 0.0f);
            const bool verticalDirectionMatches =
                queuedEvent.WheelDelta.y == 0.0f
                || event.WheelDelta.y == 0.0f
                || (queuedEvent.WheelDelta.y < 0.0f) == (event.WheelDelta.y < 0.0f);
            if (horizontalDirectionMatches && verticalDirectionMatches)
            {
                const PPoint accumulatedWheelDelta = queuedEvent.WheelDelta + event.WheelDelta;
                queuedEvent = event;
                queuedEvent.WheelDelta = accumulatedWheelDelta;
                return;
            }
        }
    }
    m_PointerEventQueue.push(event);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ApplicationServer::QueueMouseEvent(const PMouseEvent& event)
{
    const PPoint position = UpdateMousePosition(event);
    QueuePointerEvent(CreatePointerEvent(event, position));
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ApplicationServer::QueueTouchEvent(const PTouchEvent& event)
{
    QueuePointerEvent(CreatePointerEvent(event));
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PPoint ApplicationServer::UpdateMousePosition(const PMouseEvent& event)
{
    if (event.EventID == PInputEventID::MouseMove)
    {
        m_MousePosition = ClampMousePosition(m_MousePosition + event.Position);
        s_DisplayDriver->SetMousePos(PIPoint(m_MousePosition));
    }
    return m_MousePosition;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PPoint ApplicationServer::ClampMousePosition(const PPoint& position) const
{
    const PRect screenFrame = GetScreenFrame();
    return PPoint(
        std::clamp(position.x, screenFrame.left, std::max(screenFrame.left, screenFrame.right - 1.0f)),
        std::clamp(position.y, screenFrame.top, std::max(screenFrame.top, screenFrame.bottom - 1.0f))
    );
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ApplicationServer::BeginPointerGesture(
    PointerRouteState& pointerState, const PPointerEvent& event)
{
    PointerGestureState& gesture = pointerState.Gesture;
    gesture.StartPosition = event.ScreenPosition;
    gesture.StartTime = event.Timestamp;
    gesture.Button = event.Button;
    gesture.TapEligible = true;
    gesture.LongPressEligible = true;
    gesture.LongPressTimer.Start(true);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ApplicationServer::UpdatePointerGesture(
    PointerRouteState& pointerState, const PPointerEvent& event)
{
    const PointerGestureState& gesture = pointerState.Gesture;
    if ((gesture.TapEligible || gesture.LongPressEligible)
        && (event.ScreenPosition - gesture.StartPosition).LengthSqr()
            > BEGIN_DRAG_OFFSET * BEGIN_DRAG_OFFSET)
    {
        CancelPointerGesture(pointerState);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

bool ApplicationServer::EndPointerGesture(
    PointerRouteState& pointerState, const PPointerEvent& event)
{
    const PointerGestureState& gesture = pointerState.Gesture;
    const TimeValNanos gestureDuration =
        event.Timestamp - gesture.StartTime;
    const bool generateTap =
        gesture.TapEligible
        && gestureDuration >= TimeValNanos::zero
        && gestureDuration <= TimeValNanos::FromSeconds(TAP_MAX_DURATION);

    CancelPointerGesture(pointerState);
    return generateTap;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ApplicationServer::CancelPointerGesture(PointerRouteState& pointerState)
{
    PointerGestureState& gesture = pointerState.Gesture;
    gesture.LongPressTimer.Stop();
    gesture.Button = PMouseButton::None;
    gesture.TapEligible = false;
    gesture.LongPressEligible = false;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ApplicationServer::SlotLongPressTimer(PEventTimer* timer)
{
    const PPointerID pointerID = PPointerID(timer->GetID());
    auto iterator = m_PointerRouteMap.find(pointerID);
    if (iterator != m_PointerRouteMap.end()
        && iterator->second.Gesture.LongPressEligible)
    {
        PointerRouteState& pointerState = iterator->second;
        PointerGestureState& gesture = pointerState.Gesture;
        gesture.TapEligible = false;
        gesture.LongPressEligible = false;

        PPointerEvent longPressEvent = pointerState.LastEvent;
        longPressEvent.EventType = PPointerEventType::LongPress;
        longPressEvent.Timestamp = get_monotonic_time();
        longPressEvent.Button = gesture.Button;
        HandlePointerEvent(pointerState, longPressEvent);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PMouseButton ApplicationServer::GetTouchPointerButton(const PTouchEvent& touchEvent)
{
    switch (touchEvent.EventID)
    {
        case PInputEventID::TouchDown:
        case PInputEventID::TouchUp:
            return TOUCH_POINTER_BUTTON;

        default:
            return PMouseButton::None;
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PPointerButtonMask ApplicationServer::GetTouchPointerButtons(const PTouchEvent& touchEvent)
{
    return (touchEvent.EventID == PInputEventID::TouchUp)
        ? PPointerButtonMaskNone
        : GetPointerButtonMask(TOUCH_POINTER_BUTTON);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PPointerEventType ApplicationServer::GetPointerEventType(PInputEventID eventID)
{
    switch (eventID)
    {
        case PInputEventID::MouseDown:
        case PInputEventID::TouchDown:
            return PPointerEventType::Down;

        case PInputEventID::MouseUp:
        case PInputEventID::TouchUp:
            return PPointerEventType::Up;

        case PInputEventID::MouseMove:
        case PInputEventID::TouchMove:
            return PPointerEventType::Move;

        case PInputEventID::MouseWheel:
            return PPointerEventType::Wheel;

        default:
            return PPointerEventType::Invalid;
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PPointerEvent ApplicationServer::CreatePointerEvent(const PMouseEvent& mouseEvent, const PPoint& position) const
{
    PPointerEvent pointerEvent;
    pointerEvent.PointerID = PMousePointerID;
    pointerEvent.EventType = GetPointerEventType(mouseEvent.EventID);
    pointerEvent.Timestamp = mouseEvent.Timestamp;
    pointerEvent.ToolType = PMotionToolType::Mouse;
    pointerEvent.SupportsHover = true;
    pointerEvent.Button = mouseEvent.Button;
    pointerEvent.Buttons = mouseEvent.Buttons;
    pointerEvent.Pressure = (mouseEvent.Buttons != PPointerButtonMaskNone) ? 1.0f : 0.0f;
    pointerEvent.ScreenPosition = position;
    pointerEvent.ViewPosition = position;
    if (mouseEvent.EventID == PInputEventID::MouseWheel) {
        pointerEvent.WheelDelta = mouseEvent.Position;
    }
    pointerEvent.Qualifiers = m_KeyboardManager.GetQualifiers();
    return pointerEvent;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PPointerEvent ApplicationServer::CreatePointerEvent(const PTouchEvent& touchEvent) const
{
    PPointerEvent pointerEvent;
    pointerEvent.PointerID = GetTouchPointerID(touchEvent.TouchID);
    pointerEvent.EventType = GetPointerEventType(touchEvent.EventID);
    pointerEvent.Timestamp = touchEvent.Timestamp;
    pointerEvent.ToolType = touchEvent.ToolType;
    pointerEvent.Button = GetTouchPointerButton(touchEvent);
    pointerEvent.Buttons = GetTouchPointerButtons(touchEvent);
    pointerEvent.Pressure = touchEvent.Pressure;
    pointerEvent.ScreenPosition = touchEvent.Position;
    pointerEvent.ViewPosition = touchEvent.Position;
    pointerEvent.Qualifiers = m_KeyboardManager.GetQualifiers();
    return pointerEvent;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

bool ApplicationServer::ApplyMouseCursor(PMouseCursorID cursorID)
{
    if (cursorID == m_CurrentMouseCursorID) {
        return true;
    }

    PMouseCursorBitmap cursorBitmap;
    bool isVisible = false;
    if (!GetStandardMouseCursorBitmap(cursorID, cursorBitmap, isVisible))
    {
        p_system_log<PLogSeverity::ERROR>(LogCategoryAppServer, "ApplicationServer::ApplyMouseCursor() invalid cursor ID: {}", cursorID);
        return false;
    }

    if (!isVisible)
    {
        m_IsMouseCursorRequestedVisible = false;
        UpdateMouseCursorVisibility();
        m_CurrentMouseCursorID = cursorID;
        return true;
    }

    if (s_DisplayDriver->SetMouseCursorBitmap(cursorBitmap))
    {
        m_IsMouseCursorRequestedVisible = true;
        UpdateMouseCursorVisibility();
        m_CurrentMouseCursorID = cursorID;
        return true;
    }

    p_system_log<PLogSeverity::WARNING>(LogCategoryAppServer, "ApplicationServer::ApplyMouseCursor() display driver rejected cursor ID: {}", cursorID);
    return false;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ApplicationServer::UpdateMouseCursor()
{
    PMouseCursorID cursorID = ToMouseCursorID(PStandardMouseCursor::Pointer);
    if (!m_MouseCursorStack.empty()) {
        cursorID = m_MouseCursorStack.back().CursorID;
    }
    ApplyMouseCursor(cursorID);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ApplicationServer::UpdateMouseCursorVisibility()
{
    s_DisplayDriver->SetMouseCursorVisible(m_IsMouseCursorRequestedVisible && HasInputDevice(PInputClass::Mouse));
}

///////////////////////////////////////////////////////////////////////////////

void ApplicationServer::DispatchPointerEvents(bool allowDeferral)
{
    static constexpr TimeValNanos MOUSE_MOVE_INTERVAL = TimeValNanos::FromMilliseconds(8);

    while (!m_PointerEventQueue.empty())
    {
        const PPointerEvent&    event           = m_PointerEventQueue.front();
        PointerRouteState&      pointerState    = GetPointerRouteState(event.PointerID);

        if (event.PointerID == PMousePointerID && event.EventType == PPointerEventType::Move
            && event.Buttons == PPointerButtonMaskNone && pointerState.Capture.Application == nullptr)
        {
            // Only the last move can be replaced without delaying a subsequent event.
            const TimeValNanos now = get_monotonic_time();
            if (allowDeferral && m_PointerEventQueue.size() == 1 && now < m_NextMouseMoveTime) {
                break;
            }
            m_NextMouseMoveTime = now + MOUSE_MOVE_INTERVAL;
        }
        HandlePointerEvent(pointerState, event);
        m_PointerEventQueue.pop();
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ApplicationServer::HandlePointerEvent(PointerRouteState& pointerState, const PPointerEvent& event)
{
    bool generateTap = false;
    switch (event.EventType)
    {
        case PPointerEventType::Down:
            BeginPointerGesture(pointerState, event);
            break;

        case PPointerEventType::Move:
            UpdatePointerGesture(pointerState, event);
            break;

        case PPointerEventType::Up:
            generateTap = EndPointerGesture(pointerState, event);
            break;

        case PPointerEventType::Cancel:
            CancelPointerGesture(pointerState);
            break;

        case PPointerEventType::Invalid:
        case PPointerEventType::LongPress:
        case PPointerEventType::Tap:
        case PPointerEventType::Enter:
        case PPointerEventType::Leave:
        case PPointerEventType::Over:
        case PPointerEventType::Out:
        case PPointerEventType::Wheel:
            break;
    }
    pointerState.LastEvent = event;

    if (generateTap)
    {
        PPointerEvent tapEvent = event;
        tapEvent.EventType = PPointerEventType::Tap;
        RoutePointerEvent(pointerState, tapEvent);
    }
    RoutePointerEvent(pointerState, event);

    if (!event.SupportsHover
        && (event.EventType == PPointerEventType::Up
            || event.EventType == PPointerEventType::Cancel))
    {
        m_PointerRouteMap.erase(event.PointerID);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ApplicationServer::RoutePointerEvent(
    PointerRouteState& pointerState, const PPointerEvent& event)
{
    if (event.SupportsHover) {
        HandleHoverPointerEvent(pointerState, event);
    } else {
        HandleNonHoverPointerEvent(pointerState, event);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ApplicationServer::HandleHoverPointerEvent(
    PointerRouteState& pointerState, const PPointerEvent& event)
{
    const PointerCaptureState captureState = pointerState.Capture;
    const Ptr<PServerView> rootView = (captureState.RootView != nullptr)
        ? ptr_tmp_cast(captureState.RootView)
        : m_ScreenTarget->GetRootView()->FindPointerEventRootView(event.ScreenPosition);
    DeliverPointerEvent(pointerState, rootView, event, captureState.CaptureID);

    if (event.EventType == PPointerEventType::Up
        || event.EventType == PPointerEventType::Cancel)
    {
        pointerState.Capture = PointerCaptureState();
        if (event.EventType == PPointerEventType::Cancel) {
            NotifyPointerExitedRootView(pointerState, event);
        } else {
            ReevaluatePointerRoute(pointerState);
        }
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ApplicationServer::HandleNonHoverPointerEvent(
    PointerRouteState& pointerState, const PPointerEvent& event)
{
    if (event.EventType == PPointerEventType::Down)
    {
        const Ptr<PServerView> rootView =
            m_ScreenTarget->GetRootView()->FindPointerEventRootView(event.ScreenPosition);
        BeginImplicitPointerCapture(pointerState, rootView);
        DeliverPointerEvent(
            pointerState, rootView, event, pointerState.Capture.CaptureID);
    }
    else if (pointerState.Capture.RootView != nullptr)
    {
        DeliverPointerEvent(
            pointerState,
            ptr_tmp_cast(pointerState.Capture.RootView),
            event,
            pointerState.Capture.CaptureID);
    }

    if (event.EventType == PPointerEventType::Up
        || event.EventType == PPointerEventType::Cancel)
    {
        pointerState.Capture = PointerCaptureState();
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

ApplicationServer::PointerRouteState& ApplicationServer::GetPointerRouteState(PPointerID pointerID)
{
    auto [iterator, inserted] = m_PointerRouteMap.try_emplace(pointerID);
    if (inserted)
    {
        PointerRouteState& pointerState = iterator->second;
        pointerState.Gesture.LongPressTimer.Set(LONG_PRESS_DELAY, true);
        pointerState.Gesture.LongPressTimer.SetID(int32_t(pointerID));
        pointerState.Gesture.LongPressTimer.SignalTrigged.Connect(
            this, &ApplicationServer::SlotLongPressTimer);
    }
    return iterator->second;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ApplicationServer::NotifyPointerExitedRootView(PointerRouteState& pointerState, const PPointerEvent& event)
{
    PServerView* deliveredRootView = pointerState.DeliveredRootView;
    pointerState.DeliveredRootView = nullptr;

    if (deliveredRootView != nullptr) {
        deliveredRootView->SendPointerRootViewUpdate(event, PPointerRootViewUpdateType::Exited);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ApplicationServer::DeliverPointerEvent(
    PointerRouteState& pointerState,
    Ptr<PServerView> rootView,
    const PPointerEvent& event,
    PPointerCaptureID captureID)
{
    if (event.SupportsHover && pointerState.DeliveredRootView != ptr_raw_pointer_cast(rootView)) {
        NotifyPointerExitedRootView(pointerState, event);
    }
    if (rootView != nullptr && rootView->SendPointerEvent(event, captureID)) {
        pointerState.DeliveredRootView = ptr_raw_pointer_cast(rootView);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ApplicationServer::ReevaluatePointerRoute(PointerRouteState& pointerState)
{
    const PPointerEvent& event = pointerState.LastEvent;
    const Ptr<PServerView> rootView = (pointerState.Capture.RootView != nullptr)
        ? ptr_tmp_cast(pointerState.Capture.RootView)
        : m_ScreenTarget->GetRootView()->FindPointerEventRootView(event.ScreenPosition);

    if (rootView != pointerState.DeliveredRootView) {
        NotifyPointerExitedRootView(pointerState, event);
    }
    if (rootView != nullptr
        && rootView->SendPointerRootViewUpdate(event, PPointerRootViewUpdateType::Reevaluate))
    {
        pointerState.DeliveredRootView = ptr_raw_pointer_cast(rootView);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ApplicationServer::RefreshPointerRoutes()
{
    if (m_PointerRoutesInvalid)
    {
        m_PointerRoutesInvalid = false;
        for (auto& pointerEntry : m_PointerRouteMap)
        {
            PointerRouteState& pointerState = pointerEntry.second;
            if (pointerState.LastEvent.SupportsHover && pointerState.Capture.Application == nullptr) {
                ReevaluatePointerRoute(pointerState);
            }
        }
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ApplicationServer::BeginImplicitPointerCapture(
    PointerRouteState& pointerState, Ptr<PServerView> rootView)
{
    if (pointerState.Capture.Application != nullptr)
    {
        const PointerCaptureState previousCapture = pointerState.Capture;
        pointerState.Capture = PointerCaptureState();
        previousCapture.Application->HandlePointerCaptureLost(
            pointerState.LastEvent.PointerID,
            previousCapture.CaptureID,
            PPointerCaptureLostReason::PointerCancel);
    }

    if (rootView != nullptr && rootView->GetOwnerApplication() != nullptr)
    {
        pointerState.Capture = PointerCaptureState
        {
            .Application = rootView->GetOwnerApplication(),
            .RootView = ptr_raw_pointer_cast(rootView),
            .CaptureID = AllocatePointerCaptureID(),
            .Mode = PPointerCaptureMode::Preemptible
        };
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ApplicationServer::GrantPointerCapture(
    PPointerID pointerID,
    PointerRouteState& pointerState,
    ServerApplication* application,
    Ptr<PServerView> rootView,
    PPointerCaptureRequestID requestID,
    PPointerCaptureMode mode)
{
    const PointerCaptureState previousCapture = pointerState.Capture;
    const bool rootViewChanged = pointerState.DeliveredRootView != ptr_raw_pointer_cast(rootView);
    const PPointerCaptureID captureID = AllocatePointerCaptureID();

    pointerState.Capture = PointerCaptureState
    {
        .Application = application,
        .RootView = ptr_raw_pointer_cast(rootView),
        .CaptureID = captureID,
        .Mode = mode
    };

    if (previousCapture.Application != nullptr) {
        previousCapture.Application->HandlePointerCaptureLost(
            pointerID,
            previousCapture.CaptureID,
            PPointerCaptureLostReason::Stolen);
    }

    application->HandlePointerCaptureRequestReply(
        pointerID, requestID, rootView, captureID, pointerState.LastEvent);

    if (rootViewChanged)
    {
        if (pointerState.LastEvent.SupportsHover)
        {
            NotifyPointerExitedRootView(pointerState, pointerState.LastEvent);
            ReevaluatePointerRoute(pointerState);
        }
        else
        {
            pointerState.DeliveredRootView = ptr_raw_pointer_cast(rootView);
        }
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ApplicationServer::RejectPointerCaptureRequest(
    PPointerID pointerID,
    PointerRouteState& pointerState,
    ServerApplication* application,
    Ptr<PServerView> rootView,
    PPointerCaptureRequestID requestID)
{
    application->HandlePointerCaptureRequestReply(
        pointerID,
        requestID,
        rootView,
        PInvalidPointerCaptureID,
        pointerState.LastEvent);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ApplicationServer::SetPointerCapture(
    PPointerID pointerID,
    ServerApplication* application,
    Ptr<PServerView> rootView,
    PPointerCaptureID captureID,
    PPointerCaptureRequestID requestID,
    PPointerCaptureMode mode)
{
    if (application == nullptr || rootView == nullptr
        || rootView->GetOwnerApplication() != application) {
        return;
    }

    auto pointerIterator = m_PointerRouteMap.find(pointerID);
    if (pointerIterator == m_PointerRouteMap.end())
    {
        if (captureID != PInvalidPointerCaptureID)
        {
            application->HandlePointerCaptureLost(
                pointerID, captureID, PPointerCaptureLostReason::Stolen);
        }
        else if (requestID != PInvalidPointerCaptureRequestID)
        {
            PPointerEvent invalidEvent;
            application->HandlePointerCaptureRequestReply(
                pointerID,
                requestID,
                rootView,
                PInvalidPointerCaptureID,
                invalidEvent);
        }
        return;
    }

    PointerRouteState& pointerState = pointerIterator->second;
    PointerCaptureState& currentCapture = pointerState.Capture;

    if (captureID != PInvalidPointerCaptureID)
    {
        if (currentCapture.Application == application && currentCapture.CaptureID == captureID)
        {
            currentCapture.RootView = ptr_raw_pointer_cast(rootView);
            currentCapture.Mode = mode;
            pointerState.DeliveredRootView = ptr_raw_pointer_cast(rootView);
        }
        else
        {
            application->HandlePointerCaptureLost(
                pointerID, captureID, PPointerCaptureLostReason::Stolen);
        }
        return;
    }

    if (requestID != PInvalidPointerCaptureRequestID)
    {
        const bool captureCanBeStolen = currentCapture.Application == nullptr
            || currentCapture.Application == application
            || currentCapture.Mode == PPointerCaptureMode::Preemptible;
        if (pointerState.LastEvent.Buttons != PPointerButtonMaskNone && captureCanBeStolen) {
            GrantPointerCapture(pointerID, pointerState, application, rootView, requestID, mode);
        } else {
            RejectPointerCaptureRequest(pointerID, pointerState, application, rootView, requestID);
        }
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ApplicationServer::ReleasePointerCapture(
    PPointerID pointerID,
    ServerApplication* application,
    PPointerCaptureID captureID)
{
    auto iterator = m_PointerRouteMap.find(pointerID);
    if (iterator == m_PointerRouteMap.end()) {
        return;
    }

    PointerCaptureState& captureState = iterator->second.Capture;
    if (application != captureState.Application) {
        return;
    }
    if (captureID != captureState.CaptureID) {
        return;
    }

    captureState = PointerCaptureState();
    if (iterator->second.LastEvent.SupportsHover) {
        ReevaluatePointerRoute(iterator->second);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PPointerCaptureID ApplicationServer::AllocatePointerCaptureID()
{
    const PPointerCaptureID captureID = m_NextPointerCaptureID;
    m_NextPointerCaptureID++;
    if (m_NextPointerCaptureID == PInvalidPointerCaptureID) {
        m_NextPointerCaptureID = PFirstPointerCaptureID;
    }
    return captureID;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ApplicationServer::SetKeyboardFocus(Ptr<PServerView> view, bool focus)
{
    if (focus)
    {
        if (m_KeyboardFocusView != ptr_raw_pointer_cast(view)) {
            m_KeyboardManager.SetFocused(view != nullptr);
        }
        m_KeyboardFocusView = ptr_raw_pointer_cast(view);
        UpdateVirtualKeyboard();
    }
    else if (view == m_KeyboardFocusView)
    {
        m_KeyboardManager.SetFocused(false);
        m_KeyboardFocusView = nullptr;
        UpdateVirtualKeyboard();
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

Ptr<PServerView> ApplicationServer::GetKeyboardFocus() const
{
    return ptr_tmp_cast(m_KeyboardFocusView);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ApplicationServer::UpdateViewFocusMode(PServerView* view)
{
    if (view == m_KeyboardFocusView) {
        UpdateVirtualKeyboard();
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ApplicationServer::PowerLost(bool hasPower)
{
    m_HasPower = hasPower;
    try
    {
        s_DisplayDriver->PowerLost(hasPower);
    }
    PERROR_CATCH([this](PErrorCode error)
    {
        p_system_log<PLogSeverity::ERROR>(LogCategoryAppServer, "Display operation failed: {}", p_strerror(error));
        RecoverDisplayDriver();
    });
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

int appserver_main(int argc, char* argv[])
{
    const char* devicePath = (argc > 1) ? argv[1] : "/dev/ra8875";
    ApplicationServer* applicationServer = new ApplicationServer(ptr_new<PDisplayDriver>(devicePath));
    p_system_log<PLogSeverity::INFO_LOW_VOL>(LogCat_General, "Application server started.");
    applicationServer->Adopt();
    return 0;
}

static PAppDefinition g_AppServerAppDef("appserver", "Server providing GUI and other services to applications.", appserver_main);
