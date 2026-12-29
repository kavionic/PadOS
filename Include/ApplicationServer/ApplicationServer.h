// This file is part of PadOS.
//
// Copyright (c) 2018-2026 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////
// Created: 17.03.2018 20:45:17

#pragma once

#include <array>
#include <map>
#include <queue>
#include <utility>
#include <vector>

#include <stdint.h>

#include <sys/types.h>

#include <ApplicationServer/AppserverMessageReader.h>
#include <ApplicationServer/KeyboardManager.h>
#include <ApplicationServer/Protocol.h>
#include <ApplicationServer/ServerBitmap.h>
#include <ApplicationServer/ViewIDAllocator.h>
#include <GUI/GUIEvent.h>
#include <GUI/Style/GUIStyleInfo.h>
#include <Math/Rect.h>
#include <RPC/RPCDispatcher.h>
#include <Signals/SignalTarget.h>
#include <Threads/EventTimer.h>
#include <Threads/Looper.h>
#include <Utils/IntrusiveList.h>


PDEFINE_LOG_CATEGORY(LogCategoryAppServer, "APPSERV", PLogSeverity::INFO_HIGH_VOL);

class CachedSrvBitmap;
class PRenderTarget;
class PServerView;
class PDisplayDriver;
class ServerApplication;
class PFontManager;
class PServerFontInstance;

class ApplicationServer : public PLooper, public SignalTarget
{
public:
    ApplicationServer(Ptr<PDisplayDriver> displayDriver);
    ~ApplicationServer();

    virtual void Idle() override;
    // Recovery must run after the failed operation has unwound. Only a failed reopen propagates.
    void RecoverDisplayDriver();

    static PRect             GetScreenFrame();
    static PIRect            GetScreenIFrame();
    static PSrvBitmap*       GetScreenBitmap() { return ptr_raw_pointer_cast(s_ScreenBitmap); }
    static PDisplayDriver*   GetDisplayDriver();

    Ptr<PServerView> GetTopView();
    
    void InvalidateAllBrushCaches();

    // The font catalog is loaded on first use.
    const std::vector<PFontFaceInfo>&   GetFontFaces();
    Ptr<PServerFontInstance>            GetFont(const PFontDescription& description);

    // Cache identity is the opened file's device/inode.
    Ptr<PSrvBitmap> LoadBitmap(const PString& path);
    // Called by a cached bitmap's final-reference hook; returns true if deleted.
    bool BitmapReleased(CachedSrvBitmap* bitmap) noexcept;

    void ViewDetached(PServerView* view);
    void ServerApplicationDestructed(ServerApplication* application);
    void InvalidatePointerRoutes();

    void    UpdateRegions();
    void    UpdateLowestInvalidView(Ptr<PServerView> view);

    void PushMouseCursor(ServerApplication* owner, PMouseCursorToken token, PMouseCursorID cursorID);
    void PopMouseCursor(ServerApplication* owner, PMouseCursorToken token);
    void RemoveMouseCursorStackEntries(ServerApplication* owner);

    void            RegisterViewWithWindowManager(PServerView& view, PViewDockType dockType);
    void            UnregisterViewFromWindowManager(PServerView& view);
    PServerView*    FindWindow(ServerApplication* manager, PViewID windowID) const;
    void            AcknowledgeWindow(ServerApplication* manager, PViewID windowID);
    bool            NotifyWindowFrameChanged(PViewID managerHandle, const PRect& frame);
    void    AddEventStreamWriteWait(ServerApplication* application);
    void    RemoveEventStreamWriteWait(ServerApplication* application);

    void    RegisterWindowManager(ServerApplication* application);
    void    SlotVirtualKeyboardEvent(const PKeyEvent& keyEvent, const PString& text);
    void    GetKeyboardLayouts(ServerApplication* application, uint32_t requestID, uint32_t firstIndex);
    void    GetKeyboardConfiguration(ServerApplication* application, uint32_t requestID);

    void SetKeyboardConfiguration(
        ServerApplication* application,
        uint32_t requestID,
        const PString& layout,
        const PString& variant,
        const PString& options);

    void    GetGUIStyles(ServerApplication* application, uint32_t requestID, size_t firstIndex);
    void    GetGUIStyleConfiguration(ServerApplication* application, uint32_t requestID);
    void    SetGUIStyleConfiguration(ServerApplication* application, uint32_t requestID, const PString& style, const PString& variant);

