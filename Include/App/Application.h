// This file is part of PadOS.
//
// Copyright (c) 2017-2021 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////
// Created: 06.11.2017 23:22:03

#pragma once

#include <array>
#include <cassert>
#include <cstddef>
#include <deque>
#include <functional>
#include <map>
#include <set>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

#include <ApplicationServer/AppserverMessageReader.h>
#include <ApplicationServer/Protocol.h>
#include <ApplicationServer/ViewIDAllocator.h>
#include <GUI/Brush.h>
#include <GUI/Font.h>
#include <GUI/Style/GUIStyleInfo.h>
#include <Math/Rect.h>
#include <Ptr/Ptr.h>
#include <RPC/RPCDispatcher.h>
#include <Threads/EventTimer.h>
#include <Threads/Looper.h>
#include <Threads/ObjectWaitGroup.h>

class PBitmap;
class PGUIStyle;
class PPath;
class PView;


class PApplication : public PLooper, public SignalTarget, public PtrTarget
{
public:
    enum class GUIStyleMode : uint8_t
    {
        System,
        Default
    };

    // Default keeps the built-in style as a local override until SetGUIStyle(nullptr).
    PApplication(const PString& name, GUIStyleMode styleMode = GUIStyleMode::System);
    ~PApplication();

    static PApplication* GetDefaultApplication();
    static void SetDefaultApplication(PApplication* application);

    static PApplication* GetCurrentApplication() { return dynamic_cast<PApplication*>(GetCurrentThread()); }

    // Hold the application mutex. A local style overrides subsequent system changes.
    // Pass nullptr to apply the latest system selection and follow future changes.
    // If loading the selection throws, the previous style and override remain in effect.
    // Use SetGUIStyleConfiguration() to change the system selection.
    void SetGUIStyle(Ptr<const PGUIStyle> style);

    const PGUIStyle* GetGUIStyle() const { return ptr_raw_pointer_cast(m_GUIStyle); }

    // Local overrides have no registered name or variant.
    const PString&  GetGUIStyleName() const { return m_ActiveGUIStyle.Name; }
    const PString&  GetGUIStyleVariant() const { return m_ActiveGUIStyle.Variant; }

    virtual void Idle() override;
    static PIRect    GetScreenIFrame();
    static PRect     GetScreenFrame() { return PRect(GetScreenIFrame()); }
    
    // Register a GUI root and attach its subtree. AddHandler() alone only registers a message handler.
    bool AddView(Ptr<PView> view, PViewDockType dockType, size_t index = INVALID_INDEX);
    bool AddChildView(Ptr<PView> parent, Ptr<PView> view, size_t index = INVALID_INDEX);
    bool RemoveView(Ptr<PView> view);
    
    // Use GetServerHandle() for FindView() and GetHandle() for FindHandler().
    Ptr<PView> FindView(PViewID id) const;

    void SetKeyboardFocus(Ptr<PView> view, bool focus, bool notifyServer);
    Ptr<PView> GetKeyboardFocus() const;

    using KeyboardLayoutsCallback = std::function<void(
        PErrorCode error,
        uint32_t firstIndex,
        uint32_t totalCount,
        const std::vector<PKeyboardLayoutInfo>& layouts)>;
    using KeyboardConfigurationCallback = std::function<void(
        PErrorCode error,
        const PString& layout,
        const PString& variant,
        const PString& options)>;

    // Hold the application mutex when calling these methods.
    // Callbacks are called once on the application looper thread.
    // Pending callbacks are discarded on application destruction.
    // Returning false leaves no pending callback. Empty callbacks are rejected with EINVAL.
    // Layout requests return one page; continue at firstIndex + layouts.size().
    // A successful SetKeyboardConfiguration reply means the new selection was saved and activated.
    bool RequestKeyboardLayouts(KeyboardLayoutsCallback callback, uint32_t firstIndex = 0);
    bool RequestKeyboardConfiguration(KeyboardConfigurationCallback callback);
    bool SetKeyboardConfiguration(
        KeyboardConfigurationCallback callback,
        const PString& layout,
        const PString& variant = PString(),
        const PString& options = PString());

