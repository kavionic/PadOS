// This file is part of PadOS.
//
// Copyright (c) 2017-2025 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////
// Created: 06.11.2017 23:22:03

#include <System/Platform.h>

#include <algorithm>
#include <optional>
#include <string.h>

#include <App/Application.h>
#include <GUI/Styles/DefaultGUIStyle.h>
#include <GUI/Style/GUIStyleFactory.h>
#include <GUI/View.h>
#include <GUI/Bitmap.h>
#include <ApplicationServer/ApplicationServer.h>
#include <ApplicationServer/DisplayDriver.h>
#include <Storage/Path.h>
#include <System/ExceptionHandling.h>
#include <Utils/UTF8Utils.h>


PApplication* PApplication::s_DefaultApplication = nullptr;

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PApplication* PApplication::GetDefaultApplication()
{
    return s_DefaultApplication;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PApplication::SetDefaultApplication(PApplication* application)
{
    s_DefaultApplication = application;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PApplication::PApplication(const PString& name) : PLooper(name, 1000, PAPPSERVER_MSG_BUFFER_SIZE), m_ReplyPort("app_reply", 1000)
{
    m_GUIStyle = ptr_new<PDefaultGUIStyle>(this);

    RegisterRemoteSignal(&m_RSPaintView, &PApplication::HandlePaint);
    RegisterRemoteSignal(&m_RSViewFrameChanged, &PApplication::HandleViewFrameChanged);
    RegisterRemoteSignal(&m_RSViewScreenPositionChanged, &PApplication::HandleViewScreenPositionChanged);
    RegisterRemoteSignal(&m_RSViewFocusChanged, &PApplication::HandleViewFocusChanged);
    RegisterRemoteSignal(&m_RSHandleKeyboardEvent, &PApplication::HandleKeyboardEvent);
    RegisterRemoteSignal(&m_RSKeyboardLayoutsReply, &PApplication::HandleKeyboardLayouts);
    RegisterRemoteSignal(&m_RSKeyboardConfigurationReply, &PApplication::HandleKeyboardConfiguration);
    RegisterRemoteSignal(&m_RSGetGUIStylesReply, &PApplication::HandleGetGUIStylesReply);
    RegisterRemoteSignal(&m_RSGUIStyleConfigurationReply, &PApplication::HandleGUIStyleConfiguration);
    RegisterRemoteSignal(&m_RSGUIStyleChanged, &PApplication::HandleGUIStyleChanged);
    RegisterRemoteSignal(&m_RSHandlePointerEvent, &PApplication::HandlePointerEvent);
    RegisterRemoteSignal(&m_RSHandlePointerCaptureRequestReply, &PApplication::HandlePointerCaptureRequestReply);
    RegisterRemoteSignal(&m_RSHandlePointerCaptureLost, &PApplication::HandlePointerCaptureLost);
    RegisterRemoteSignal(&m_RSUpdatePointerRootView, &PApplication::HandlePointerRootViewUpdate);

    PString initialStyle;
    PString initialVariant;
    ASRegisterApplicationReply::Receiver registrationReply;
    registrationReply.Connect(this, [this, &initialStyle, &initialVariant](handler_id serverHandle, const PString& style, const PString& variant)
    {
        m_ServerHandle = serverHandle;
        initialStyle = style;
        initialVariant = variant;
    });

    if (!p_post_to_remotesignal<ASRegisterApplication>(
        p_get_appserver_port(),
        INVALID_HANDLE,
        TimeValNanos::infinit,
        m_ReplyPort.GetHandle(),
        GetPortID(),
        GetName())) {
        PERROR_THROW_CODE(PErrorCode(get_last_error()));
    }

    for (;;)
    {
        int32_t code;
        const ssize_t length = m_ReplyPort.ReceiveMessage(nullptr, &code, m_SendBuffer, sizeof(m_SendBuffer));
        if (length >= 0)
        {
            if (code == ASRegisterApplicationReply::GetID())
            {
                registrationReply.Dispatch(m_SendBuffer, size_t(length));
                if (m_ServerHandle != INVALID_HANDLE) {
                    break;
                }
            }
            p_system_log<PLogSeverity::ERROR>(LogCategoryGUITK, "Invalid application registration reply: {}", code);
            PERROR_THROW_CODE(PErrorCode::INVAL);
        }
        else if (get_last_error() != EINTR)
        {
            PERROR_THROW_CODE(PErrorCode(get_last_error()));
        }
    }
    HandleGUIStyleChanged(initialStyle, initialVariant);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PApplication::~PApplication()
{
    std::optional<MutexObjGuard> mutexGuard;
    if (IsRunning() && !GetMutex().IsLocked()) {
        mutexGuard.emplace(GetMutex());
    }
    // Release queued views while they can still use the application.
    while (!m_ViewsNeedingLayout.empty())
    {
        auto pendingView = m_ViewsNeedingLayout.extract(m_ViewsNeedingLayout.begin());
        pendingView.value()->m_IsLayoutPending = false;
    }
    m_GUIStyle = nullptr;
    m_StandardBrushes.fill(PBrush::zero);
    m_NamedBrushes.clear();
    Flush();
    if (m_ServerHandle != INVALID_HANDLE)
    {
        if (!p_post_to_remotesignal<ASUnregisterApplication>(p_get_appserver_port(), INVALID_HANDLE, TimeValNanos::infinit, m_ServerHandle))
        {
            p_system_log<PLogSeverity::ERROR>(
                LogCategoryGUITK,
                "Application::~Application() failed to unregister application: {}",
                strerror(get_last_error()));
        }
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PApplication::SetGUIStyle(Ptr<const PGUIStyle> style)
{
    assert(!IsRunning() || GetMutex().IsLocked());
    if (style == nullptr) {
        style = ptr_new<PDefaultGUIStyle>(this);
    }
    if (m_GUIStyle != style)
    {
        // Snapshot weak references so callbacks can modify the root view list or destroy views during notification.
        const std::vector<WeakPtr<PView>> rootViews(m_RootViews.begin(), m_RootViews.end());

        const Ptr<const PGUIStyle> previousStyle = std::move(m_GUIStyle);
        m_GUIStyle = std::move(style);
        m_GUIStyleName.clear();
        m_GUIStyleVariant.clear();

        for (const WeakPtr<PView>& root : rootViews)
        {
            const Ptr<PView> view = root.Lock();
            if (view != nullptr) {
                NotifyGUIStyleChanged(view);
            }
        }
        InvalidatePointerPaths();
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PApplication::Idle()
{
    DispatchPendingPointerEvents();
    LayoutViews();
    RefreshPointerPaths();
    Flush();
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

bool PApplication::HandleMessage(handler_id targetHandler, int32_t code, const void* data, size_t length)
{
    if (targetHandler != INVALID_HANDLE
        || (code != ASPaintView::GetID() && code != ASHandlePointerEvent::GetID()))
    {
        DispatchPendingPointerEvents();
    }
    return false;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PIRect PApplication::GetScreenIFrame()
{
    return ApplicationServer::GetScreenIFrame();
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

bool PApplication::AddView(Ptr<PView> view, PViewDockType dockType, size_t index)
{
    assert(!IsRunning() || GetMutex().IsLocked());

    if (dockType == PViewDockType::ChildView) {
        p_system_log<PLogSeverity::ERROR>(LogCategoryGUITK, "Application::AddView() attempt to add top-level view as 'ViewDockType::ChildView'");
        return false;
    }
    m_RootViews.push_back(view);
    PScopeFail removeRootOnFailure([this, &view]() { std::erase(m_RootViews, view); });
    view->HandlePreAttachToScreen(this);

    Ptr<PView>   parent       = view->GetParent();
    handler_id  parentHandle = view->GetParentServerHandle();

    CreateServerView(view, parentHandle, dockType, index);

    for (Ptr<PView> child : view->m_ChildrenList) {
        AddChildView(view, ptr_static_cast<PView>(child));
    }
    view->HandleAttachedToScreen(this);
    LayoutViews();
    return true;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

bool PApplication::AddChildView(Ptr<PView> parent, Ptr<PView> view, size_t index)
{
    assert(!IsRunning() || GetMutex().IsLocked());

    handler_id parentHandle = view->GetParentServerHandle();

    if (view->HasFlags(PViewFlag::WillDraw)) {
        CreateServerView(view, parentHandle, PViewDockType::ChildView, index);
    }
    for (Ptr<PView> child : view->m_ChildrenList) {
        AddChildView(view, ptr_static_cast<PView>(child));
    }
    return true;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

bool PApplication::RemoveView(Ptr<PView> view)
{
    assert(!IsRunning() || GetMutex().IsLocked());

    AdvanceGUIStyleNotificationCursors(view);
    std::erase(m_RootViews, view);
    const PGUIStyle* previousStyle = view->GetStyle();
    InvalidatePointerPaths();

    const handle_id serverHandle = view->m_ServerHandle;
    DetachView(view, serverHandle != INVALID_HANDLE);
    if (serverHandle != INVALID_HANDLE && !view->HasFlags(PViewFlag::Eavesdropper)) {
        Post<ASDeleteView>(serverHandle);
    }
    view->HandleDetachedFromScreen();
    if (view->GetLooper() != nullptr) {
        RemoveHandler(view);
    }
    for (Ptr<PView> child : *view) {
        RemoveView(child);
    }
    view->ClearFlags(PViewFlag::IsAttachedToScreen);
    if (view->GetStyle() != previousStyle) {
        view->OnStyleChanged();
    }
    return true;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

Ptr<PView> PApplication::FindView(handler_id handle)
{
    assert(!IsRunning() || GetMutex().IsLocked());

    return ptr_static_cast<PView>(FindHandler(handle));
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PApplication::SetKeyboardFocus(Ptr<PView> view, bool focus, bool notifyServer)
{
    assert(!IsRunning() || GetMutex().IsLocked());

    if (!focus && view != m_KeyboardFocusView) {
        return;
    }

    PView* newFocus = (focus) ? ptr_raw_pointer_cast(view) : nullptr;
    PView* oldFocus = m_KeyboardFocusView;
    if (newFocus != oldFocus)
    {
        m_KeyboardFocusView = newFocus;

        if (oldFocus != nullptr) {
            oldFocus->OnKeyboardFocusChanged(false);
        }
        if (newFocus != nullptr) {
            newFocus->OnKeyboardFocusChanged(true);
        }

        if (notifyServer) {
            Post<ASSetKeyboardFocus>(view->m_ServerHandle, focus);
        }
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

Ptr<PView> PApplication::GetKeyboardFocus() const
{
    assert(!IsRunning() || GetMutex().IsLocked());

    return ptr_tmp_cast(m_KeyboardFocusView);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

bool PApplication::RequestKeyboardLayouts(KeyboardLayoutsCallback callback, uint32_t firstIndex)
{
    assert(!IsRunning() || GetMutex().IsLocked());
    if (!callback)
    {
        set_last_error(EINVAL);
        return false;
    }
    const uint32_t requestID = AllocateKeyboardRequestID();
    m_KeyboardLayoutsCallbacks.emplace(requestID, std::move(callback));
    PScopeExit rollback([this, requestID]() { m_KeyboardLayoutsCallbacks.erase(requestID); });
    if (!p_post_to_remotesignal<ASGetKeyboardLayouts>(
        p_get_appserver_port(),
        INVALID_HANDLE,
        TimeValNanos::zero,
        GetPortID(),
        requestID,
        firstIndex)) {
        return false;
    }
    rollback.release();
    return true;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

bool PApplication::RequestKeyboardConfiguration(KeyboardConfigurationCallback callback)
{
    assert(!IsRunning() || GetMutex().IsLocked());
    if (!callback)
    {
        set_last_error(EINVAL);
        return false;
    }
    const uint32_t requestID = AllocateKeyboardRequestID();
    m_KeyboardConfigurationCallbacks.emplace(requestID, std::move(callback));
    PScopeExit rollback([this, requestID]() { m_KeyboardConfigurationCallbacks.erase(requestID); });
    if (!p_post_to_remotesignal<ASGetKeyboardConfiguration>(
        p_get_appserver_port(),
        INVALID_HANDLE,
        TimeValNanos::zero,
        GetPortID(),
        requestID)) {
        return false;
    }
    rollback.release();
    return true;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

bool PApplication::SetKeyboardConfiguration(
    KeyboardConfigurationCallback callback,
    const PString& layout,
    const PString& variant,
    const PString& options)
{
    assert(!IsRunning() || GetMutex().IsLocked());
    if (!callback)
    {
        set_last_error(EINVAL);
        return false;
    }
    const uint32_t requestID = AllocateKeyboardRequestID();
    if (ASSetKeyboardConfiguration::Sender::Serializer::GetSize(GetPortID(), requestID, layout, variant, options) > PAPPSERVER_MSG_BUFFER_SIZE)
    {
        set_last_error(EINVAL);
        return false;
    }
    m_KeyboardConfigurationCallbacks.emplace(requestID, std::move(callback));
    PScopeExit rollback([this, requestID]() { m_KeyboardConfigurationCallbacks.erase(requestID); });
    if (!p_post_to_remotesignal<ASSetKeyboardConfiguration>(
        p_get_appserver_port(),
        INVALID_HANDLE,
        TimeValNanos::zero,
        GetPortID(),
        requestID,
        layout,
        variant,
        options)) {
        return false;
    }
    rollback.release();
    return true;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PApplication::RequestGUIStyles(GUIStylesCallback callback, size_t firstIndex)
{
    assert(!IsRunning() || GetMutex().IsLocked());
    if (!callback) {
        PERROR_THROW_CODE(PErrorCode::INVAL);
    }
    const uint32_t requestID = AllocateGUIStyleRequestID();
    m_GUIStylesCallbacks.emplace(requestID, std::move(callback));
    PScopeFail rollback([this, requestID]() { m_GUIStylesCallbacks.erase(requestID); });
    if (!p_post_to_remotesignal<ASGetGUIStyles>(p_get_appserver_port(), INVALID_HANDLE, TimeValNanos::zero, GetPortID(), requestID, firstIndex)) {
        PERROR_THROW_CODE(PErrorCode(get_last_error()));
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PApplication::RequestGUIStyleConfiguration(GUIStyleConfigurationCallback callback)
{
    assert(!IsRunning() || GetMutex().IsLocked());
    if (!callback) {
        PERROR_THROW_CODE(PErrorCode::INVAL);
    }
    const uint32_t requestID = AllocateGUIStyleRequestID();
    m_GUIStyleConfigurationCallbacks.emplace(requestID, std::move(callback));
    PScopeFail rollback([this, requestID]() { m_GUIStyleConfigurationCallbacks.erase(requestID); });
    if (!p_post_to_remotesignal<ASGetGUIStyleConfiguration>(p_get_appserver_port(), INVALID_HANDLE, TimeValNanos::zero, GetPortID(), requestID)) {
        PERROR_THROW_CODE(PErrorCode(get_last_error()));
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PApplication::SetGUIStyleConfiguration(GUIStyleConfigurationCallback callback, const PString& style, const PString& variant)
{
    assert(!IsRunning() || GetMutex().IsLocked());
    if (!callback || ASSetGUIStyleConfiguration::Sender::Serializer::GetSize(GetPortID(), uint32_t(0), style, variant) > PAPPSERVER_MSG_BUFFER_SIZE) {
        PERROR_THROW_CODE(PErrorCode::INVAL);
    }
    const uint32_t requestID = AllocateGUIStyleRequestID();
    m_GUIStyleConfigurationCallbacks.emplace(requestID, std::move(callback));
    PScopeFail rollback([this, requestID]() { m_GUIStyleConfigurationCallbacks.erase(requestID); });
    if (!p_post_to_remotesignal<ASSetGUIStyleConfiguration>(
        p_get_appserver_port(),
        INVALID_HANDLE,
        TimeValNanos::zero,
        GetPortID(),
        requestID,
        style,
        variant)) {
        PERROR_THROW_CODE(PErrorCode(get_last_error()));
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

Ptr<const PBitmap> PApplication::LoadBitmap(const PPath& path)
{
    assert(!IsRunning() || GetMutex().IsLocked());
    if (m_ServerHandle == INVALID_HANDLE) {
        PERROR_THROW_CODE(PErrorCode::NOENT);
    }
    if (ASLoadBitmap::Sender::Serializer::GetSize(m_ReplyPort.GetHandle(), path.GetPath()) > PAPPSERVER_MSG_BUFFER_SIZE) {
        PERROR_THROW_CODE(PErrorCode::OVERFLOW);
    }
    Flush();
    if (!p_post_to_remotesignal<ASLoadBitmap>(p_get_appserver_port(), m_ServerHandle, TimeValNanos::infinit, m_ReplyPort.GetHandle(), path.GetPath())) {
        PERROR_THROW_CODE(PErrorCode(get_last_error()));
    }
    MsgLoadBitmapReply reply;
    ReceiveReply(PAppserverProtocol::LOAD_BITMAP_REPLY, &reply, sizeof(reply));
    PERROR_ERRORCODE_THROW_ON_FAIL(reply.Error);
    PScopeFail releaseHandle([this, &reply] { DeleteBitmap(reply.BitmapHandle); });
    return ptr_new<PBitmap>(reply.BitmapHandle, reply.Bounds, reply.ColorSpace, reply.Framebuffer, reply.BytesPerRow, this);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

bool PApplication::CreateBitmap(int width, int height, PEColorSpace colorSpace, uint32_t flags, handle_id& outHandle, uint8_t*& inOutFramebuffer, size_t& inOutBytesPerRow)
{
    assert(!IsRunning() || GetMutex().IsLocked());

    Post<ASCreateBitmap>(m_ReplyPort.GetHandle(), width, height, colorSpace, (flags & PBitmap::CUSTOM_FRAMEBUFFER) ? inOutFramebuffer : nullptr, (flags & PBitmap::CUSTOM_FRAMEBUFFER) ? inOutBytesPerRow : 0, flags);
    Flush();

    for (;;)
    {
        MsgCreateBitmapReply reply;
        int32_t              code;
        if (m_ReplyPort.ReceiveMessage(nullptr, &code, &reply, sizeof(reply)))
        {
            if (code == PAppserverProtocol::CREATE_BITMAP_REPLY)
            {
                if (reply.m_BitmapHandle == INVALID_HANDLE) {
                    return false;
                }
                outHandle         = reply.m_BitmapHandle;
                inOutFramebuffer  = reply.m_Framebuffer;
                inOutBytesPerRow  = reply.m_BytesPerRow;
                return true;
            }
            else
            {
                p_system_log<PLogSeverity::ERROR>(LogCategoryGUITK, "Application::CreateBitmap() received invalid reply: {}", code);
            }
        }
        else if (get_last_error() != EINTR)
        {
            p_system_log<PLogSeverity::ERROR>(LogCategoryGUITK, "Application::CreateBitmap() receive failed: {}", strerror(get_last_error()));
            return false;
        }
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PApplication::DeleteBitmap(handle_id bitmapHandle)
{
    assert(!IsRunning() || GetMutex().IsLocked());

    Post<ASDeleteBitmap>(bitmapHandle);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PBrush PApplication::GetStandardBrush(PStandardColorID color)
{
    assert(!IsRunning() || GetMutex().IsLocked());
    const size_t index = size_t(std::to_underlying(color));
    if (index >= m_StandardBrushes.size()) {
        PERROR_THROW_CODE(PErrorCode::INVAL);
    }
    PBrush& brush = m_StandardBrushes[index];
    const PColor value = pget_standard_color(color);
    if (!brush.IsValid()) {
        brush = PBrush(value, this);
    } else {
        brush.SetColor(value);
    }
    return brush;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PBrush PApplication::GetStandardBrush(PNamedColors color)
{
    assert(!IsRunning() || GetMutex().IsLocked());
    PBrush& brush = m_NamedBrushes[color];
    if (!brush.IsValid()) {
        brush = PBrush(PColor(color), this);
    }
    return brush;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PImageID PApplication::DefineImage(const PImageDescription& description, handle_id bitmapHandle)
{
    assert(!IsRunning() || GetMutex().IsLocked());
    if (m_ServerHandle == INVALID_HANDLE) {
        PERROR_THROW_CODE(PErrorCode::NOENT);
    }
    const PImageID firstImageID = m_NextImageID;
    do
    {
        const PImageID imageID = m_NextImageID++;
        if (m_NextImageID == INVALID_IMAGE_ID) {
            ++m_NextImageID;
        }
        if (m_AllocatedImageIDs.insert(imageID).second)
        {
            PScopeFail rollback([this, imageID] { m_AllocatedImageIDs.erase(imageID); });
            Post<ASDefineImage>(imageID, bitmapHandle, description);
            return imageID;
        }
    } while (m_NextImageID != firstImageID);
    PERROR_THROW_CODE(PErrorCode::OVERFLOW);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PApplication::DeleteImage(PImageID imageID)
{
    assert(!IsRunning() || GetMutex().IsLocked());
    // Queue deletion before making the ID available for a later definition.
    Post<ASDeleteImage>(imageID);
    m_AllocatedImageIDs.erase(imageID);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

handle_id PApplication::CreateFont(const PFontDescription& description, PFontHeight& outHeight)
{
    assert(!IsRunning() || GetMutex().IsLocked());

    if (m_ServerHandle == INVALID_HANDLE) {
        PERROR_THROW_CODE(PErrorCode::NOENT);
    }
    if (ASCreateFont::Sender::Serializer::GetSize(m_ReplyPort.GetHandle(), description) > PAPPSERVER_MSG_BUFFER_SIZE) {
        PERROR_THROW_CODE(PErrorCode::OVERFLOW);
    }
    if (!p_post_to_remotesignal<ASCreateFont>(
        p_get_appserver_port(),
        m_ServerHandle,
        TimeValNanos::infinit,
        m_ReplyPort.GetHandle(),
        description)) {
        PERROR_THROW_CODE(PErrorCode(get_last_error()));
    }
    MsgCreateFontReply reply;
    ReceiveReply(PAppserverProtocol::CREATE_FONT_REPLY, &reply, sizeof(reply));
    PERROR_ERRORCODE_THROW_ON_FAIL(reply.Error);
    outHeight = reply.Height;
    return reply.FontHandle;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PApplication::DeleteFont(handle_id fontHandle)
{
    assert(!IsRunning() || GetMutex().IsLocked());

    Post<ASDeleteFont>(fontHandle);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PFontTextMetrics PApplication::MeasureFont(handle_id fontHandle, std::string_view text, float width, bool includeLast)
{
    assert(!IsRunning() || GetMutex().IsLocked());

    if (m_ServerHandle == INVALID_HANDLE) {
        PERROR_THROW_CODE(PErrorCode::NOENT);
    }
    PFontTextMetrics result;
    uint32_t previousGlyph = 0;
    while (result.ByteCount < text.size())
    {
        const size_t remaining = text.size() - result.ByteCount;
        size_t chunkLength = std::min(remaining, FONT_MEASUREMENT_CHUNK_BYTES);
        if (chunkLength < remaining)
        {
            while (chunkLength != 0 && is_utf8_continuation_byte(uint8_t(text[result.ByteCount + chunkLength]))) {
                --chunkLength;
            }
            if (chunkLength == 0) {
                chunkLength = std::min(remaining, FONT_MEASUREMENT_CHUNK_BYTES);
            }
        }
        const PFontTextMetrics metrics = MeasureFontChunk(
            fontHandle,
            text.substr(result.ByteCount, chunkLength),
            width - result.Width,
            includeLast,
            previousGlyph);
        result.Advance += metrics.Advance;
        result.Width += metrics.Width;
        result.ByteCount += metrics.ByteCount;
        if (metrics.ByteCount < chunkLength || result.Width > width) {
            break;
        }
    }
    return result;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PMouseCursorToken PApplication::PushMouseCursor(PStandardMouseCursor cursor)
{
    assert(!IsRunning() || GetMutex().IsLocked());

    const PMouseCursorToken token = m_NextMouseCursorToken++;
    if (m_NextMouseCursorToken == PInvalidMouseCursorToken) {
        m_NextMouseCursorToken = PInvalidMouseCursorToken + 1;
    }
    Post<ASPushMouseCursor>(token, ToMouseCursorID(cursor));
    Flush();
    return token;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PApplication::PopMouseCursor(PMouseCursorToken token)
{
    assert(!IsRunning() || GetMutex().IsLocked());

    if (token != PInvalidMouseCursorToken)
    {
        Post<ASPopMouseCursor>(token);
        Flush();
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PApplication::Flush()
{
    assert(!IsRunning() || GetMutex().IsLocked());

    if (m_UsedSendBufferSize > 0)
    {
        message_port_send(p_get_appserver_port(), m_ServerHandle, PAppserverProtocol::MESSAGE_BUNDLE, m_SendBuffer, m_UsedSendBufferSize);
        m_UsedSendBufferSize = 0;
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PApplication::Sync()
{
    assert(!IsRunning() || GetMutex().IsLocked());

    Post<ASSync>(m_ReplyPort.GetHandle());
    Flush();
    int32_t code;
    for (;;)
    {
        if (m_ReplyPort.ReceiveMessage(nullptr, &code, nullptr, 0) < 0 && get_last_error() != EINTR) break;
        if (code == PAppserverProtocol::SYNC_REPLY) {
            break;
        } else {
            p_system_log<PLogSeverity::ERROR>(LogCategoryGUITK, "Application::Sync() received invalid reply: {}", code);
        }
        
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PApplication::NotifyGUIStyleChanged(Ptr<PView> view)
{
    assert(!IsRunning() || GetMutex().IsLocked());

    if (view->GetLooper() == this)
    {
        try {
            view->OnStyleChanged();
        }
        PERROR_CATCH([&view](PErrorCode error)
        {
            p_system_log<PLogSeverity::ERROR>(
                LogCategoryGUITK,
                "Style update failed for view '{}': {}",
                view->GetName(),
                strerror(std::to_underlying(error)));
        });

        if (view->GetLooper() == this && !view->m_ChildrenList.IsEmpty())
        {
            m_GUIStyleNotificationStack.push_back(view->m_ChildrenList.GetFirst());
            PScopeExit popCursor([this]() { m_GUIStyleNotificationStack.pop_back(); });
            while (m_GUIStyleNotificationStack.back() != nullptr)
            {
                Ptr<PView> child = std::move(m_GUIStyleNotificationStack.back());
                m_GUIStyleNotificationStack.back() = view->m_ChildrenList.GetNext(child);
                NotifyGUIStyleChanged(std::move(child));
            }
        }
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PApplication::AdvanceGUIStyleNotificationCursors(const Ptr<PView>& view)
{
    assert(!IsRunning() || GetMutex().IsLocked());

    for (Ptr<PView>& nextChild : m_GUIStyleNotificationStack)
    {
        if (nextChild == view)
        {
            const Ptr<PView> parent = view->GetParent();
            nextChild = (parent != nullptr) ? parent->m_ChildrenList.GetNext(view) : nullptr;
        }
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PApplication::DetachView(Ptr<PView> view, bool detachChildren)
{
    assert(!IsRunning() || GetMutex().IsLocked());

    RemoveViewFromPointerState(view);
    if (view == m_KeyboardFocusView) {
        m_KeyboardFocusView = nullptr;
        view->OnKeyboardFocusChanged(false);
    }
    view->SetServerHandle(INVALID_HANDLE);
    if (detachChildren)
    {
        for (Ptr<PView> child : *view)
        {
            DetachView(child, true);
        }
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PApplication::RemoveViewFromPointerState(Ptr<PView> view)
{
    assert(!IsRunning() || GetMutex().IsLocked());

    std::vector<PPointerID> pointerRoutesToClear;
    std::vector<PPointerID> capturesToRelease;
    for (auto& [pointerID, pointerState] : m_PointerStateMap)
    {
        if (pointerState.DeliveryRootView == view
            || std::find(pointerState.EffectivePath.begin(), pointerState.EffectivePath.end(), view)
                != pointerState.EffectivePath.end())
        {
            pointerRoutesToClear.push_back(pointerID);
        }
        if (pointerState.Capture.View == ptr_raw_pointer_cast(view)) {
            capturesToRelease.push_back(pointerID);
        }
    }

    for (PPointerID pointerID : pointerRoutesToClear)
    {
        auto iterator = m_PointerStateMap.find(pointerID);
        if (iterator != m_PointerStateMap.end()) {
            ClearEffectivePointerPath(pointerID, iterator->second.LastEvent);
        }
    }

    for (PPointerID pointerID : capturesToRelease)
    {
        auto iterator = m_PointerStateMap.find(pointerID);
        if (iterator != m_PointerStateMap.end()
            && iterator->second.Capture.View == ptr_raw_pointer_cast(view))
        {
            const PointerCaptureState captureState = iterator->second.Capture;
            ClearLocalPointerCapture(
                pointerID, iterator->second, PPointerCaptureLostReason::ViewDetached);
            if (captureState.CaptureID != PInvalidPointerCaptureID) {
                Post<ASReleasePointerCapture>(
                    pointerID,
                    captureState.CaptureID);
            }
            EraseInactivePointerState(pointerID);
        }
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void* PApplication::AllocMessageBuffer(int32_t messageID, size_t size)
{
    assert(!IsRunning() || GetMutex().IsLocked());
    assert(size > 0);

    size += sizeof(AppserverMessage);
    if (size > sizeof(m_SendBuffer)) return nullptr;
    
    if (m_UsedSendBufferSize + size > sizeof(m_SendBuffer)) {
        Flush();
    }
    AppserverMessage* buffer = reinterpret_cast<AppserverMessage*>(m_SendBuffer + m_UsedSendBufferSize);
    m_UsedSendBufferSize += size;
    buffer->m_Code = messageID;
    buffer->m_Length = size;
    return buffer + 1;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PApplication::ReceiveReply(int32_t expectedCode, void* reply, size_t replySize)
{
    for (;;)
    {
        int32_t code = 0;
        const ssize_t length = m_ReplyPort.ReceiveMessage(nullptr, &code, reply, replySize);
        if (length >= 0)
        {
            if (code != expectedCode || size_t(length) != replySize) {
                PERROR_THROW_CODE(PErrorCode::INVAL);
            }
            return;
        }
        if (get_last_error() != EINTR) {
            PERROR_THROW_CODE(PErrorCode(get_last_error()));
        }
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PFontTextMetrics PApplication::MeasureFontChunk(handle_id fontHandle, std::string_view text, float width, bool includeLast, uint32_t& previousGlyph)
{
    const PString chunk(text.data(), text.size());
    if (!p_post_to_remotesignal<ASMeasureFont>(
        p_get_appserver_port(),
        m_ServerHandle,
        TimeValNanos::infinit,
        m_ReplyPort.GetHandle(),
        fontHandle,
        chunk,
        width,
        includeLast,
        previousGlyph)) {
        PERROR_THROW_CODE(PErrorCode(get_last_error()));
    }
    MsgMeasureFontReply reply;
    ReceiveReply(PAppserverProtocol::MEASURE_FONT_REPLY, &reply, sizeof(reply));
    PERROR_ERRORCODE_THROW_ON_FAIL(reply.Error);
    previousGlyph = reply.PreviousGlyph;
    return reply.Metrics;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

bool PApplication::CreateServerView(Ptr<PView> view, handler_id parentHandle, PViewDockType dockType, size_t index)
{
    assert(!IsRunning() || GetMutex().IsLocked());

    if (view->GetApplication() != this) {
        PERROR_THROW_CODE_WHAT(PErrorCode::INVAL, "View belongs to another application");
    }
    PViewFullState state = view->GetFullState();
    PRegion separateDrawingRegion;
    PRegion separateShapeRegion;
    bool sendDrawingRegionSeparately = false;
    bool sendShapeRegionSeparately = false;
    const size_t maximumMessageSize = sizeof(m_SendBuffer) - sizeof(AppserverMessage);
    size_t createMessageSize = ASCreateView::Sender::Serializer::GetSize(m_ReplyPort.GetHandle(), view->GetHandle(), parentHandle, dockType, index, state);
    if (createMessageSize > maximumMessageSize && state.HasDrawingRegion)
    {
        separateDrawingRegion.Swap(state.DrawingRegion);
        state.HasDrawingRegion = false;
        sendDrawingRegionSeparately = true;
        createMessageSize = ASCreateView::Sender::Serializer::GetSize(m_ReplyPort.GetHandle(), view->GetHandle(), parentHandle, dockType, index, state);
    }
    if (createMessageSize > maximumMessageSize && state.HasShapeRegion)
    {
        separateShapeRegion.Swap(state.ShapeRegion);
        state.HasShapeRegion = false;
        sendShapeRegionSeparately = true;
        createMessageSize = ASCreateView::Sender::Serializer::GetSize(m_ReplyPort.GetHandle(), view->GetHandle(), parentHandle, dockType, index, state);
    }
    // Check all messages before creating a view that cannot receive its state.
    if (createMessageSize > maximumMessageSize
        || (sendDrawingRegionSeparately
            && ASViewSetDrawRegion::Sender::Serializer::GetSize(INVALID_HANDLE, true, separateDrawingRegion) > maximumMessageSize)
        || (sendShapeRegionSeparately
            && ASViewSetShapeRegion::Sender::Serializer::GetSize(INVALID_HANDLE, true, separateShapeRegion) > maximumMessageSize)) {
        PERROR_THROW_CODE(PErrorCode::OVERFLOW);
    }
    Post<ASCreateView>(m_ReplyPort.GetHandle(), view->GetHandle(), parentHandle, dockType, index, state);
    Flush();

    for (;;)
    {
        MsgCreateViewReply reply;
        int32_t            code;
        if (m_ReplyPort.ReceiveMessage(nullptr, &code, &reply, sizeof(reply)))
        {
            if (code == PAppserverProtocol::CREATE_VIEW_REPLY)
            {
                view->SetServerHandle(reply.m_ViewHandle);
                if (view->m_ServerHandle != INVALID_HANDLE)
                {
                    if (sendDrawingRegionSeparately) {
                        Post<ASViewSetDrawRegion>(view->m_ServerHandle, true, separateDrawingRegion);
                    }
                    if (sendShapeRegionSeparately) {
                        Post<ASViewSetShapeRegion>(view->m_ServerHandle, true, separateShapeRegion);
                    }
                }
                view->HandleScreenPositionChanged(reply.m_ScreenPosition);
                InvalidatePointerPaths();
                break;
            }
            else
            {
                p_system_log<PLogSeverity::ERROR>(LogCategoryGUITK, "Application::AddView() received invalid reply: {}", code);
            }
        }
        else if (get_last_error() != EINTR)
        {
            p_system_log<PLogSeverity::ERROR>(LogCategoryGUITK, "Application::AddView() receive failed: {}", strerror(get_last_error()));
            return false;
        }
    }
    return true;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PApplication::RegisterViewForLayout(Ptr<PView> view, bool recursive)
{
    assert(!IsRunning() || GetMutex().IsLocked());

    if (!view->m_IsLayoutValid && !view->m_IsLayoutPending)
    {
        view->m_IsLayoutPending = true;
        m_ViewsNeedingLayout.insert(view);
        WakeupLooper();
    }
    if (recursive)
    {
        for (Ptr<PView> child : view->GetChildList())
        {
            RegisterViewForLayout(child, true);
        }
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PApplication::InvalidatePointerPaths()
{
    assert(!IsRunning() || GetMutex().IsLocked());

    m_PointerPathsInvalid = true;
    WakeupLooper();
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PApplication::PointerState& PApplication::GetPointerState(PPointerID pointerID)
{
    return m_PointerStateMap[pointerID];
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PApplication::EraseInactivePointerState(PPointerID pointerID)
{
    auto iterator = m_PointerStateMap.find(pointerID);
    if (iterator != m_PointerStateMap.end() && !iterator->second.LastEvent.SupportsHover
        && iterator->second.EffectivePath.empty() && iterator->second.Capture.View == nullptr) {
        m_PointerStateMap.erase(iterator);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PApplication::SetLocalPointerCapture(
    PPointerID pointerID,
    PointerState& pointerState,
    Ptr<PView> view,
    Ptr<PView> rootView,
    PPointerCaptureID captureID,
    PPointerCaptureRequestID requestID,
    PPointerCaptureMode mode)
{
    const PointerCaptureState previousCapture = pointerState.Capture;
    Ptr<PView> previousCaptureView = ptr_tmp_cast(previousCapture.View);

    pointerState.Capture = PointerCaptureState
    {
        .View = ptr_raw_pointer_cast(view),
        .RootView = ptr_raw_pointer_cast(rootView),
        .CaptureID = captureID,
        .RequestID = requestID,
        .Mode = mode
    };

    if (previousCaptureView != nullptr && previousCaptureView != view)
    {
        previousCaptureView->OnPointerCaptureLost(
            pointerID, PPointerCaptureLostReason::Stolen);
    }

    const bool previousCaptureWasConfirmed = previousCapture.CaptureID != PInvalidPointerCaptureID && previousCapture.View != nullptr;
    if (captureID != PInvalidPointerCaptureID
        && view != nullptr
        && (!previousCaptureWasConfirmed || previousCaptureView != view)) {
        view->OnPointerCaptureGained(pointerID);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PApplication::ClearLocalPointerCapture(
    PPointerID pointerID,
    PointerState& pointerState,
    PPointerCaptureLostReason reason)
{
    Ptr<PView> captureView = ptr_tmp_cast(pointerState.Capture.View);
    pointerState.Capture = PointerCaptureState();

    if (captureView != nullptr) {
        captureView->OnPointerCaptureLost(pointerID, reason);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PApplication::RefreshPointerPathAfterCaptureChange(PointerState& pointerState)
{
    if ((pointerState.LastEvent.SupportsHover && pointerState.DeliveryRootView != nullptr)
        || (!pointerState.LastEvent.SupportsHover && pointerState.Capture.View != nullptr)) {
        UpdateEffectivePointerPath(pointerState.DeliveryRootView, pointerState.LastEvent);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PApplication::BeginPointerCaptureRequest(
    PPointerID pointerID,
    PointerState& pointerState,
    Ptr<PView> view,
    Ptr<PView> rootView,
    PPointerCaptureMode mode)
{
    const PPointerCaptureRequestID requestID = AllocatePointerCaptureRequestID();
    SetLocalPointerCapture(
        pointerID,
        pointerState,
        view,
        nullptr,
        PInvalidPointerCaptureID,
        requestID,
        mode);
    RefreshPointerPathAfterCaptureChange(pointerState);
    Post<ASSetPointerCapture>(
        rootView->m_ServerHandle,
        pointerID,
        PInvalidPointerCaptureID,
        requestID,
        mode);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PApplication::UpdateConfirmedPointerCapture(
    PPointerID pointerID,
    PointerState& pointerState,
    Ptr<PView> view,
    Ptr<PView> rootView,
    PPointerCaptureMode mode)
{
    const PointerCaptureState previousCapture = pointerState.Capture;
    const bool rootViewChanged =
        previousCapture.RootView != ptr_raw_pointer_cast(rootView);
    const bool modeChanged = previousCapture.Mode != mode;

    SetLocalPointerCapture(pointerID, pointerState, view, rootView, previousCapture.CaptureID, PInvalidPointerCaptureRequestID, mode);

    if (rootViewChanged) {
        pointerState.DeliveryRootView = rootView;
    }
    RefreshPointerPathAfterCaptureChange(pointerState);

    if (rootViewChanged || modeChanged) {
        Post<ASSetPointerCapture>(rootView->m_ServerHandle, pointerID, previousCapture.CaptureID, PInvalidPointerCaptureRequestID, mode);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

bool PApplication::SetPointerCapture(PPointerID pointerID, Ptr<PView> view, PPointerCaptureMode mode)
{
    assert(!IsRunning() || GetMutex().IsLocked());

    if (view == nullptr) {
        return false;
    }

    Ptr<PView> rootView = view->GetRoot();
    if (rootView == nullptr || rootView->m_ServerHandle == INVALID_HANDLE) {
        return false;
    }

    PointerState& pointerState = GetPointerState(pointerID);
    const PointerCaptureState previousCapture = pointerState.Capture;
    if (view != previousCapture.View
        && previousCapture.View != nullptr
        && previousCapture.Mode == PPointerCaptureMode::Locked) {
        return false;
    }

    const bool captureIsConfirmed =
        previousCapture.CaptureID != PInvalidPointerCaptureID;
    const bool captureIsPending =
        previousCapture.RequestID != PInvalidPointerCaptureRequestID;
    if (captureIsConfirmed)
    {
        UpdateConfirmedPointerCapture(
            pointerID, pointerState, view, rootView, mode);
        return true;
    }

    const Ptr<PView> pendingRootView = (captureIsPending && previousCapture.View != nullptr) ? previousCapture.View->GetRoot() : nullptr;
    if (captureIsPending
        && pendingRootView == rootView
        && previousCapture.Mode == mode)
    {
        SetLocalPointerCapture(
            pointerID,
            pointerState,
            view,
            nullptr,
            PInvalidPointerCaptureID,
            previousCapture.RequestID,
            mode);
        RefreshPointerPathAfterCaptureChange(pointerState);
    }
    else
    {
        BeginPointerCaptureRequest(
            pointerID, pointerState, view, rootView, mode);
    }
    return true;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PApplication::ReleasePointerCapture(PPointerID pointerID, Ptr<PView> view, PPointerCaptureLostReason reason)
{
    assert(!IsRunning() || GetMutex().IsLocked());

    auto iterator = m_PointerStateMap.find(pointerID);
    if (iterator == m_PointerStateMap.end()) {
        return;
    }

    const PointerCaptureState& captureState = iterator->second.Capture;
    if (view != nullptr && view != captureState.View) {
        return;
    }

    const bool captureWasPending =
        captureState.RequestID != PInvalidPointerCaptureRequestID;
    const PPointerCaptureID captureID = captureState.CaptureID;
    ClearLocalPointerCapture(pointerID, iterator->second, reason);

    if (captureID != PInvalidPointerCaptureID) {
        Post<ASReleasePointerCapture>(pointerID, captureID);
    } else if (captureWasPending) {
        RefreshPointerPathAfterCaptureChange(iterator->second);
    }
    EraseInactivePointerState(pointerID);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PPointerCaptureRequestID PApplication::AllocatePointerCaptureRequestID()
{
    const PPointerCaptureRequestID requestID = m_NextPointerCaptureRequestID;
    m_NextPointerCaptureRequestID++;
    if (m_NextPointerCaptureRequestID == PInvalidPointerCaptureRequestID) {
        m_NextPointerCaptureRequestID = PFirstPointerCaptureRequestID;
    }
    return requestID;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PApplication::HandlePaint(handler_id viewHandle, const PRect& updateRect)
{
    Ptr<PView> view = FindView(viewHandle);
    if (view != nullptr) {
        view->HandlePaint(updateRect);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PApplication::HandleViewFrameChanged(handler_id viewHandle, const PRect& frame)
{
    Ptr<PView> view = FindView(viewHandle);
    if (view != nullptr) {
        view->HandleFrameChanged(frame);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PApplication::HandleViewScreenPositionChanged(handler_id viewHandle, const PPoint& screenPosition)
{
    Ptr<PView> view = FindView(viewHandle);
    if (view != nullptr) {
        view->HandleScreenPositionChanged(screenPosition);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PApplication::HandleViewFocusChanged(handler_id viewHandle, bool hasFocus)
{
    Ptr<PView> view = FindView(viewHandle);
    if (view != nullptr) {
        SetKeyboardFocus(view, hasFocus, false);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PApplication::HandleKeyboardEvent(handler_id viewHandle, const PKeyEvent& keyEvent, const PString& text)
{
    m_KeyQualifiers = keyEvent.Qualifiers & ~QUAL_REPEAT;
    Ptr<PView> view = FindView(viewHandle);
    if (view != nullptr) {
        view->HandleKeyboardEvent(keyEvent, text);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

uint32_t PApplication::AllocateKeyboardRequestID()
{
    assert(!IsRunning() || GetMutex().IsLocked());
    for (;;)
    {
        const uint32_t requestID = m_NextKeyboardRequestID++;
        if (!m_KeyboardLayoutsCallbacks.contains(requestID) && !m_KeyboardConfigurationCallbacks.contains(requestID)) {
            return requestID;
        }
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PApplication::HandleKeyboardLayouts(
    uint32_t requestID,
    PErrorCode error,
    uint32_t firstIndex,
    uint32_t totalCount,
    const std::vector<PKeyboardLayoutInfo>& layouts)
{
    assert(!IsRunning() || GetMutex().IsLocked());
    auto pending = m_KeyboardLayoutsCallbacks.extract(requestID);
    if (!pending.empty()) {
        pending.mapped()(error, firstIndex, totalCount, layouts);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PApplication::HandleKeyboardConfiguration(
    uint32_t requestID,
    PErrorCode error,
    const PString& layout,
    const PString& variant,
    const PString& options)
{
    assert(!IsRunning() || GetMutex().IsLocked());
    auto pending = m_KeyboardConfigurationCallbacks.extract(requestID);
    if (!pending.empty()) {
        pending.mapped()(error, layout, variant, options);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

uint32_t PApplication::AllocateGUIStyleRequestID()
{
    for (;;)
    {
        const uint32_t requestID = m_NextGUIStyleRequestID++;
        if (!m_GUIStylesCallbacks.contains(requestID) && !m_GUIStyleConfigurationCallbacks.contains(requestID)) {
            return requestID;
        }
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PApplication::HandleGetGUIStylesReply(uint32_t requestID, PErrorCode error, size_t firstIndex, size_t totalCount, const std::vector<PGUIStyleInfo>& styles)
{
    auto pending = m_GUIStylesCallbacks.extract(requestID);
    if (!pending.empty()) {
        pending.mapped()(error, firstIndex, totalCount, styles);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PApplication::HandleGUIStyleConfiguration(uint32_t requestID, PErrorCode error, const PString& style, const PString& variant)
{
    auto pending = m_GUIStyleConfigurationCallbacks.extract(requestID);
    if (!pending.empty()) {
        pending.mapped()(error, style, variant);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PApplication::HandleGUIStyleChanged(const PString& style, const PString& variant)
{
    PErrorCode error = PErrorCode::Success;
    try
    {
        if (style != m_GUIStyleName || variant != m_GUIStyleVariant)
        {
            PString selectedStyle = style;
            PString selectedVariant = variant;
            Ptr<const PGUIStyle> selected = PGUIStyleFactory::Get().CreateStyle(style, variant, this);
            SetGUIStyle(std::move(selected));
            m_GUIStyleName.swap(selectedStyle);
            m_GUIStyleVariant.swap(selectedVariant);
        }
    }
    PERROR_CATCH([&error](PErrorCode result) { error = result; });
    if (error != PErrorCode::Success) {
        p_system_log<PLogSeverity::ERROR>(LogCategoryGUITK, "Unable to apply GUI style '{}' / '{}': {}", style, variant, strerror(std::to_underlying(error)));
    }
    SignalGUIStyleChanged(error, style, variant);
}

void PApplication::HandlePointerEvent(
    handler_id viewHandle,
    const PPointerEvent& pointerEvent,
    PPointerCaptureID captureID)
{
    assert(!IsRunning() || GetMutex().IsLocked());

    const bool isMoveEvent = pointerEvent.EventType == PPointerEventType::Move;
    const bool isWheelEvent = pointerEvent.EventType == PPointerEventType::Wheel;
    
    if ((isMoveEvent || isWheelEvent) && !m_PendingPointerEvents.empty())
    {
        PendingPointerEvent& pendingEvent = m_PendingPointerEvents.back();
    
        if (pendingEvent.ViewHandle == viewHandle
            && pendingEvent.CaptureID == captureID
            && pendingEvent.Event.PointerID     == pointerEvent.PointerID
            && pendingEvent.Event.EventType     == pointerEvent.EventType
            && pendingEvent.Event.ToolType      == pointerEvent.ToolType
            && pendingEvent.Event.SupportsHover == pointerEvent.SupportsHover
            && pendingEvent.Event.Button        == pointerEvent.Button
            && pendingEvent.Event.Buttons       == pointerEvent.Buttons
            && pendingEvent.Event.Qualifiers    == pointerEvent.Qualifiers)
        {
            if (isMoveEvent)
            {
                pendingEvent.Event = pointerEvent;
                return;
            }

            const bool horizontalDirectionMatches =
                pendingEvent.Event.WheelDelta.x == 0.0f || pointerEvent.WheelDelta.x == 0.0f
                || (pendingEvent.Event.WheelDelta.x < 0.0f) == (pointerEvent.WheelDelta.x < 0.0f);
            
            const bool verticalDirectionMatches =
                pendingEvent.Event.WheelDelta.y == 0.0f || pointerEvent.WheelDelta.y == 0.0f
                || (pendingEvent.Event.WheelDelta.y < 0.0f) == (pointerEvent.WheelDelta.y < 0.0f);

            if (horizontalDirectionMatches && verticalDirectionMatches)
            {
                const PPoint accumulatedWheelDelta = pendingEvent.Event.WheelDelta + pointerEvent.WheelDelta;
                pendingEvent.Event = pointerEvent;
                pendingEvent.Event.WheelDelta = accumulatedWheelDelta;
                return;
            }
        }
    }

    m_PendingPointerEvents.push_back(PendingPointerEvent
        {
            .ViewHandle = viewHandle,
            .Event = pointerEvent,
            .CaptureID = captureID
        }
    );
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PApplication::DispatchPendingPointerEvents()
{
    while (!m_PendingPointerEvents.empty())
    {
        const PendingPointerEvent pendingEvent = m_PendingPointerEvents.front();
        m_PendingPointerEvents.pop_front();
        DispatchPointerEvent(pendingEvent.ViewHandle, pendingEvent.Event, pendingEvent.CaptureID);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PApplication::DispatchPointerEvent(
    handler_id viewHandle,
    const PPointerEvent& pointerEvent,
    PPointerCaptureID captureID)
{
    assert(!IsRunning() || GetMutex().IsLocked());
    m_KeyQualifiers = pointerEvent.Qualifiers;

    Ptr<PView> view = FindView(viewHandle);
    if (view != nullptr)
    {
        PointerState& pointerState = GetPointerState(pointerEvent.PointerID);
        if (!pointerEvent.SupportsHover && pointerEvent.EventType == PPointerEventType::Down && captureID != PInvalidPointerCaptureID)
        {
            if (pointerState.Capture.View != nullptr) {
                ClearLocalPointerCapture(
                    pointerEvent.PointerID,
                    pointerState,
                    PPointerCaptureLostReason::PointerCancel);
            }
            pointerState.Capture = PointerCaptureState
            {
                .View = nullptr,
                .RootView = ptr_raw_pointer_cast(view),
                .CaptureID = captureID,
                .RequestID = PInvalidPointerCaptureRequestID,
                .Mode = PPointerCaptureMode::Preemptible
            };
        }

        view->HandlePointerEvent(pointerEvent);

        auto pointerIterator = m_PointerStateMap.find(pointerEvent.PointerID);
        if (pointerIterator != m_PointerStateMap.end()
            && (pointerEvent.EventType == PPointerEventType::Up
                || pointerEvent.EventType == PPointerEventType::Cancel))
        {
            PointerCaptureState& captureState = pointerIterator->second.Capture;
            const bool matchingActiveCapture =
                captureID != PInvalidPointerCaptureID
                && captureState.CaptureID == captureID;
            const bool pendingCaptureWithoutServerCapture =
                captureID == PInvalidPointerCaptureID
                && captureState.RequestID != PInvalidPointerCaptureRequestID;
            if (matchingActiveCapture || pendingCaptureWithoutServerCapture)
            {
                const PPointerCaptureLostReason reason =
                    (pointerEvent.EventType == PPointerEventType::Cancel)
                        ? PPointerCaptureLostReason::PointerCancel
                        : PPointerCaptureLostReason::PointerUp;
                ClearLocalPointerCapture(
                    pointerEvent.PointerID, pointerIterator->second, reason);
            }
            if (!pointerEvent.SupportsHover) {
                ClearEffectivePointerPath(pointerEvent.PointerID, pointerEvent);
            }
        }
        EraseInactivePointerState(pointerEvent.PointerID);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PApplication::HandlePointerCaptureRequestReply(
    PPointerID pointerID,
    PPointerCaptureRequestID requestID,
    handler_id rootViewHandle,
    PPointerCaptureID captureID,
    const PPointerEvent& pointerEvent)
{
    assert(!IsRunning() || GetMutex().IsLocked());

    auto pointerIterator = m_PointerStateMap.find(pointerID);
    if (pointerIterator == m_PointerStateMap.end()
        || pointerIterator->second.Capture.RequestID != requestID)
    {
        if (captureID != PInvalidPointerCaptureID) {
            Post<ASReleasePointerCapture>(
                pointerID, captureID);
        }
        return;
    }

    PointerState& pointerState = pointerIterator->second;
    Ptr<PView> captureView = ptr_tmp_cast(pointerState.Capture.View);
    Ptr<PView> rootView = FindView(rootViewHandle);
    const bool captureTargetIsValid =
        captureView != nullptr
        && rootView != nullptr
        && captureView->GetRoot() == rootView;

    if (captureID == PInvalidPointerCaptureID)
    {
        ClearLocalPointerCapture(
            pointerID, pointerState, PPointerCaptureLostReason::Rejected);
        RefreshPointerPathAfterCaptureChange(pointerState);
    }
    else if (!captureTargetIsValid)
    {
        ClearLocalPointerCapture(
            pointerID, pointerState, PPointerCaptureLostReason::ViewDetached);
        Post<ASReleasePointerCapture>(
            pointerID, captureID);
        RefreshPointerPathAfterCaptureChange(pointerState);
    }
    else
    {
        const PPointerCaptureMode mode = pointerState.Capture.Mode;
        pointerState.LastEvent = pointerEvent;
        pointerState.DeliveryRootView = rootView;
        SetLocalPointerCapture(
            pointerID,
            pointerState,
            captureView,
            rootView,
            captureID,
            PInvalidPointerCaptureRequestID,
            mode);
        RefreshPointerPathAfterCaptureChange(pointerState);
    }
    EraseInactivePointerState(pointerID);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PApplication::HandlePointerCaptureLost(PPointerID pointerID, PPointerCaptureID captureID, PPointerCaptureLostReason reason)
{
    assert(!IsRunning() || GetMutex().IsLocked());

    auto iterator = m_PointerStateMap.find(pointerID);
    if (iterator == m_PointerStateMap.end()) {
        return;
    }
    if (captureID != iterator->second.Capture.CaptureID) {
        return;
    }

    const PPointerEvent pointerEvent = iterator->second.LastEvent;
    ClearEffectivePointerPath(pointerID, pointerEvent);

    iterator = m_PointerStateMap.find(pointerID);
    if (iterator != m_PointerStateMap.end()) {
        ClearLocalPointerCapture(pointerID, iterator->second, reason);
    }
    EraseInactivePointerState(pointerID);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PApplication::HandlePointerRootViewUpdate(
    handler_id              rootViewHandle,
    const PPointerEvent&    pointerEvent,
    PPointerRootViewUpdateType  updateType
)
{
    assert(!IsRunning() || GetMutex().IsLocked());

    switch (updateType)
    {
        case PPointerRootViewUpdateType::Reevaluate:
        {
            Ptr<PView> rootView = FindView(rootViewHandle);
            if (rootView != nullptr) {
                UpdateEffectivePointerPath(rootView, pointerEvent);
            }
            break;
        }
        case PPointerRootViewUpdateType::Exited:
            ClearEffectivePointerPath(pointerEvent.PointerID, pointerEvent);
            break;
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

Ptr<PView> PApplication::GetPointerCaptureView(PPointerID pointerID) const
{
    assert(!IsRunning() || GetMutex().IsLocked());

    auto iterator = m_PointerStateMap.find(pointerID);
    if (iterator != m_PointerStateMap.end()) {
        return ptr_tmp_cast(iterator->second.Capture.View);
    }
    return nullptr;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

bool PApplication::HasConfirmedPointerCapture(PPointerID pointerID) const
{
    assert(!IsRunning() || GetMutex().IsLocked());

    auto iterator = m_PointerStateMap.find(pointerID);
    return iterator != m_PointerStateMap.end()
        && iterator->second.Capture.CaptureID != PInvalidPointerCaptureID;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

Ptr<PView> PApplication::UpdateEffectivePointerPath(Ptr<PView> deliveryRootView, const PPointerEvent& pointerEvent)
{
    assert(!IsRunning() || GetMutex().IsLocked());

    PointerState& pointerState = GetPointerState(pointerEvent.PointerID);
    pointerState.LastEvent = pointerEvent;
    pointerState.DeliveryRootView = deliveryRootView;

    Ptr<PView> targetView = ptr_tmp_cast(pointerState.Capture.View);
    if (targetView == nullptr && deliveryRootView != nullptr)
    {
        const PPoint position = deliveryRootView->ConvertFromScreen(pointerEvent.ScreenPosition);
        targetView = deliveryRootView->FindPointerTarget(position);
    }

    PView::PointerEventPath targetPath;
    if (targetView != nullptr) {
        targetView->BuildPointerEventPath(targetPath);
    }

    PView::PointerEventPath previousPath = std::move(pointerState.EffectivePath);
    pointerState.EffectivePath = targetPath;

    if (previousPath != targetPath) {
        PView::DispatchPointerBoundaryEvents(pointerEvent, previousPath, targetPath);
    }
    return targetView;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PApplication::ClearEffectivePointerPath(PPointerID pointerID, const PPointerEvent& pointerEvent)
{
    assert(!IsRunning() || GetMutex().IsLocked());

    auto iterator = m_PointerStateMap.find(pointerID);
    if (iterator != m_PointerStateMap.end())
    {
        PView::PointerEventPath previousPath = std::move(iterator->second.EffectivePath);
        iterator->second.DeliveryRootView = nullptr;
        iterator->second.EffectivePath.clear();
        PView::DispatchPointerBoundaryEvents(pointerEvent, previousPath, PView::PointerEventPath());
        EraseInactivePointerState(pointerID);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PApplication::RefreshPointerPaths()
{
    assert(!IsRunning() || GetMutex().IsLocked());

    if (m_PointerPathsInvalid)
    {
        m_PointerPathsInvalid = false;

        std::vector<PPointerID> pointerIDs;
        for (const auto& [pointerID, pointerState] : m_PointerStateMap)
        {
            if (pointerState.LastEvent.SupportsHover && pointerState.DeliveryRootView != nullptr) {
                pointerIDs.push_back(pointerID);
            }
        }

        for (PPointerID pointerID : pointerIDs)
        {
            auto iterator = m_PointerStateMap.find(pointerID);
            if (iterator != m_PointerStateMap.end()) {
                UpdateEffectivePointerPath(iterator->second.DeliveryRootView, iterator->second.LastEvent);
            }
        }
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PApplication::LayoutViews()
{
    assert(!IsRunning() || GetMutex().IsLocked());

    std::set<Ptr<PView>> updatedViews;
    for (int i = 0; i < 100 && !m_ViewsNeedingLayout.empty(); ++i)
    {
        std::set<Ptr<PView>> list = std::move(m_ViewsNeedingLayout);
        for (Ptr<PView> view : list)
        {
            view->m_IsLayoutPending = false;
            view->RefreshLayout();
        }
        updatedViews.merge(list);
    }
    for (Ptr<PView> view : updatedViews) {
        view->OnLayoutUpdated();
    }
}