    void SetPointerCapture(PPointerID pointerID, ServerApplication* application, Ptr<PServerView> rootView, PPointerCaptureID captureID, PPointerCaptureRequestID requestID, PPointerCaptureMode mode);
    void ReleasePointerCapture(PPointerID pointerID, ServerApplication* application, PPointerCaptureID captureID);

    void            SetKeyboardFocus(Ptr<PServerView> view, bool focus);
    Ptr<PServerView> GetKeyboardFocus() const;
    void            UpdateViewFocusMode(PServerView* view);

    void            PowerLost(bool hasPower);
private:
    PFontManager& GetFontManager();

    void    RegisterApplication(pid_t processID, const PString& name);
    void    AcceptApplications();
    void    AddApplicationStreamWait(ServerApplication* application, int descriptor, ObjectWaitMode mode);
    void    ProcessApplications();
    void    RemoveApplication(ServerApplication* application, bool removeHandler = true);


    bool    TrimBitmapCache(const CachedSrvBitmap* releasingBitmap = nullptr) noexcept;
    void    RemoveCachedBitmap(CachedSrvBitmap* bitmap) noexcept;

    static constexpr size_t INPUT_EVENT_BUFFER_SIZE = 8192;
    static constexpr PMouseButton TOUCH_POINTER_BUTTON = PMouseButton::Left;

    struct InputDevice
    {
        PString Name;
        int     FileDescriptor = -1;
    };

    struct ApplicationStreamWait
    {
        ServerApplication*  Application;
        int                 Descriptor;
        ObjectWaitMode      Mode;
    };

    struct MouseCursorStackEntry
    {
        ServerApplication* Owner = nullptr;
        PMouseCursorToken  Token = PInvalidMouseCursorToken;
        PMouseCursorID     CursorID = ToMouseCursorID(PStandardMouseCursor::Pointer);
    };

    struct PointerCaptureState
    {
        ServerApplication*   Application = nullptr;
        PServerView*          RootView = nullptr;
        PPointerCaptureID    CaptureID = PInvalidPointerCaptureID;
        PPointerCaptureMode  Mode = PPointerCaptureMode::Preemptible;
    };

    struct PointerGestureState
    {
        PEventTimer  LongPressTimer;
        PPoint       StartPosition;
        TimeValNanos StartTime;
        PMouseButton Button = PMouseButton::None;
        bool         TapEligible = false;
        bool         LongPressEligible = false;
    };

    struct PointerRouteState
    {
        PPointerEvent       LastEvent;                       // Last event routed for this pointer.
        PServerView*        DeliveredRootView = nullptr;     // Root whose client currently considers the pointer inside.
        PointerCaptureState Capture;                         // Optional capture override for normal and boundary events.
        PointerGestureState Gesture;
    };

    virtual void WaitForEvents(TimeValNanos deadline) override;

    void OpenInputDevices();
    void ReadRegisteredInputDevices(int inputDevice, const PString& deviceName);
    void ReadInputEvents();
    void ReadInputEvents(int inputDevice, const PString& deviceName);
    void HandleInputDeviceEvent(const PInputEvent& event, const PString& deviceName);
    bool HasInputDevice(PInputClass classID) const;
    void UpdateVirtualKeyboard();
    void QueuePointerEvent(const PPointerEvent& event);
    void QueueMouseEvent(const PMouseEvent& event);
    void QueueTouchEvent(const PTouchEvent& event);
    PPoint UpdateMousePosition(const PMouseEvent& event);
    PPoint ClampMousePosition(const PPoint& position) const;
    void BeginPointerGesture(PointerRouteState& pointerState, const PPointerEvent& event);
    void UpdatePointerGesture(PointerRouteState& pointerState, const PPointerEvent& event);
    bool EndPointerGesture(PointerRouteState& pointerState, const PPointerEvent& event);
    void CancelPointerGesture(PointerRouteState& pointerState);
    void SlotLongPressTimer(PEventTimer* timer);

    static PMouseButton GetTouchPointerButton(const PTouchEvent& touchEvent);
    static PPointerButtonMask GetTouchPointerButtons(const PTouchEvent& touchEvent);
    static PPointerEventType GetPointerEventType(PInputEventID eventID);
    PPointerEvent CreatePointerEvent(const PMouseEvent& mouseEvent, const PPoint& position) const;
    PPointerEvent CreatePointerEvent(const PTouchEvent& touchEvent) const;

    bool ApplyMouseCursor(PMouseCursorID cursorID);
    void UpdateMouseCursor();
    void UpdateMouseCursorVisibility();

    void    DispatchPointerEvents(bool allowDeferral);
    void    HandlePointerEvent(PointerRouteState& pointerState, const PPointerEvent& event);