    using GUIStylesCallback = std::function<void(PErrorCode error, size_t firstIndex, size_t totalCount, const std::vector<PGUIStyleInfo>& styles)>;
    using GUIStyleConfigurationCallback = std::function<void(PErrorCode error, const PString& style, const PString& variant)>;

    // Hold the application mutex. Replies run once on its looper; destruction discards pending callbacks.
    // Synchronous failures throw and leave no pending callback; server errors are delivered through the callback.
    // Empty callbacks and oversized configuration requests throw with PErrorCode::INVAL.
    // Catalog requests return one page; continue at firstIndex + styles.size().
    // A successful configuration reply confirms saving and broadcasting, not completion in every application.
    // SignalGUIStyleChanged reports the result of applying the selection in this application.
    void RequestGUIStyles(GUIStylesCallback callback, size_t firstIndex = 0);
    void RequestGUIStyleConfiguration(GUIStyleConfigurationCallback callback);
    void SetGUIStyleConfiguration(GUIStyleConfigurationCallback callback, const PString& style, const PString& variant);

    // Load through the server's shared cache. Hold this application's mutex.
    // The returned bitmap owns an application-local handle. Failures throw.
    Ptr<const PBitmap> LoadBitmap(const PPath& path);

    bool CreateBitmap(
        int width,
        int height,
        PEColorSpace colorSpace,
        uint32_t flags,
        handle_id& outHandle,
        uint8_t*& inOutFramebuffer,
        size_t& inOutBytesPerRow,
        Ptr<PView>& outRootView);
    void DeleteBitmap(handle_id bitmapHandle);

    // Return a brush snapshot while holding this application's mutex.
    // Palette changes affect subsequent lookups; existing assignments retain their colors.
    PBrush GetStandardBrush(PStandardColorID color);
    PBrush GetStandardBrush(PNamedColors color);

    // Image IDs are allocated locally and definitions use the ordered drawing queue.
    PImageID DefineImage(const PImageDescription& description, handle_id bitmapHandle);
    void DeleteImage(PImageID imageID);

    // Hold the application mutex. Each preset is created on first use and shared by this application's views.
    Ptr<const PFont> GetStandardFont(PFontID font);

    // Hold the application mutex while reading the server's font catalog.
    std::vector<PFontFamilyInfo> GetFontFamilies();

    // Font handles belong to this application. Hold its mutex while calling these methods.
    handle_id CreateFont(const PFontDescription& description, PFontHeight& outHeight);
    void DeleteFont(handle_id fontHandle);
    PFontTextMetrics MeasureFont(handle_id fontHandle, std::string_view text, float width, bool includeLast);

    PMouseCursorToken PushMouseCursor(PStandardMouseCursor cursor);
    void PopMouseCursor(PMouseCursorToken token);

    template<typename TDefinition, typename... TArgTypes>
    void Post(TArgTypes&&... args)
    {
        const auto allocator = [this](size_t size) { return AllocMessageBuffer(TDefinition::HandlerID, size); };

        PRPCInvoker<TDefinition::IsConst, typename TDefinition::Signature, decltype(allocator), PRPCNoTransmission> invoker({}, allocator);
        invoker(std::forward<TArgTypes>(args)...);
        m_FlushPending = true;
    }

    template<typename TDefinition, typename... TArgTypes>
    void SendImmediate(TArgTypes&&... args)
    {
        assert(!IsRunning() || GetMutex().IsLocked());
        const size_t    argumentSize    = PAppserverInvoker<TDefinition>::GetSize(args...);
        const size_t    messageSize     = sizeof(AppserverMessage) + argumentSize;
        if (messageSize > PAPPSERVER_MSG_BUFFER_SIZE) {
            PERROR_THROW_CODE(PErrorCode::OVERFLOW);
        }
        alignas(std::max_align_t) uint8_t   buffer[messageSize];
        AppserverMessage&                   message = *reinterpret_cast<AppserverMessage*>(buffer);
        message = {uint32_t(messageSize), TDefinition::HandlerID};
        PAppserverInvoker<TDefinition> invoker;
        invoker(&message + 1, argumentSize, std::forward<TArgTypes>(args)...);

        WriteServerMessage(std::span<const uint8_t>(buffer, sizeof(buffer)));
        m_FlushPending = true;
    }
     
