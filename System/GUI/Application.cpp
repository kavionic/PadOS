// This file is part of PadOS.
//
// Copyright (c) 2017-2025 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////
// Created: 06.11.2017 23:22:03

#include <algorithm>
#include <cerrno>
#include <optional>
#include <system_error>

#include <string.h>

#include <fcntl.h>
#include <sys/stat.h>
#include <sys/syslimits.h>
#include <sys/uio.h>
#include <unistd.h>

#include <App/Application.h>
#include <ApplicationServer/ApplicationServer.h>
#include <ApplicationServer/DisplayDriver.h>
#include <GUI/Bitmap.h>
#include <GUI/Style/GUIStyleFactory.h>
#include <GUI/Styles/DefaultGUIStyle.h>
#include <GUI/View.h>
#include <Storage/Path.h>
#include <System/ExceptionHandling.h>
#include <System/Platform.h>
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

PApplication::PApplication(const PString& name, GUIStyleMode styleMode) : PLooper(name, 1000, PAPPSERVER_MSG_BUFFER_SIZE)
{
    m_GUIStyle = ptr_new<PDefaultGUIStyle>(this);
    if (styleMode == GUIStyleMode::System) {
        m_ActiveGUIStyle = {DEFAULT_GUI_STYLE_NAME, DEFAULT_GUI_STYLE_VARIANT};
    }

    RegisterServerHandler<ASViewCreationFailed>(this, &PApplication::HandleViewCreationFailed);
    RegisterServerHandler<ASViewIDBarrierReached>(this, &PApplication::HandleViewIDBarrierReached);
    RegisterServerHandler<ASPaintView>(this, &PApplication::HandlePaint);
    RegisterServerHandler<ASViewFrameChanged>(this, &PApplication::HandleViewFrameChanged);
    RegisterServerHandler<ASViewScreenPositionChanged>(this, &PApplication::HandleViewScreenPositionChanged);
    RegisterServerHandler<ASViewFocusChanged>(this, &PApplication::HandleViewFocusChanged);
    RegisterServerHandler<ASHandleKeyboardEvent>(this, &PApplication::HandleKeyboardEvent);
    RegisterServerHandler<ASKeyboardLayoutsReply>(this, &PApplication::HandleKeyboardLayouts);
    RegisterServerHandler<ASKeyboardConfigurationReply>(this, &PApplication::HandleKeyboardConfiguration);
    RegisterServerHandler<ASGetGUIStylesReply>(this, &PApplication::HandleGetGUIStylesReply);
    RegisterServerHandler<ASGUIStyleConfigurationReply>(this, &PApplication::HandleGUIStyleConfiguration);
    RegisterServerHandler<ASGUIStyleChanged>(this, &PApplication::HandleGUIStyleChanged);
    RegisterServerHandler<ASHandlePointerEvent>(this, &PApplication::HandlePointerEvent);
    RegisterServerHandler<ASHandlePointerCaptureRequestReply>(this, &PApplication::HandlePointerCaptureRequestReply);
    RegisterServerHandler<ASHandlePointerCaptureLost>(this, &PApplication::HandlePointerCaptureLost);
    RegisterServerHandler<ASUpdatePointerRootView>(this, &PApplication::HandlePointerRootViewUpdate);

    m_ReplyDispatcher.AddHandler<ASRegisterApplicationReply>(this, &PApplication::HandleRegistrationReply);
    m_ReplyDispatcher.AddHandler<ASRegisterWindowManagerReply>(this, &PApplication::HandleEmptyReply);
    m_ReplyDispatcher.AddHandler<ASSyncReply>(this, &PApplication::HandleEmptyReply);
    m_ReplyDispatcher.AddHandler<ASCreateBitmapReply>(this, &PApplication::HandleReply<MsgCreateBitmapReply>);
    m_ReplyDispatcher.AddHandler<ASLoadBitmapReply>(this, &PApplication::HandleReply<MsgLoadBitmapReply>);
    m_ReplyDispatcher.AddHandler<ASGetFontFamiliesReply>(this, &PApplication::HandleFontFamiliesReply);
    m_ReplyDispatcher.AddHandler<ASCreateFontReply>(this, &PApplication::HandleReply<MsgCreateFontReply>);
    m_ReplyDispatcher.AddHandler<ASMeasureFontReply>(this, &PApplication::HandleReply<MsgMeasureFontReply>);

    PScopeFail              connectionGuard([this]() { CloseServerConnection(); RemoveServerFIFOs(); });
    const GUIStyleSelection reply = ConnectToServer();
    HandleGUIStyleChanged(reply.Name, reply.Variant);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PApplication::~PApplication()
{
    PScopeExit connectionGuard([this]() { CloseServerConnection(); RemoveServerFIFOs(); });
    try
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
        m_StandardFonts.fill(nullptr);

        if (m_ServerHandle != INVALID_HANDLE)
        {
            Flush();
            SendImmediate<ASUnregisterApplication>();
        }
    }
    PERROR_CATCH([](PErrorCode error) { p_system_log<PLogSeverity::ERROR>(LogCategoryGUITK, "Application destruction failed: {}", p_strerror(error)); });
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PApplication::SetGUIStyle(Ptr<const PGUIStyle> style)
{
    assert(!IsRunning() || GetMutex().IsLocked());
    GUIStyleSelection selection;
    if (style == nullptr)
    {
        if (m_ActiveGUIStyle == m_SystemGUIStyle) {
            return;
        }
        selection = m_SystemGUIStyle;
        style = PGUIStyleFactory::Get().CreateStyle(selection.Name, selection.Variant, this);
    }
    if (m_GUIStyle == style)
    {
        // Explicitly selecting the current instance still makes it a local override.
        m_ActiveGUIStyle = std::move(selection);
        return;
    }

    // Snapshot weak references so callbacks can modify the root view list or destroy views during notification.
    const std::vector<WeakPtr<PView>> rootViews(m_RootViews.begin(), m_RootViews.end());

    const Ptr<const PGUIStyle> previousStyle = std::move(m_GUIStyle);
    m_GUIStyle = std::move(style);
    m_ActiveGUIStyle = std::move(selection);

    for (const WeakPtr<PView>& root : rootViews)
    {
        const Ptr<PView> view = root.Lock();
        if (view != nullptr) {
            NotifyGUIStyleChanged(view);
        }
    }
    InvalidatePointerPaths();
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PApplication::Idle()
{
    if (m_ServerEventsReady)
    {
        m_ServerEventsReady = false;
        for (;;)
        {
            PScopeFail connectionGuard([this]() { CloseServerConnection(); });
            if (!m_EventReader.ReadMessage(m_EventDescriptor)) {
                break;
            }
            const AppserverMessage& message         = m_EventReader.GetMessage();
            const void*             arguments       = &message + 1;
            const size_t            argumentSize    = message.Length - sizeof(message);
            if (message.Code != ASPaintView::HandlerID && message.Code != ASHandlePointerEvent::HandlerID) {
                DispatchPendingPointerEvents();
            }
            m_EventDispatcher.Dispatch(message.Code, arguments, argumentSize, nullptr, 0);
        }
    }
    DispatchPendingPointerEvents();
    LayoutViews();
    RefreshPointerPaths();
    Flush();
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

    CreateServerView(view, INVALID_HANDLE, dockType, index);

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

    view->m_ServerCreationFailed = parent->m_ServerCreationFailed;

    if (!view->m_ServerCreationFailed && view->HasFlags(PViewFlag::WillDraw)) {
        CreateServerView(view, view->GetParentServerHandle(), PViewDockType::ChildView, index);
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

    const PViewID id = view->m_ServerHandle;

    // A single delete covers the server subtree. Queue it before making any
    // descendant slot available for another attachment.
    if (id != INVALID_HANDLE && !view->m_IsBitmapRoot && !view->HasFlags(PViewFlag::Eavesdropper)) {
        Post<ASDeleteView>(id);
    }
    DetachView(view, id != INVALID_HANDLE);
    view->HandleDetachedFromScreen();
    if (view->GetLooper() != nullptr) {
        RemoveHandler(view);
    }
    for (Ptr<PView> child : *view) {
        RemoveView(child);
    }
    view->ClearFlags(PViewFlag::IsAttachedToScreen);

    if (view->m_IsLayoutPending)
    {
        if (m_ViewsNeedingLayout.erase(view) == 0)
        {
            assert(m_ActiveLayout != nullptr);
            m_ActiveLayout->Pending.erase(view);
        }
        view->m_IsLayoutPending = false;
    }
    if (m_ActiveLayout != nullptr) {
        m_ActiveLayout->Updated.erase(view);
    }
    if (view->GetStyle() != previousStyle) {
        view->OnStyleChanged();
    }
    return true;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

Ptr<PView> PApplication::FindView(PViewID id) const
{
    assert(!IsRunning() || GetMutex().IsLocked());

    return ptr_tmp_cast(m_ViewIDs.Find(id));
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PApplication::SetKeyboardFocus(Ptr<PView> view, bool focus, bool notifyServer)
{
    assert(!IsRunning() || GetMutex().IsLocked());

    if ((!focus && view != m_KeyboardFocusView) || (focus && view != nullptr && (view->m_ServerCreationFailed || view->GetRoot()->m_IsBitmapRoot))) {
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
    try {
        SendImmediate<ASGetKeyboardLayouts>(requestID, firstIndex);
    }
    PERROR_CATCH_SET_ERRNO(false);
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
    try {
        SendImmediate<ASGetKeyboardConfiguration>(requestID);
    }
    PERROR_CATCH_SET_ERRNO(false);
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
    if (PAppserverInvoker<ASSetKeyboardConfiguration>::GetSize(requestID, layout, variant, options) > PAPPSERVER_MSG_PAYLOAD_SIZE)
    {
        set_last_error(EINVAL);
        return false;
    }
    m_KeyboardConfigurationCallbacks.emplace(requestID, std::move(callback));
    PScopeExit rollback([this, requestID]() { m_KeyboardConfigurationCallbacks.erase(requestID); });
    try {
        SendImmediate<ASSetKeyboardConfiguration>(requestID, layout, variant, options);
    }
    PERROR_CATCH_SET_ERRNO(false);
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
    SendImmediate<ASGetGUIStyles>(requestID, firstIndex);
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
    SendImmediate<ASGetGUIStyleConfiguration>(requestID);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PApplication::SetGUIStyleConfiguration(GUIStyleConfigurationCallback callback, const PString& style, const PString& variant)
{
    assert(!IsRunning() || GetMutex().IsLocked());
    if (!callback || PAppserverInvoker<ASSetGUIStyleConfiguration>::GetSize(uint32_t(0), style, variant) > PAPPSERVER_MSG_PAYLOAD_SIZE) {
        PERROR_THROW_CODE(PErrorCode::INVAL);
    }
    const uint32_t requestID = AllocateGUIStyleRequestID();
    m_GUIStyleConfigurationCallbacks.emplace(requestID, std::move(callback));
    PScopeFail rollback([this, requestID]() { m_GUIStyleConfigurationCallbacks.erase(requestID); });
    SendImmediate<ASSetGUIStyleConfiguration>(requestID, style, variant);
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
    if (PAppserverInvoker<ASLoadBitmap>::GetSize(path.GetPath()) > PAPPSERVER_MSG_PAYLOAD_SIZE) {
        PERROR_THROW_CODE(PErrorCode::OVERFLOW);
    }
    SendImmediate<ASLoadBitmap>(path.GetPath());
    MsgLoadBitmapReply reply;
    ReceiveReply(ASLoadBitmapReply::HandlerID, &reply);
    PERROR_ERRORCODE_THROW_ON_FAIL(reply.Error);
    PScopeFail releaseHandle([this, &reply] { DeleteBitmap(reply.BitmapHandle); });
    return ptr_new<PBitmap>(reply.BitmapHandle, reply.Bounds, reply.ColorSpace, reply.Framebuffer, reply.BytesPerRow, this);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

bool PApplication::CreateBitmap(
    int width,
    int height,
    PEColorSpace colorSpace,
    uint32_t flags,
    handle_id& outHandle,
    uint8_t*& inOutFramebuffer,
    size_t& inOutBytesPerRow,
    Ptr<PView>& outRootView)
{
    assert(!IsRunning() || GetMutex().IsLocked());
    try
    {
        Ptr<PView>  root;
        PViewID     rootID = INVALID_HANDLE;

        if ((flags & PBitmap::ACCEPT_VIEWS) != 0)
        {
            root = ptr_new<PView>("::bitmap::", PViewFlag::WillDraw);
            root->SetFrame(PRect(0.0f, 0.0f, float(width), float(height)));
            root->m_IsBitmapRoot = true;
            root->SetHitMode(PViewHitMode::IgnoreRecursive);
            rootID = m_ViewIDs.Allocate(ptr_raw_pointer_cast(root));
        }
        PScopeExit releaseID([this, rootID]()
        {
            if (rootID != INVALID_HANDLE) {
                m_ViewIDs.Release(rootID);
            }
        });

        SendImmediate<ASCreateBitmap>(
            width,
            height,
            colorSpace,
            (flags & PBitmap::CUSTOM_FRAMEBUFFER) ? inOutFramebuffer : nullptr,
            (flags & PBitmap::CUSTOM_FRAMEBUFFER) ? inOutBytesPerRow : 0,
            flags,
            rootID);
        MsgCreateBitmapReply reply;
        ReceiveReply(ASCreateBitmapReply::HandlerID, &reply);
        if (reply.m_BitmapHandle == INVALID_HANDLE) {
            return false;
        }
        if (root != nullptr)
        {
            PScopeFail releaseBitmap([this, &reply]() { DeleteBitmap(reply.m_BitmapHandle); });
            m_RootViews.push_back(root);
            PScopeFail detachRoot([this, &root]()
            {
                std::erase(m_RootViews, root);
                if (root->GetLooper() != nullptr) {
                    RemoveHandler(root);
                }
            });
            root->HandlePreAttachToScreen(this);
            if (root->GetLooper() == nullptr) {
                PERROR_THROW_CODE(PErrorCode::NOMEM);
            }
            root->SetServerHandle(rootID);
            root->HandleAttachedToScreen(this);
            releaseID.release();
            detachRoot.release();
            outRootView = std::move(root);
        }
        outHandle = reply.m_BitmapHandle;
        inOutFramebuffer = reply.m_Framebuffer;
        inOutBytesPerRow = reply.m_BytesPerRow;
        return true;
    }
    PERROR_CATCH_SET_ERRNO(false);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PApplication::DeleteBitmap(handle_id bitmapHandle)
{
    assert(!IsRunning() || GetMutex().IsLocked());
    if (m_ServerHandle != INVALID_HANDLE)
    {
        try {
            Post<ASDeleteBitmap>(bitmapHandle);
        }
        PERROR_CATCH([](PErrorCode error)
        {
            p_system_log<PLogSeverity::ERROR>(LogCategoryGUITK, "Application resource release failed: {}", p_strerror(error));
        });
    }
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
    if (m_ServerHandle != INVALID_HANDLE)
    {
        try {
            Post<ASDeleteImage>(imageID);
        }
        PERROR_CATCH([](PErrorCode error)
        {
            p_system_log<PLogSeverity::ERROR>(LogCategoryGUITK, "Application resource release failed: {}", p_strerror(error));
        });
    }
    m_AllocatedImageIDs.erase(imageID);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

Ptr<const PFont> PApplication::GetStandardFont(PFontID font)
{
    assert(!IsRunning() || GetMutex().IsLocked());

    const size_t index = std::to_underlying(font);

    if (index >= m_StandardFonts.size()) {
        PERROR_THROW_CODE(PErrorCode::INVAL);
    }
    Ptr<const PFont>& standardFont = m_StandardFonts[index];

    if (standardFont == nullptr) {
        standardFont = ptr_new<PFont>(font, this);
    }
    return standardFont;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

std::vector<PFontFamilyInfo> PApplication::GetFontFamilies()
{
    assert(!IsRunning() || GetMutex().IsLocked());

    if (m_ServerHandle == INVALID_HANDLE) {
        PERROR_THROW_CODE(PErrorCode::NOENT);
    }

    std::vector<PFontFamilyInfo>    families;
    size_t                          firstFace = 0;
    do
    {
        SendImmediate<ASGetFontFamilies>(firstFace);
        MsgGetFontFamiliesReply reply;
        ReceiveReply(ASGetFontFamiliesReply::HandlerID, &reply);
        PERROR_ERRORCODE_THROW_ON_FAIL(reply.Error);
        firstFace = reply.NextFace;
        std::move(reply).AppendTo(families);
    } while (firstFace != 0);
    return families;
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
    if (PAppserverInvoker<ASCreateFont>::GetSize(description) > PAPPSERVER_MSG_PAYLOAD_SIZE) {
        PERROR_THROW_CODE(PErrorCode::OVERFLOW);
    }
    SendImmediate<ASCreateFont>(description);
    MsgCreateFontReply reply;
    ReceiveReply(ASCreateFontReply::HandlerID, &reply);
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
    if (m_ServerHandle != INVALID_HANDLE)
    {
        try {
            Post<ASDeleteFont>(fontHandle);
        }
        PERROR_CATCH([](PErrorCode error)
        {
            p_system_log<PLogSeverity::ERROR>(LogCategoryGUITK, "Application resource release failed: {}", p_strerror(error));
        });
    }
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

void PApplication::LayoutViews()
{
    static constexpr size_t MAX_LAYOUT_PASSES = 100;

    assert(!IsRunning() || GetMutex().IsLocked());

    if (m_ViewsNeedingLayout.empty() || m_ActiveLayout != nullptr) {
        return;
    }
    LayoutBatch batch;

    m_ActiveLayout = &batch;
    PScopeExit  finish([this] { m_ActiveLayout = nullptr; });
    PScopeFail  restore([this, &batch] { m_ViewsNeedingLayout.merge(batch.Pending); });

    for (size_t pass = 0; pass < MAX_LAYOUT_PASSES && !m_ViewsNeedingLayout.empty(); ++pass)
    {
        batch.Pass = pass + 1;
        batch.Pending.swap(m_ViewsNeedingLayout);

        while (!batch.Pending.empty())
        {
            auto                entry   = batch.Pending.extract(batch.Pending.begin());
            const Ptr<PView>    view    = entry.value();

            // Layout can detach views, cancelling both pending work and completion notifications.
            batch.Updated.insert(batch.Updated.end(), std::move(entry));
            view->m_IsLayoutPending = false;
            batch.CurrentLevel = view->m_Level;
            view->RefreshLayout();
        }
    }
    if (!m_ViewsNeedingLayout.empty())
    {
        const LayoutQueue unresolvedViews = std::exchange(m_ViewsNeedingLayout, {});

        // Accept the current frames so the next InvalidateLayout() can queue these views again.
        for (const Ptr<PView>& view : unresolvedViews)
        {
            view->m_IsLayoutPending = false;
            view->m_IsLayoutValid = true;
        }
        PString viewNames;

        for (const Ptr<PView>& view : unresolvedViews)
        {
            if (!viewNames.empty()) {
                viewNames += ", ";
            }
            viewNames += PString::format_string("'{}' ({})", view->GetName(), view->GetHandle());
        }
        p_system_log<PLogSeverity::ERROR>(
            LogCategoryGUITK,
            "Layout did not converge after {} passes. Unresolved views ({}): {}",
            MAX_LAYOUT_PASSES,
            unresolvedViews.size(),
            viewNames);
    }
    // Pass zero distinguishes completion callbacks from layout passes.
    batch.Pass = 0;

    while (!batch.Updated.empty())
    {
        auto entry = batch.Updated.extract(batch.Updated.begin());

        entry.value()->OnLayoutUpdated();
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PApplication::Flush()
{
    assert(!IsRunning() || GetMutex().IsLocked());
    if (m_FlushPending || m_ViewIDs.NeedsBarrier())
    {
        if (m_ViewIDs.NeedsBarrier())
        {
            SendImmediate<ASFlushWithViewIDBarrier>();
            m_ViewIDs.BeginBarrier();
        }
        else
        {
            SendImmediate<ASFlush>();
        }
        m_FlushPending = false;
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PApplication::Sync()
{
    assert(!IsRunning() || GetMutex().IsLocked());
    if (m_ViewIDs.NeedsBarrier())
    {
        SendImmediate<ASSyncWithViewIDBarrier>();
        m_ViewIDs.BeginBarrier();
    }
    else
    {
        SendImmediate<ASSync>();
    }
    ReceiveReply(ASSyncReply::HandlerID);
    m_FlushPending = false;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PApplication::WaitForEvents(TimeValNanos deadline)
{
    if (m_PendingPointerEvents.empty() && m_ViewsNeedingLayout.empty())
    {
        uint8_t readyFlags = 0;
        GetWaitGroup().WaitDeadline(GetMutex(), deadline, &readyFlags, sizeof(readyFlags));
        m_ServerEventsReady = (readyFlags & (0x01 << FIRST_USER_WAIT_OBJECT_INDEX)) != 0;
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PApplication::RegisterWindowManager()
{
    SendImmediate<ASRegisterWindowManager>();
    ReceiveReply(ASRegisterWindowManagerReply::HandlerID);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PApplication::AttachWindowProxy(Ptr<PView> parent, Ptr<PView> proxy, PViewID windowID)
{
    parent->AddChild(proxy);
    PScopeFail detach([this, &proxy]() { proxy->RemoveThis(); RemoveView(proxy); });

    const PViewID id = m_ViewIDs.Allocate(ptr_raw_pointer_cast(proxy));
    PScopeFail release([this, id]() { m_ViewIDs.Release(id); });

    Post<ASViewAddChild>(INVALID_INDEX, parent->GetServerHandle(), windowID, id);
    proxy->SetServerHandle(id);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PApplication::PointerPath::PointerPath(PView& target) : Views(target.BuildPointerEventPath())
{
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

bool PApplication::PointerPath::MatchesHierarchy() const
{
    for (size_t i = 1; i < Views.size(); ++i)
    {
        if (Views[i - 1]->m_Parent != Views[i]) {
            return false;
        }
    }
    return Views.back()->m_Parent == nullptr;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

bool PApplication::LayoutOrder::operator()(const Ptr<PView>& lhs, const Ptr<PView>& rhs) const noexcept
{
    return (lhs->m_Level != rhs->m_Level) ? lhs->m_Level < rhs->m_Level : lhs < rhs;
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

void PApplication::DetachView(Ptr<PView> view, bool detachChildren, bool failed)
{
    assert(!IsRunning() || GetMutex().IsLocked());

    view->m_ServerCreationFailed = failed;

    if (view->m_ServerHandle != INVALID_HANDLE)
    {
        m_ViewIDs.Release(view->m_ServerHandle);
        view->SetServerHandle(INVALID_HANDLE);
    }
    RemoveViewFromPointerState(view);
    if (view == m_KeyboardFocusView) {
        m_KeyboardFocusView = nullptr;
        view->OnKeyboardFocusChanged(false);
    }
    if (detachChildren)
    {
        for (Ptr<PView> child : *view)
        {
            DetachView(child, true, failed);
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
        const Ptr<const PointerPath>& path = pointerState.EffectivePath;
        if (pointerState.DeliveryRootView == view || (path != nullptr && std::ranges::find(path->Views, view) != path->Views.end()))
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

PApplication::GUIStyleSelection PApplication::ConnectToServer()
{
    const pid_t processID       = getpid();
    PString     directoryPath   = PString::format_string("{}/{}", PAppserverTransport::DIRECTORY_PATH, processID);
    if (mkdir(directoryPath.c_str(), S_IRWXU) < 0) {
        PERROR_THROW_CODE(PErrorCode(errno));
    }
    m_FIFODirectoryPath = std::move(directoryPath);
    m_FIFODirectory = open(m_FIFODirectoryPath.c_str(), O_RDONLY | O_CLOEXEC);
    if (m_FIFODirectory < 0) {
        PERROR_THROW_CODE(PErrorCode(errno));
    }

    std::array<int, FIFO_NAMES.size()> keepalives;
    keepalives.fill(-1);
    PScopeExit closeKeepalives([&keepalives]()
    {
        for (int descriptor : keepalives)
        {
            if (descriptor >= 0) {
                close(descriptor);
            }
        }
    });
    for (size_t i = 0; i < FIFO_NAMES.size(); ++i)
    {
        if (mkfifoat(m_FIFODirectory, FIFO_NAMES[i], S_IRUSR | S_IWUSR) < 0) {
            PERROR_THROW_CODE(PErrorCode(errno));
        }
        ++m_CreatedFIFOCount;
        keepalives[i] = openat(m_FIFODirectory, FIFO_NAMES[i], O_RDWR | O_NONBLOCK | O_NOSIGPIPE | O_CLOEXEC);
        if (keepalives[i] < 0) {
            PERROR_THROW_CODE(PErrorCode(errno));
        }
    }
    m_RequestDescriptor = openat(m_FIFODirectory, PAppserverTransport::REQUEST_FIFO_NAME, O_WRONLY | O_NONBLOCK | O_NOSIGPIPE | O_CLOEXEC);
    if (m_RequestDescriptor < 0) {
        PERROR_THROW_CODE(PErrorCode(errno));
    }
    m_ReplyDescriptor = openat(m_FIFODirectory, PAppserverTransport::REPLY_FIFO_NAME, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
    if (m_ReplyDescriptor < 0) {
        PERROR_THROW_CODE(PErrorCode(errno));
    }
    m_EventDescriptor = openat(m_FIFODirectory, PAppserverTransport::EVENT_FIFO_NAME, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
    if (m_EventDescriptor < 0) {
        PERROR_THROW_CODE(PErrorCode(errno));
    }
    if (!m_ReplyWaitGroup.AddFile(m_ReplyDescriptor)) {
        PERROR_THROW_CODE(PErrorCode(errno));
    }
    if (!GetWaitGroup().AddFile(m_EventDescriptor)) {
        PERROR_THROW_CODE(PErrorCode(errno));
    }
    m_EventWaitRegistered = true;
    PublishRegistration(processID);

    GUIStyleSelection reply;
    ReceiveReply(ASRegisterApplicationReply::HandlerID, &reply);
    if (m_ServerHandle == INVALID_HANDLE) {
        PERROR_THROW_CODE(PErrorCode::INVAL);
    }
    const int requestFlags = fcntl(m_RequestDescriptor, F_GETFL);
    if (requestFlags < 0 || fcntl(m_RequestDescriptor, F_SETFL, requestFlags & ~O_NONBLOCK) < 0) {
        PERROR_THROW_CODE(PErrorCode(errno));
    }
    return reply;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PApplication::PublishRegistration(pid_t processID)
{
    const size_t    argumentSize    = PAppserverInvoker<ASRegisterApplication>::GetSize(processID, GetName());
    const size_t    messageSize     = sizeof(AppserverMessage) + argumentSize;
    
    if (messageSize > PIPE_BUF) {
        PERROR_THROW_CODE(PErrorCode::OVERFLOW);
    }
    
    alignas(std::max_align_t) uint8_t   buffer[messageSize];
    AppserverMessage&                   message = *reinterpret_cast<AppserverMessage*>(buffer);

    message = {uint32_t(messageSize), ASRegisterApplication::HandlerID};

    PAppserverInvoker<ASRegisterApplication> invoker;
    
    invoker(&message + 1, argumentSize, processID, GetName());

    const int descriptor = open(PAppserverTransport::REGISTRATION_PATH, O_WRONLY | O_NONBLOCK | O_NOSIGPIPE | O_CLOEXEC);
    
    if (descriptor < 0) {
        PERROR_THROW_CODE(PErrorCode(errno));
    }

    PScopeExit          closeRegistration([descriptor]() { close(descriptor); });
    PObjectWaitGroup    waitGroup("appserver_registration");

    if (!waitGroup.AddFile(descriptor, ObjectWaitMode::Write)) {
        PERROR_THROW_CODE(PErrorCode(errno));
    }
    
    for (;;)
    {
        const ssize_t written = write(descriptor, buffer, sizeof(buffer));
        if (written >= 0)
        {
            // One atomic write keeps registrations from concurrent clients separate.
            assert(size_t(written) == sizeof(buffer));
            break;
        }
        if (errno == EAGAIN)
        {
            if (!waitGroup.Wait() && errno != EINTR) {
                PERROR_THROW_CODE(PErrorCode(errno));
            }
        }
        else if (errno != EINTR)
        {
            PERROR_THROW_CODE(PErrorCode(errno));
        }
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void* PApplication::AllocMessageBuffer(int32_t messageID, size_t size)
{
    assert(!IsRunning() || GetMutex().IsLocked());
    size += sizeof(AppserverMessage);
    if (size > PAPPSERVER_MSG_BUFFER_SIZE) {
        PERROR_THROW_CODE(PErrorCode::OVERFLOW);
    }
    if (m_UsedSendBufferSize + size > PAPPSERVER_MSG_BUFFER_SIZE) {
        WriteServerMessage();
    }
    AppserverMessage* message = reinterpret_cast<AppserverMessage*>(m_SendBuffer + m_UsedSendBufferSize);
    m_UsedSendBufferSize += size;
    message->Code = messageID;
    message->Length = uint32_t(size);
    return message + 1;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PApplication::WriteServerMessage(std::span<const uint8_t> message)
{
    // A FIFO write error can hide transmitted bytes, so it terminates the stream.
    PScopeFail connectionGuard([this]() { CloseServerConnection(); });

    iovec               segments[] =
    {
        {m_SendBuffer, m_UsedSendBufferSize},
        {const_cast<uint8_t*>(message.data()), message.size()}
    };
    std::span<iovec>    remaining(segments);
    if (remaining.front().iov_len == 0) {
        remaining = remaining.subspan(1);
    }
    if (remaining.back().iov_len == 0) {
        remaining = remaining.first(remaining.size() - 1);
    }
    while (!remaining.empty())
    {
        const ssize_t written = writev(m_RequestDescriptor, remaining.data(), int(remaining.size()));

        if (written > 0)
        {
            size_t consumed = size_t(written);

            while (!remaining.empty() && consumed >= remaining.front().iov_len)
            {
                consumed -= remaining.front().iov_len;
                remaining = remaining.subspan(1);
            }
            if (consumed != 0)
            {
                remaining.front().iov_base = static_cast<uint8_t*>(remaining.front().iov_base) + consumed;
                remaining.front().iov_len -= consumed;
            }
        }
        else if (written == 0)
        {
            PERROR_THROW_CODE(PErrorCode::IO);
        }
        else
        {
            PERROR_THROW_CODE(PErrorCode(errno));
        }
    }
    m_UsedSendBufferSize = 0;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PApplication::ReceiveReply(int32_t expectedCode, void* reply)
{
    PScopeFail connectionGuard([this]() { CloseServerConnection(); });
    while (!m_ReplyReader.ReadMessage(m_ReplyDescriptor))
    {
        if (!m_ReplyWaitGroup.Wait() && errno != EINTR) {
            PERROR_THROW_CODE(PErrorCode(errno));
        }
    }
    const AppserverMessage& message = m_ReplyReader.GetMessage();
    if (message.Code != expectedCode) {
        PERROR_THROW_CODE(PErrorCode::INVAL);
    }
    m_ReplyDestination = reply;
    PScopeExit replyGuard([this]() { m_ReplyDestination = nullptr; });
    m_ReplyDispatcher.Dispatch(message.Code, &message + 1, message.Length - sizeof(message), nullptr, 0);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PApplication::HandleRegistrationReply(handler_id serverHandle, const PString& style, const PString& variant)
{
    m_ServerHandle = serverHandle;
    GUIStyleSelection& reply = *static_cast<GUIStyleSelection*>(m_ReplyDestination);
    reply.Name = style;
    reply.Variant = variant;
}

void PApplication::HandleFontFamiliesReply(MsgGetFontFamiliesReply& reply)
{
    // The dispatcher owns the decoded page only until this callback returns.
    *static_cast<MsgGetFontFamiliesReply*>(m_ReplyDestination) = std::move(reply);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PApplication::CloseServerConnection()
{
    m_ReplyWaitGroup.Clear();
    if (m_EventWaitRegistered)
    {
        GetWaitGroup().RemoveFile(m_EventDescriptor);
        m_EventWaitRegistered = false;
    }
    if (m_RequestDescriptor >= 0)
    {
        close(m_RequestDescriptor);
        m_RequestDescriptor = -1;
    }
    if (m_ReplyDescriptor >= 0)
    {
        close(m_ReplyDescriptor);
        m_ReplyDescriptor = -1;
    }
    if (m_EventDescriptor >= 0)
    {
        close(m_EventDescriptor);
        m_EventDescriptor = -1;
    }
    m_ServerHandle = INVALID_HANDLE;
    m_UsedSendBufferSize = 0;
    m_FlushPending = false;
    m_ServerEventsReady = false;
    m_ReplyReader.Reset();
    m_EventReader.Reset();
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PApplication::RemoveServerFIFOs()
{
    if (m_FIFODirectory >= 0)
    {
        for (size_t i = 0; i < m_CreatedFIFOCount; ++i) {
            unlinkat(m_FIFODirectory, FIFO_NAMES[i], 0);
        }
        m_CreatedFIFOCount = 0;
        close(m_FIFODirectory);
        m_FIFODirectory = -1;
    }
    if (!m_FIFODirectoryPath.empty())
    {
        rmdir(m_FIFODirectoryPath.c_str());
        m_FIFODirectoryPath.clear();
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PFontTextMetrics PApplication::MeasureFontChunk(handle_id fontHandle, std::string_view text, float width, bool includeLast, uint32_t& previousGlyph)
{
    const PString chunk(text.data(), text.size());
    SendImmediate<ASMeasureFont>(fontHandle, chunk, width, includeLast, previousGlyph);
    MsgMeasureFontReply reply;
    ReceiveReply(ASMeasureFontReply::HandlerID, &reply);
    PERROR_ERRORCODE_THROW_ON_FAIL(reply.Error);
    previousGlyph = reply.PreviousGlyph;
    return reply.Metrics;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PApplication::CreateServerView(Ptr<PView> view, PViewID parentHandle, PViewDockType dockType, size_t index)
{
    assert(!IsRunning() || GetMutex().IsLocked());

    if (view->GetApplication() != this) {
        PERROR_THROW_CODE_WHAT(PErrorCode::INVAL, "View belongs to another application");
    }
    PViewFullState state = view->GetFullState();

    PRegion         separateDrawingRegion;
    PRegion         separateShapeRegion;
    bool            sendDrawingRegionSeparately = false;
    bool            sendShapeRegionSeparately   = false;
    size_t          createMessageSize           = PAppserverInvoker<ASCreateView>::GetSize(INVALID_HANDLE, parentHandle, dockType, index, state);

    if (createMessageSize > PAPPSERVER_MSG_PAYLOAD_SIZE && state.HasDrawingRegion)
    {
        separateDrawingRegion.Swap(state.DrawingRegion);
        state.HasDrawingRegion = false;
        sendDrawingRegionSeparately = true;
        createMessageSize = PAppserverInvoker<ASCreateView>::GetSize(INVALID_HANDLE, parentHandle, dockType, index, state);
    }
    if (createMessageSize > PAPPSERVER_MSG_PAYLOAD_SIZE && state.HasShapeRegion)
    {
        separateShapeRegion.Swap(state.ShapeRegion);
        state.HasShapeRegion = false;
        sendShapeRegionSeparately = true;
        createMessageSize = PAppserverInvoker<ASCreateView>::GetSize(INVALID_HANDLE, parentHandle, dockType, index, state);
    }
    // Check all messages before creating a view that cannot receive its state.
    if (createMessageSize > PAPPSERVER_MSG_PAYLOAD_SIZE
        || (sendDrawingRegionSeparately
            && PAppserverInvoker<ASViewSetDrawRegion>::GetSize(INVALID_HANDLE, true, separateDrawingRegion) > PAPPSERVER_MSG_PAYLOAD_SIZE)
        || (sendShapeRegionSeparately
            && PAppserverInvoker<ASViewSetShapeRegion>::GetSize(INVALID_HANDLE, true, separateShapeRegion) > PAPPSERVER_MSG_PAYLOAD_SIZE)) {
        PERROR_THROW_CODE(PErrorCode::OVERFLOW);
    }
    const PViewID   id = m_ViewIDs.Allocate(ptr_raw_pointer_cast(view));
    PScopeFail      release([this, id]() { m_ViewIDs.Release(id); });

    Post<ASCreateView>(id, parentHandle, dockType, index, state);
    view->SetServerHandle(id);
    release.release();

    if (sendDrawingRegionSeparately) {
        Post<ASViewSetDrawRegion>(id, true, separateDrawingRegion);
    }
    if (sendShapeRegionSeparately) {
        Post<ASViewSetShapeRegion>(id, true, separateShapeRegion);
    }
    if (dockType == PViewDockType::RootLevelView) {
        view->HandleScreenPositionChanged(state.Frame.TopLeft());
    }
    InvalidatePointerPaths();
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PApplication::HandleViewCreationFailed(PViewID id, PErrorCode)
{
    // The server logs the original error, even if this attachment is gone.
    Ptr<PView> view = FindView(id);

    if (view != nullptr)
    {
        DetachView(view, true, true);
        InvalidatePointerPaths();
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PApplication::HandleViewIDBarrierReached()
{
    // Idle calls Flush even if the next batch was sent before this event.
    m_ViewIDs.EndBarrier();
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PApplication::RegisterViewForLayout(Ptr<PView> view, bool recursive)
{
    assert(!IsRunning() || GetMutex().IsLocked());

    if (!view->m_IsLayoutValid && !view->m_IsLayoutPending)
    {
        // A resize can invalidate a parent of a view still waiting in this pass.
        // Only advance to deeper levels so a view cannot run twice in one pass.
        if (m_ActiveLayout != nullptr && m_ActiveLayout->Pass != 0 && view->m_Level > m_ActiveLayout->CurrentLevel) {
            m_ActiveLayout->Pending.insert(view);
        } else {
            m_ViewsNeedingLayout.insert(view);
        }
        view->m_IsLayoutPending = true;

        if (m_ActiveLayout == nullptr && m_ViewsNeedingLayout.size() == 1) {
            WakeupLooper();
        }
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
        && iterator->second.EffectivePath == nullptr && iterator->second.Capture.View == nullptr) {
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

    if (view == nullptr || view->m_ServerCreationFailed) {
        return false;
    }
    Ptr<PView> rootView = view->GetRoot();
    if (rootView == nullptr || rootView->m_IsBitmapRoot || rootView->m_ServerHandle == INVALID_HANDLE) {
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

void PApplication::HandlePaint(PViewID viewHandle, const PRect& updateRect)
{
    LayoutViews();

    Ptr<PView> view = FindView(viewHandle);

    if (view != nullptr) {
        view->HandlePaint(updateRect);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PApplication::HandleViewFrameChanged(PViewID viewHandle, const PRect& frame)
{
    Ptr<PView> view = FindView(viewHandle);

    if (view != nullptr) {
        view->HandleFrameChanged(frame);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PApplication::HandleViewScreenPositionChanged(PViewID viewHandle, const PPoint& screenPosition)
{
    Ptr<PView> view = FindView(viewHandle);

    if (view != nullptr) {
        view->HandleScreenPositionChanged(screenPosition);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PApplication::HandleViewFocusChanged(PViewID viewHandle, bool hasFocus)
{
    Ptr<PView> view = FindView(viewHandle);

    if (view != nullptr) {
        SetKeyboardFocus(view, hasFocus, false);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PApplication::HandleKeyboardEvent(PViewID viewHandle, const PKeyEvent& keyEvent, const PString& text)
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
    const bool  followSystem    = !m_ActiveGUIStyle.Name.empty();
    PErrorCode  error           = PErrorCode::Success;
    try
    {
        m_SystemGUIStyle = {style, variant};
        if (followSystem) {
            SetGUIStyle(nullptr);
        }
    }
    PERROR_CATCH([&error](PErrorCode result) { error = result; });
    if (error != PErrorCode::Success) {
        p_system_log<PLogSeverity::ERROR>(LogCategoryGUITK, "Unable to apply GUI style '{}' / '{}': {}", style, variant, strerror(std::to_underlying(error)));
    }
    if (followSystem) {
        SignalGUIStyleChanged(error, style, variant);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PApplication::HandlePointerEvent(
    PViewID viewHandle,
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
    PViewID viewHandle,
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
    PViewID rootViewHandle,
    PPointerCaptureID captureID,
    const PPointerEvent& pointerEvent)
{
    assert(!IsRunning() || GetMutex().IsLocked());

    LayoutViews();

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

    PointerState&   pointerState    = pointerIterator->second;
    Ptr<PView>      captureView     = ptr_tmp_cast(pointerState.Capture.View);
    Ptr<PView>      rootView        = FindView(rootViewHandle);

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
    PViewID                     rootViewHandle,
    const PPointerEvent&        pointerEvent,
    PPointerRootViewUpdateType  updateType)
{
    assert(!IsRunning() || GetMutex().IsLocked());

    switch (updateType)
    {
        case PPointerRootViewUpdateType::Reevaluate:
        {
            LayoutViews();

            Ptr<PView> rootView = FindView(rootViewHandle);

            if (rootView != nullptr) {
                UpdateEffectivePointerPath(rootView, pointerEvent);
            }
            break;
        }
        case PPointerRootViewUpdateType::Exited:
        {
            const auto      iterator    = m_PointerStateMap.find(pointerEvent.PointerID);
            PView*          root        = m_ViewIDs.Find(rootViewHandle);

            if (root != nullptr && iterator != m_PointerStateMap.end() && iterator->second.DeliveryRootView == root) {
                ClearEffectivePointerPath(pointerEvent.PointerID, pointerEvent);
            }
            break;
        }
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

Ptr<const PApplication::PointerPath> PApplication::UpdateEffectivePointerPath(Ptr<PView> deliveryRootView, const PPointerEvent& pointerEvent)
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

    if (targetView == nullptr && pointerState.EffectivePath == nullptr) {
        return nullptr;
    }
    if (pointerState.EffectivePath != nullptr && pointerState.EffectivePath->Views.front() == targetView && pointerState.EffectivePath->MatchesHierarchy()) {
        return pointerState.EffectivePath;
    }

    // Boundary handlers can change capture and replace the effective path during dispatch.
    const Ptr<const PointerPath>    targetPath      = (targetView != nullptr) ? ptr_new<PointerPath>(*targetView) : nullptr;
    const Ptr<const PointerPath>    previousPath    = std::exchange(pointerState.EffectivePath, targetPath);

    PView::DispatchPointerBoundaryEvents(
        pointerEvent,
        (previousPath != nullptr) ? previousPath->Views : PView::PointerEventPathSpan{},
        (targetPath != nullptr) ? targetPath->Views : PView::PointerEventPathSpan{});

    // Deliver the event to the original target through its current ancestors.
    if (targetPath != nullptr && !targetPath->MatchesHierarchy()) {
        return ptr_new<PointerPath>(*targetView);
    }
    return targetPath;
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
        const Ptr<const PointerPath> previousPath = std::move(iterator->second.EffectivePath);
        iterator->second.DeliveryRootView = nullptr;
        if (previousPath != nullptr) {
            PView::DispatchPointerBoundaryEvents(pointerEvent, previousPath->Views, {});
        }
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