    void RoutePointerEvent(PointerRouteState& pointerState, const PPointerEvent& event);
    void HandleHoverPointerEvent(PointerRouteState& pointerState, const PPointerEvent& event);
    void HandleNonHoverPointerEvent(PointerRouteState& pointerState, const PPointerEvent& event);
    PointerRouteState& GetPointerRouteState(PPointerID pointerID);
    void NotifyPointerExitedRootView(PointerRouteState& pointerState, const PPointerEvent& event);
    void DeliverPointerEvent(PointerRouteState& pointerState, Ptr<PServerView> rootView, const PPointerEvent& event, PPointerCaptureID captureID);
    void ReevaluatePointerRoute(PointerRouteState& pointerState);
    void RefreshPointerRoutes();
    void BeginImplicitPointerCapture(PointerRouteState& pointerState, Ptr<PServerView> rootView);
    void GrantPointerCapture(PPointerID pointerID, PointerRouteState& pointerState, ServerApplication* application, Ptr<PServerView> rootView, PPointerCaptureRequestID requestID, PPointerCaptureMode mode);
    void RejectPointerCaptureRequest(PPointerID pointerID, PointerRouteState& pointerState, ServerApplication* application, Ptr<PServerView> rootView, PPointerCaptureRequestID requestID);
    PPointerCaptureID AllocatePointerCaptureID();

    void    SendKeyboardConfiguration(ServerApplication* application, uint32_t requestID, PErrorCode error);
    void    SendGUIStyleConfiguration(ServerApplication* application, uint32_t requestID, PErrorCode error);
    void    LoadGUIStyleConfiguration();
    void    SaveGUIStyleConfiguration(const PString& style, const PString& variant);
    void    BroadcastGUIStyleConfiguration();

    static Ptr<PDisplayDriver>   s_DisplayDriver;
    static Ptr<PSrvBitmap>       s_ScreenBitmap;

    std::map<std::pair<dev_t, ino_t>, CachedSrvBitmap*> m_BitmapCache;
    PIntrusiveList<CachedSrvBitmap> m_UnusedBitmaps;
    size_t m_BitmapCacheSizeLimit = 4 * 1024 * 1024;
    size_t m_BitmapCacheSize = 0;

    std::queue<PPointerEvent>   m_PointerEventQueue;
    TimeValNanos                m_NextMouseMoveTime = TimeValNanos::zero;

    alignas(PInputEvent) std::array<uint8_t, INPUT_EVENT_BUFFER_SIZE> m_InputEventBuffer;

    PAppserverMessageReader             m_RegistrationReader;
    PRPCDispatcher                      m_RegistrationDispatcher;
    int                                 m_RegistrationDescriptor    = -1;
    std::vector<Ptr<ServerApplication>> m_Applications;
    std::vector<ApplicationStreamWait>  m_ApplicationStreamWaits;
    ServerApplication*                  m_WindowManager             = nullptr;
    PViewIDAllocator<PServerView>       m_WindowIDs;

    PString m_GUIStyleName = DEFAULT_GUI_STYLE_NAME;
    PString m_GUIStyleVariant = DEFAULT_GUI_STYLE_VARIANT;
    
    PKeyboardManager    m_KeyboardManager;
    Ptr<PFontManager>   m_FontManager;
   
    PIntrusiveList<PRenderTarget>   m_PendingTargets;
    Ptr<PRenderTarget>              m_ScreenTarget;

    std::map<PPointerID, PointerRouteState> m_PointerRouteMap;
    PPointerCaptureID                       m_NextPointerCaptureID          = PFirstPointerCaptureID;
    bool                                    m_PointerRoutesInvalid          = false;
    bool                                    m_IsMouseCursorRequestedVisible = false;
    bool                                    m_HasPower                      = true;
    bool                                    m_TrimmingBitmapCache           = false;
    bool                                    m_RegistrationStreamReadReady   = false;
    PServerView*                            m_KeyboardFocusView             = nullptr;

    std::vector<MouseCursorStackEntry> m_MouseCursorStack;
    PMouseCursorID                     m_CurrentMouseCursorID = PInvalidMouseCursorID;

    PPoint                          m_MousePosition;
    std::vector<InputDevice>        m_InputDevices;
    std::vector<uint8_t>            m_WaitGroupReadyFlags;
    std::map<int32_t, PInputClass>  m_RegisteredInputDevices;

    ApplicationServer(const ApplicationServer&) = delete;
    ApplicationServer& operator=(const ApplicationServer&) = delete;
};