    // Adding children defers layout. Hold the application mutex and call this
    // before reading frames that must reflect pending layout changes.
    // Flush() and Sync() submit server commands without running layout.
    void LayoutViews();

    void Flush();
    void Sync();

    // Modifier snapshot for the most recently dispatched keyboard or pointer event.
    uint32_t GetQualifiers() const { return m_KeyQualifiers; }

    // Reports server broadcasts on the application looper while following the system.
    // Direct SetGUIStyle() calls notify views without emitting this signal.
    // On failure the previous style remains installed; style and variant identify the failed selection.
    Signal<void(PErrorCode error, const PString& style, const PString& variant)> SignalGUIStyleChanged;

protected:
    virtual void WaitForEvents(TimeValNanos deadline) override;

    void    RegisterWindowManager();
    void    AttachWindowProxy(Ptr<PView> parent, Ptr<PView> proxy, PViewID windowID);

    template<typename TDefinition, typename TOwner, typename TCallback>
    void RegisterServerHandler(TOwner* owner, TCallback callback)
    {
        m_EventDispatcher.AddHandler<TDefinition>(owner, callback);
    }

private:
    friend class PView;
 
    struct PointerCaptureState
    {
        PView*               View = nullptr;       // Local capture target, including a pending request.
        PView*               RootView = nullptr;   // Server-confirmed root. Null while a request is pending.
        PPointerCaptureID    CaptureID = PInvalidPointerCaptureID;
        PPointerCaptureRequestID RequestID = PInvalidPointerCaptureRequestID;
        PPointerCaptureMode  Mode = PPointerCaptureMode::Preemptible;
    };

    struct PointerPath : PtrTarget
    {
        explicit PointerPath(PView& target);

        bool MatchesHierarchy() const;

        const std::vector<Ptr<PView>> Views;
    };

    struct PointerState
    {
        PPointerEvent           LastEvent;                  // Last physical input for this pointer.
        Ptr<PView>              DeliveryRootView;           // Client root view selected by the application server.
        Ptr<const PointerPath>  EffectivePath;              // Capture override or hit-test target through its ancestors.
        PointerCaptureState     Capture;                    // Optional target override.
    };

    struct PendingPointerEvent
    {
        PViewID             ViewHandle;
        PPointerEvent       Event;
        PPointerCaptureID   CaptureID;
    };
    
    struct GUIStyleSelection
    {
        PString Name;
        PString Variant;

        bool operator==(const GUIStyleSelection& rhs) const = default;
    };

    struct LayoutOrder
    {
        bool operator()(const Ptr<PView>& lhs, const Ptr<PView>& rhs) const noexcept;
    };

    using LayoutQueue = std::set<Ptr<PView>, LayoutOrder>;

    struct LayoutBatch
    {
        LayoutQueue             Pending;
        std::set<Ptr<PView>>    Updated;

        int     CurrentLevel    = 0;
        size_t  Pass            = 0;
    };

    void NotifyGUIStyleChanged(Ptr<PView> view);
    void AdvanceGUIStyleNotificationCursors(const Ptr<PView>& view);
    void DetachView(Ptr<PView> view, bool detachChildren, bool failed = false);
    void RemoveViewFromPointerState(Ptr<PView> view);
    
    GUIStyleSelection   ConnectToServer();
    void                PublishRegistration(pid_t processID);

    void*   AllocMessageBuffer(int32_t messageID, size_t size);
    void    WriteServerMessage(std::span<const uint8_t> message = {});
    void    ReceiveReply(int32_t expectedCode, void* reply = nullptr);
    void    HandleRegistrationReply(handler_id serverHandle, const PString& style, const PString& variant);
    void    HandleFontFamiliesReply(MsgGetFontFamiliesReply& reply);
    void    HandleEmptyReply() {}

    template<typename TReply>
    void HandleReply(const TReply& reply)
    {
        assert(m_ReplyDestination != nullptr);
        *static_cast<TReply*>(m_ReplyDestination) = reply;
    }

    void    CloseServerConnection();
    void    RemoveServerFIFOs();

    PFontTextMetrics MeasureFontChunk(handle_id fontHandle, std::string_view text, float width, bool includeLast, uint32_t& previousGlyph);

    void CreateServerView(Ptr<PView> view, PViewID parentHandle, PViewDockType dockType, size_t index);
    void HandleViewCreationFailed(PViewID id, PErrorCode error);
    void HandleViewIDBarrierReached();
    void RegisterViewForLayout(Ptr<PView> view, bool recursive = false);
    void InvalidatePointerPaths();

    PointerState& GetPointerState(PPointerID pointerID);
    void      EraseInactivePointerState(PPointerID pointerID);
    void      SetLocalPointerCapture(PPointerID pointerID, PointerState& pointerState, Ptr<PView> view, Ptr<PView> rootView, PPointerCaptureID captureID, PPointerCaptureRequestID requestID, PPointerCaptureMode mode);
    void      ClearLocalPointerCapture(PPointerID pointerID, PointerState& pointerState, PPointerCaptureLostReason reason);
    void      RefreshPointerPathAfterCaptureChange(PointerState& pointerState);
    void      BeginPointerCaptureRequest(PPointerID pointerID, PointerState& pointerState, Ptr<PView> view, Ptr<PView> rootView, PPointerCaptureMode mode);
    void      UpdateConfirmedPointerCapture(PPointerID pointerID, PointerState& pointerState, Ptr<PView> view, Ptr<PView> rootView, PPointerCaptureMode mode);
    bool      SetPointerCapture(PPointerID pointerID, Ptr<PView> view, PPointerCaptureMode mode);
    void      ReleasePointerCapture(PPointerID pointerID, Ptr<PView> view, PPointerCaptureLostReason reason);
    PPointerCaptureRequestID AllocatePointerCaptureRequestID();
    void      HandlePaint(PViewID viewHandle, const PRect& updateRect);
    void      HandleViewFrameChanged(PViewID viewHandle, const PRect& frame);
    void      HandleViewScreenPositionChanged(PViewID viewHandle, const PPoint& screenPosition);
    void      HandleViewFocusChanged(PViewID viewHandle, bool hasFocus);
    void      HandleKeyboardEvent(PViewID viewHandle, const PKeyEvent& keyEvent, const PString& text);
    
    uint32_t AllocateKeyboardRequestID();
    
    void HandleKeyboardLayouts(uint32_t     requestID,
                               PErrorCode   error,
                               uint32_t     firstIndex,
                               uint32_t     totalCount,
                               const std::vector<PKeyboardLayoutInfo>& layouts);

    void HandleKeyboardConfiguration(uint32_t       requestID,
                                     PErrorCode     error,
                                     const PString& layout,
                                     const PString& variant,
                                     const PString& options);

    uint32_t AllocateGUIStyleRequestID();
    void HandleGetGUIStylesReply(uint32_t requestID, PErrorCode error, size_t firstIndex, size_t totalCount, const std::vector<PGUIStyleInfo>& styles);
    void HandleGUIStyleConfiguration(uint32_t requestID, PErrorCode error, const PString& style, const PString& variant);
    void HandleGUIStyleChanged(const PString& style, const PString& variant);

    void      HandlePointerEvent(PViewID viewHandle, const PPointerEvent& pointerEvent, PPointerCaptureID captureID);
    void      DispatchPendingPointerEvents();
    void      DispatchPointerEvent(PViewID viewHandle, const PPointerEvent& pointerEvent, PPointerCaptureID captureID);
    void      HandlePointerCaptureRequestReply(
        PPointerID pointerID,
        PPointerCaptureRequestID requestID,
        PViewID rootViewHandle,
        PPointerCaptureID captureID,
        const PPointerEvent& pointerEvent);
    void      HandlePointerCaptureLost(PPointerID pointerID, PPointerCaptureID captureID, PPointerCaptureLostReason reason);
    void      HandlePointerRootViewUpdate(PViewID rootViewHandle, const PPointerEvent& pointerEvent, PPointerRootViewUpdateType updateType);
    Ptr<PView> GetPointerCaptureView(PPointerID pointerID) const;
    bool      HasConfirmedPointerCapture(PPointerID pointerID) const;

    Ptr<const PointerPath> UpdateEffectivePointerPath(Ptr<PView> deliveryRootView, const PPointerEvent& pointerEvent);

    void    ClearEffectivePointerPath(PPointerID pointerID, const PPointerEvent& pointerEvent);
    void    RefreshPointerPaths();

    static constexpr std::array<const char*, 3> FIFO_NAMES = {
        PAppserverTransport::REQUEST_FIFO_NAME,
        PAppserverTransport::REPLY_FIFO_NAME,
        PAppserverTransport::EVENT_FIFO_NAME
    };

    static PApplication* s_DefaultApplication;
    // Outlive members that may release published images during destruction.
    std::set<PImageID> m_AllocatedImageIDs;

    // Registered names are nonempty. An empty active name identifies a local override.
    Ptr<const PGUIStyle>    m_GUIStyle;
    GUIStyleSelection       m_ActiveGUIStyle;
    GUIStyleSelection       m_SystemGUIStyle;

    std::array<PBrush, std::to_underlying(PStandardColorID::Count)> m_StandardBrushes;
    std::map<PNamedColors, PBrush> m_NamedBrushes;

    std::array<Ptr<const PFont>, std::to_underlying(PFontID::e_FontCount)> m_StandardFonts;

    PObjectWaitGroup        m_ReplyWaitGroup{"appserver_reply"};
    PAppserverMessageReader m_ReplyReader;
    PAppserverMessageReader m_EventReader;
    PRPCDispatcher          m_ReplyDispatcher;
    PRPCDispatcher          m_EventDispatcher;
    PString                 m_FIFODirectoryPath;
    size_t                  m_CreatedFIFOCount  = 0;
    int                     m_FIFODirectory     = -1;
    int                     m_RequestDescriptor = -1;
    int                     m_ReplyDescriptor   = -1;
    int                     m_EventDescriptor   = -1;
    void*                   m_ReplyDestination  = nullptr;

    handler_id m_ServerHandle = -1;
    PMouseCursorToken m_NextMouseCursorToken = PInvalidMouseCursorToken + 1;
    PPointerCaptureRequestID m_NextPointerCaptureRequestID = PFirstPointerCaptureRequestID;

    alignas(std::max_align_t) uint8_t m_SendBuffer[PAPPSERVER_MSG_BUFFER_SIZE];

    size_t      m_UsedSendBufferSize    = 0;
    uint32_t    m_KeyQualifiers         = 0;
    uint32_t    m_NextKeyboardRequestID = 0;
    uint32_t    m_NextGUIStyleRequestID = 0;
    PImageID    m_NextImageID           = INVALID_IMAGE_ID + 1;

    std::map<uint32_t, KeyboardLayoutsCallback> m_KeyboardLayoutsCallbacks;
    std::map<uint32_t, KeyboardConfigurationCallback> m_KeyboardConfigurationCallbacks;
    std::map<uint32_t, GUIStylesCallback> m_GUIStylesCallbacks;
    std::map<uint32_t, GUIStyleConfigurationCallback> m_GUIStyleConfigurationCallbacks;

    std::map<PPointerID, PointerState> m_PointerStateMap;
    std::deque<PendingPointerEvent> m_PendingPointerEvents;
    PView*                   m_KeyboardFocusView = nullptr;
    bool                     m_PointerPathsInvalid = false;

    bool    m_EventWaitRegistered   = false;
    bool    m_ServerEventsReady     = false;
    // A logical batch can remain open after its buffered bytes have been sent.
    bool    m_FlushPending          = false;

    PViewIDAllocator<PView> m_ViewIDs;

    std::vector<Ptr<PView>> m_RootViews;
    std::vector<Ptr<PView>> m_GUIStyleNotificationStack;

    LayoutQueue     m_ViewsNeedingLayout;
    LayoutBatch*    m_ActiveLayout = nullptr;


    PApplication(const PApplication &) = delete;
    PApplication& operator=(const PApplication &) = delete;
};
