// This file is part of PadOS.
//
// Copyright (c) 2018-2026 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////
// Created: 28.03.2018 20:48:35

#include <cassert>
#include <limits>
#include <string_view>

#include <string.h>

#include <sys/syslimits.h>
#include <unistd.h>

#include <ApplicationServer/ApplicationServer.h>
#include <ApplicationServer/DisplayDriver.h>
#include <ApplicationServer/Fonts/ServerFontInstance.h>
#include <ApplicationServer/Protocol.h>
#include <ApplicationServer/ServerBitmap.h>
#include <System/ExceptionHandling.h>
#include <System/Platform.h>
#include <Utils/Utils.h>

#include "RenderTarget.h"
#include "ServerApplication.h"

handle_id ServerApplication::s_NextFontHandle = 1;

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

ServerApplication::ServerApplication(
    ApplicationServer* server,
    const PString& name,
    int requestFileDescriptor,
    int replyFileDescriptor,
    int eventFileDescriptor)
    : PEventHandler(name)
    , m_Server(server)
    , m_RequestDescriptor(requestFileDescriptor)
    , m_ReplyDescriptor(replyFileDescriptor)
    , m_EventDescriptor(eventFileDescriptor)
{
    RegisterCommand<ASUnregisterApplication, &ServerApplication::SlotUnregisterApplication>();
    RegisterCommand<ASRegisterWindowManager, &ServerApplication::SlotRegisterWindowManager>();
    RegisterCommand<ASVirtualKeyboardEvent, &ServerApplication::SlotVirtualKeyboardEvent>();
    RegisterCommand<ASGetKeyboardLayouts, &ServerApplication::SlotGetKeyboardLayouts>();
    RegisterCommand<ASGetKeyboardConfiguration, &ServerApplication::SlotGetKeyboardConfiguration>();
    RegisterCommand<ASSetKeyboardConfiguration, &ServerApplication::SlotSetKeyboardConfiguration>();
    RegisterCommand<ASGetGUIStyles, &ServerApplication::SlotGetGUIStyles>();
    RegisterCommand<ASGetGUIStyleConfiguration, &ServerApplication::SlotGetGUIStyleConfiguration>();
    RegisterCommand<ASSetGUIStyleConfiguration, &ServerApplication::SlotSetGUIStyleConfiguration>();

    RegisterCommand<ASFlush, &ServerApplication::SlotFlush>();
    RegisterCommand<ASSync, &ServerApplication::SlotSync>();
    RegisterCommand<ASFlushWithViewIDBarrier, &ServerApplication::SlotFlushWithViewIDBarrier>();
    RegisterCommand<ASSyncWithViewIDBarrier, &ServerApplication::SlotSyncWithViewIDBarrier>();
    RegisterCommand<ASWindowManagerViewReleased, &ServerApplication::SlotWindowManagerViewReleased>();
    RegisterCommand<ASCreateView, &ServerApplication::SlotCreateView>();
    RegisterCommand<ASDeleteView, &ServerApplication::SlotDeleteView>();
    RegisterCommand<ASSetPointerCapture, &ServerApplication::SlotSetPointerCapture>();
    RegisterCommand<ASReleasePointerCapture, &ServerApplication::SlotReleasePointerCapture>();
    RegisterCommand<ASSetKeyboardFocus, &ServerApplication::SlotSetKeyboardFocus>();
    RegisterCommand<ASCreateBitmap, &ServerApplication::SlotCreateBitmap>();
    RegisterCommand<ASLoadBitmap, &ServerApplication::SlotLoadBitmap>();
    RegisterCommand<ASDeleteBitmap, &ServerApplication::SlotDeleteBitmap>();
    RegisterCommand<ASDefineImage, &ServerApplication::SlotDefineImage>();
    RegisterCommand<ASDeleteImage, &ServerApplication::SlotDeleteImage>();
    RegisterCommand<ASGetFontFamilies, &ServerApplication::SlotGetFontFamilies>();
    RegisterCommand<ASCreateFont, &ServerApplication::SlotCreateFont>();
    RegisterCommand<ASDeleteFont, &ServerApplication::SlotDeleteFont>();
    RegisterCommand<ASMeasureFont, &ServerApplication::SlotMeasureFont>();
    RegisterCommand<ASPushMouseCursor, &ServerApplication::SlotPushMouseCursor>();
    RegisterCommand<ASPopMouseCursor, &ServerApplication::SlotPopMouseCursor>();
    RegisterCommand<ASViewSetFrame, &ServerApplication::SlotViewSetFrame>();
    RegisterCommand<ASViewSetFlags, &ServerApplication::SlotViewSetFlags>();
    RegisterCommand<ASViewInvalidate, &ServerApplication::SlotViewInvalidate>();
    RegisterCommand<ASViewInvalidateFull, &ServerApplication::SlotViewInvalidateFull>();
    RegisterCommand<ASViewAddChild, &ServerApplication::SlotViewAddChild>();
    RegisterCommand<ASViewSetDrawRegion, &ServerApplication::SlotViewSetDrawRegion>();
    RegisterCommand<ASViewSetShapeRegion, &ServerApplication::SlotViewSetShapeRegion>();
    RegisterCommand<ASViewToggleDepth, &ServerApplication::SlotViewToggleDepth>();
    RegisterCommand<ASViewBeginUpdate, &ServerApplication::SlotViewBeginUpdate>();
    RegisterCommand<ASViewEndUpdate, &ServerApplication::SlotViewEndUpdate>();
    RegisterCommand<ASViewShow, &ServerApplication::SlotViewShow>();
    RegisterCommand<ASViewSetHitMode, &ServerApplication::SlotViewSetHitMode>();
    RegisterCommand<ASViewSetFgColor, &ServerApplication::SlotViewSetFgColor>();
    RegisterCommand<ASViewSetBrush, &ServerApplication::SlotViewSetBrush>();
    RegisterCommand<ASViewSetBrushOrigin, &ServerApplication::SlotViewSetBrushOrigin>();
    RegisterCommand<ASViewSetBackgroundBrush, &ServerApplication::SlotViewSetBackgroundBrush>();
    RegisterCommand<ASViewSetBackgroundBrushOrigin, &ServerApplication::SlotViewSetBackgroundBrushOrigin>();
    RegisterCommand<ASViewSetColorTransform, &ServerApplication::SlotViewSetColorTransform>();
    RegisterCommand<ASViewSetDrawingBrushColorTransform, &ServerApplication::SlotViewSetDrawingBrushColorTransform>();
    RegisterCommand<ASViewSetBackgroundColorTransform, &ServerApplication::SlotViewSetBackgroundColorTransform>();
    RegisterCommand<ASViewEraseRect, &ServerApplication::SlotViewEraseRect>();
    RegisterCommand<ASViewSetFocusKeyboardMode, &ServerApplication::SlotViewSetFocusKeyboardMode>();
    RegisterCommand<ASViewSetDrawingMode, &ServerApplication::SlotViewSetDrawingMode>();
    RegisterCommand<ASViewSetFont, &ServerApplication::SlotViewSetFont>();
    RegisterCommand<ASViewSetPenWidth, &ServerApplication::SlotViewSetPenWidth>();
    RegisterCommand<ASViewSetCapStyle, &ServerApplication::SlotViewSetCapStyle>();
    RegisterCommand<ASViewSetJointStyle, &ServerApplication::SlotViewSetJointStyle>();
    RegisterCommand<ASViewSetMiterLimit, &ServerApplication::SlotViewSetMiterLimit>();
    RegisterCommand<ASViewSetDashPattern, &ServerApplication::SlotViewSetDashPattern>();
    RegisterCommand<ASViewSetDashOffset, &ServerApplication::SlotViewSetDashOffset>();
    RegisterCommand<ASViewBeginPolyline, &ServerApplication::SlotViewBeginPolyline>();
    RegisterCommand<ASViewAddPolylinePoint, &ServerApplication::SlotViewAddPolylinePoint>();
    RegisterCommand<ASViewEndPolyline, &ServerApplication::SlotViewEndPolyline>();
    RegisterCommand<ASViewMovePenTo, &ServerApplication::SlotViewMovePenTo>();
    RegisterCommand<ASViewDrawLine1, &ServerApplication::SlotViewDrawLine1>();
    RegisterCommand<ASViewDrawLine2, &ServerApplication::SlotViewDrawLine2>();
    RegisterCommand<ASViewDrawRect, &ServerApplication::SlotViewDrawRect>();
    RegisterCommand<ASViewFillRect, &ServerApplication::SlotViewFillRect>();
    RegisterCommand<ASViewFillRectBrush, &ServerApplication::SlotViewFillRectBrush>();
    RegisterCommand<ASViewFillRectBrushFrame, &ServerApplication::SlotViewFillRectBrushFrame>();
    RegisterCommand<ASViewFillCircle, &ServerApplication::SlotViewFillCircle>();
    RegisterCommand<ASViewDrawEllipse, &ServerApplication::SlotViewDrawEllipse>();
    RegisterCommand<ASViewDrawPie, &ServerApplication::SlotViewDrawPie>();
    RegisterCommand<ASViewFillTriangle, &ServerApplication::SlotViewFillTriangle>();
    RegisterCommand<ASViewBeginTriangles, &ServerApplication::SlotViewBeginTriangles>();
    RegisterCommand<ASViewAddTriangle, &ServerApplication::SlotViewAddTriangle>();
    RegisterCommand<ASViewEndTriangles, &ServerApplication::SlotViewEndTriangles>();
    RegisterCommand<ASViewDrawString, &ServerApplication::SlotViewDrawString>();
    RegisterCommand<ASViewDrawStringWidth, &ServerApplication::SlotViewDrawStringWidth>();
    RegisterCommand<ASViewScrollBy, &ServerApplication::SlotViewScrollBy>();
    RegisterCommand<ASViewCopyRect, &ServerApplication::SlotViewCopyRect>();
    RegisterCommand<ASViewDrawBitmap, &ServerApplication::SlotViewDrawBitmap>();
    RegisterCommand<ASViewDrawScaledBitmap, &ServerApplication::SlotViewDrawScaledBitmap>();
    RegisterCommand<ASViewDebugDraw, &ServerApplication::SlotViewDebugDraw>();
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

ServerApplication::~ServerApplication()
{
    m_Server->ServerApplicationDestructed(this);
    close(m_RequestDescriptor);
    close(m_ReplyDescriptor);
    close(m_EventDescriptor);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ServerApplication::MarkStreamReady(ObjectWaitMode mode)
{
    if (mode == ObjectWaitMode::Read) {
        m_RequestStreamReadReady = true;
    } else {
        m_EventStreamWriteReady = true;
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ServerApplication::ProcessIO()
{
    if (m_Terminal) {
        return;
    }
    if (m_EventStreamWriteReady)
    {
        m_EventStreamWriteReady = false;
        try
        {
            FlushEvents();
            if (m_PendingEvents.empty()) {
                m_Server->RemoveEventStreamWriteWait(this);
            }
        }
        PERROR_CATCH([this](PErrorCode error) { HandleTransportError(error); });
    }
    if (!m_Terminal && m_RequestStreamReadReady)
    {
        m_RequestStreamReadReady = false;
        ProcessRequests();
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ServerApplication::Disconnect() noexcept
{
    m_Terminal = true;
    m_Server->WakeupLooper();
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ServerApplication::ResetRenderTargets()
{
    for (const auto& [handle, target] : m_BitmapTargets) {
        target->HandleDisplayDriverReset();
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ServerApplication::InvalidateBrushCaches()
{
    for (const ViewSlot& slot : m_Views)
    {
        if (slot.View != nullptr && slot.View->GetOwnerApplication() == this) {
            slot.View->InvalidateBrushCaches();
        }
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ServerApplication::RemoveProxy(PServerView& view)
{
    const PViewID id = view.GetManagerHandle();

    if (id != INVALID_HANDLE)
    {
        view.SetManagerHandle(INVALID_HANDLE);
        m_Views[view_id_index(id)] = {};
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ServerApplication::RemoveViews()
{
    // An application can exit without explicitly deleting its roots.
    // Disconnect foreign windows before dismantling the manager's tree.
    if (m_IsWindowManager)
    {
        for (ViewSlot& slot : m_Views)
        {
            if (slot.View != nullptr && slot.View->GetOwnerApplication() != this)
            {
                slot.View->RemoveThis();
                slot.View->SetManagerHandle(INVALID_HANDLE);
                slot = {};
            }
        }
    }
    for (const ViewSlot& slot : m_Views)
    {
        if (slot.View != nullptr && slot.View->GetClientHandle() != INVALID_HANDLE)
        {
            const Ptr<PServerView>  view    = slot.View;
            const Ptr<PServerView>  parent  = view->GetParent();

            if (parent == nullptr || parent->GetOwnerApplication() != this) {
                DeleteView(view);
            }
        }
    }
    while (!m_BitmapTargets.empty()) {
        SlotDeleteBitmap(m_BitmapTargets.begin()->first);
    }
    m_Views.clear();
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

Ptr<PSrvBitmap> ServerApplication::GetBitmap(handle_id bitmapHandle) const
{
    auto i = m_BitmapMap.find(bitmapHandle);
    if (i != m_BitmapMap.end()) {
        return i->second;
    } else {
        return nullptr;
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PServerBrush ServerApplication::ResolveBrush(const PBrushData& data) const
{
    Ptr<PServerImage> image;
    if (data.ImageID != INVALID_IMAGE_ID)
    {
        const auto iterator = m_ImageMap.find(data.ImageID);
        if (iterator == m_ImageMap.end()) {
            PERROR_THROW_CODE(PErrorCode::INVAL);
        }
        image = iterator->second;
    }
    return PServerBrush(data, std::move(image));
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

Ptr<PServerFontInstance> ServerApplication::GetFont(handle_id fontHandle) const
{
    const auto font = m_FontMap.find(fontHandle);
    return (font != m_FontMap.end()) ? font->second : nullptr;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ServerApplication::SetPointerCapture(
    PPointerID pointerID,
    Ptr<PServerView> rootView,
    PPointerCaptureID captureID,
    PPointerCaptureRequestID requestID,
    PPointerCaptureMode mode)
{
    if (m_Server != nullptr && rootView != nullptr) {
        m_Server->SetPointerCapture(pointerID, this, rootView, captureID, requestID, mode);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ServerApplication::ReleasePointerCapture(
    PPointerID pointerID, PPointerCaptureID captureID)
{
    if (m_Server != nullptr) {
        m_Server->ReleasePointerCapture(pointerID, this, captureID);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ServerApplication::HandlePointerCaptureRequestReply(
    PPointerID pointerID,
    PPointerCaptureRequestID requestID,
    Ptr<PServerView> rootView,
    PPointerCaptureID captureID,
    const PPointerEvent& pointerEvent)
{
    const PViewID rootViewHandle = (rootView != nullptr) ? rootView->GetClientHandle() : INVALID_HANDLE;
    if (!SendEvent<ASHandlePointerCaptureRequestReply>(pointerID, requestID, rootViewHandle, captureID, pointerEvent))
    {
        p_system_log<PLogSeverity::ERROR>(
            LogCategoryAppServer,
            "ServerApplication::HandlePointerCaptureRequestReply() failed to send message: {}",
            strerror(get_last_error()));
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ServerApplication::HandlePointerCaptureLost(
    PPointerID pointerID, PPointerCaptureID captureID, PPointerCaptureLostReason reason)
{
    if (!SendEvent<ASHandlePointerCaptureLost>(pointerID, captureID, reason))
    {
        p_system_log<PLogSeverity::ERROR>(
            LogCategoryAppServer,
            "ServerApplication::HandlePointerCaptureLost() failed to send message: {}",
            strerror(get_last_error()));
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ServerApplication::ReportCreationFailure(PViewID id, const PString& name, PErrorCode error)
{
    p_system_log<PLogSeverity::ERROR>(LogCategoryAppServer, "Application '{}' failed to create view '{}' ({}): {}", GetName(), name, id, p_strerror(error));

    if (!SendEvent<ASViewCreationFailed>(id, error)) {
        Disconnect();
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PServerView* ServerApplication::FindView(PViewID id, bool allowProxy) const
{
    const uint32_t index = view_id_index(id);

    if (index >= m_Views.size()) {
        return nullptr;
    }
    const ViewSlot& slot = m_Views[index];

    if (slot.ID != id || slot.View == nullptr) {
        return nullptr;
    }
    if (!allowProxy && m_IsWindowManager && slot.View->GetOwnerApplication() != this) {
        return nullptr;
    }
    return ptr_raw_pointer_cast(slot.View);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ServerApplication::RegisterView(PViewID id, const Ptr<PServerView>& view)
{
    if (id < PViewID(PViewIDs::GenerationStep)) {
        PERROR_THROW_CODE(PErrorCode::INVAL);
    }
    const uint32_t index = view_id_index(id);

    if (index >= m_Views.size()) {
        m_Views.resize(index + 1);
    }
    ViewSlot& slot = m_Views[index];

    if (slot.View != nullptr)
    {
        Disconnect();
        PERROR_THROW_CODE(PErrorCode::EXIST);
    }
    slot = {view, id};
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ServerApplication::ReleaseTree(const Ptr<PServerView>& view)
{
    if (view->GetWindowID() != INVALID_HANDLE) {
        m_Server->UnregisterViewFromWindowManager(*view);
    }
    while (!view->GetChildList().empty())
    {
        const Ptr<PServerView> child = view->GetChildList().back();

        if (child->GetOwnerApplication() == this)
        {
            ReleaseTree(child);
        }
        else
        {
            child->RemoveThis();
            RemoveProxy(*child);
        }
    }
    const PViewID id = view->GetClientHandle();

    if (id != INVALID_HANDLE)
    {
        view->RemoveThis();
        view->SetClientHandle(INVALID_HANDLE, nullptr);
        m_Views[view_id_index(id)] = {};
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ServerApplication::DeleteView(const Ptr<PServerView>& view)
{
    PIRect                  frame   = view->GetIFrame();
    const Ptr<PServerView>  parent  = PServerView::GetOpacParent(view->GetParent(), &frame);

    ReleaseTree(view);

    if (parent != nullptr)
    {
        parent->MarkModified(frame);
        m_Server->UpdateLowestInvalidView(parent);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

bool ServerApplication::SendEventMessage(std::span<const uint8_t> message, bool barrier)
{
    // Each connection can have one barrier in flight. Keep its place in FIFO
    // order even when the ordinary event queue is full.
    if (!m_IsWindowManager && m_PendingEvents.size() >= MAX_PENDING_EVENTS + size_t(barrier))
    {
        set_last_error(EAGAIN);
        return false;
    }
    const bool wasEmpty = m_PendingEvents.empty();
    if (wasEmpty && message.size() <= PIPE_BUF)
    {
        PScopeFail disconnectOnFailure([this]() { Disconnect(); });
        ssize_t written;
        do {
            written = write(m_EventDescriptor, message.data(), message.size());
        } while (written < 0 && errno == EINTR);
        if (written >= 0)
        {
            assert(size_t(written) == message.size());
            return true;
        }
        if (errno != EAGAIN) {
            PERROR_THROW_CODE(PErrorCode(errno));
        }
    }
    // Reserve the complete event before a write that could transmit only a prefix.
    m_PendingEvents.emplace_back(message.begin(), message.end());
    PScopeFail disconnectOnFailure([this]() { Disconnect(); });
    if (wasEmpty)
    {
        FlushEvents();
        if (!m_PendingEvents.empty()) {
            m_Server->AddEventStreamWriteWait(this);
        }
    }
    return true;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ServerApplication::SendReplyMessage(std::span<const uint8_t> message)
{
    // A FIFO write error can hide transmitted bytes, so it terminates the stream.
    size_t offset = 0;
    while (offset < message.size())
    {
        const ssize_t written = write(m_ReplyDescriptor, message.data() + offset, message.size() - offset);
        if (written > 0) {
            offset += size_t(written);
        } else if (written == 0) {
            PERROR_THROW_CODE(PErrorCode::IO);
        } else {
            PERROR_THROW_CODE(PErrorCode(errno));
        }
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ServerApplication::FlushEvents()
{
    while (!m_PendingEvents.empty())
    {
        const std::vector<uint8_t>& message = m_PendingEvents.front();
        const ssize_t written = write(m_EventDescriptor, message.data() + m_EventOffset, message.size() - m_EventOffset);
        if (written > 0)
        {
            m_EventOffset += size_t(written);
            if (m_EventOffset == message.size())
            {
                m_PendingEvents.pop_front();
                m_EventOffset = 0;
            }
        }
        else if (written == 0)
        {
            PERROR_THROW_CODE(PErrorCode::IO);
        }
        else if (errno == EAGAIN)
        {
            return;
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

void ServerApplication::HandleTransportError(PErrorCode error)
{
    p_system_log<PLogSeverity::ERROR>(LogCategoryAppServer, "Application transport failed: {}", p_strerror(error));
    Disconnect();
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ServerApplication::ProcessRequests()
{
    bool readMore = true;
    while (!m_Terminal)
    {
        bool haveMessage = false;
        try {
            haveMessage = m_RequestReader.ReadMessage(m_RequestDescriptor, readMore);
        }
        PERROR_CATCH([this](PErrorCode error) { HandleTransportError(error); });
        if (!haveMessage) {
            return;
        }
        readMore = false;
        const AppserverMessage& message = m_RequestReader.GetMessage();
        ProcessMessage(message.Code, &message + 1, message.Length - sizeof(message));
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ServerApplication::SlotFlush()
{
    m_Server->UpdateRegions();
    m_Server->GetDisplayDriver()->Flush();
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ServerApplication::SlotFlushWithViewIDBarrier()
{
    SendViewIDBarrier();
    SlotFlush();
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ServerApplication::SlotSyncWithViewIDBarrier()
{
    SendViewIDBarrier();
    SlotSync();
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ServerApplication::SendViewIDBarrier()
{
    // Earlier deletes have revoked every event target. The marker follows
    // their queued events regardless of the outcome of display submission.
    if (!SendEvent<ASViewIDBarrierReached>()) {
        Disconnect();
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

handle_id ServerApplication::AllocateBitmapHandle()
{
    const handle_id firstHandle = m_NextBitmapHandle;
    do
    {
        const handle_id handle = m_NextBitmapHandle;
        m_NextBitmapHandle = (handle == std::numeric_limits<handle_id>::max()) ? 1 : handle + 1;
        if (!m_BitmapMap.contains(handle)) {
            return handle;
        }
    } while (m_NextBitmapHandle != firstHandle);
    PERROR_THROW_CODE(PErrorCode::OVERFLOW);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

handle_id ServerApplication::AllocateFontHandle()
{
    const handle_id firstHandle = s_NextFontHandle;
    do
    {
        const handle_id handle = s_NextFontHandle;
        s_NextFontHandle = (handle == std::numeric_limits<handle_id>::max()) ? 1 : handle + 1;
        if (!m_FontMap.contains(handle)) {
            return handle;
        }
    } while (s_NextFontHandle != firstHandle);
    PERROR_THROW_CODE(PErrorCode::OVERFLOW);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ServerApplication::ProcessMessage(int32_t code, const void* data, size_t length)
{
    if (!CanDeferRegionUpdate(code))
    {
        try {
            m_Server->UpdateRegions();
        }
        PERROR_CATCH([this](PErrorCode error)
        {
            p_system_log<PLogSeverity::ERROR>(LogCategoryAppServer, "Updating view regions failed: {}", p_strerror(error));
            m_Server->RecoverDisplayDriver();
        });
    }
    try
    {
        m_Dispatcher.Dispatch(code, data, length, nullptr, 0);
    }
    catch (const PRPCProtocolError& error) {
        HandleTransportError(PErrorCode(error.code().value()));
    }
    PERROR_CATCH(([this, code](PErrorCode error)
    {
        p_system_log<PLogSeverity::ERROR>(LogCategoryAppServer, "Application command {} failed: {}", code, p_strerror(error));
        m_Server->RecoverDisplayDriver();
    }));
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

bool ServerApplication::CanDeferRegionUpdate(int32_t messageCode) const
{
    switch (messageCode)
    {
        case PAppserverProtocol::FLUSH:
        case PAppserverProtocol::SYNC:
        case PAppserverProtocol::FLUSH_WITH_VIEW_ID_BARRIER:
        case PAppserverProtocol::SYNC_WITH_VIEW_ID_BARRIER:
        case PAppserverProtocol::CREATE_VIEW:
        case PAppserverProtocol::CREATE_BITMAP:
        case PAppserverProtocol::LOAD_BITMAP:
        case PAppserverProtocol::CREATE_FONT:
        case PAppserverProtocol::DELETE_FONT:
        case PAppserverProtocol::MEASURE_FONT:
        case PAppserverProtocol::VIEW_SET_FRAME:
        case PAppserverProtocol::VIEW_INVALIDATE:
        case PAppserverProtocol::VIEW_INVALIDATE_FULL:
        case PAppserverProtocol::VIEW_ADD_CHILD:
        case PAppserverProtocol::VIEW_SHOW:
        case PAppserverProtocol::VIEW_SET_DRAW_REGION:
        case PAppserverProtocol::VIEW_SET_SHAPE_REGION:
            return true;
        default:
            return false;
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ServerApplication::SlotUnregisterApplication()
{
    Disconnect();
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ServerApplication::SlotRegisterWindowManager()
{
    m_Server->RegisterWindowManager(this);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ServerApplication::SlotVirtualKeyboardEvent(const PKeyEvent& keyEvent, const PString& text)
{
    m_Server->SlotVirtualKeyboardEvent(keyEvent, text);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ServerApplication::SlotGetKeyboardLayouts(uint32_t requestID, uint32_t firstIndex)
{
    m_Server->GetKeyboardLayouts(this, requestID, firstIndex);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ServerApplication::SlotGetKeyboardConfiguration(uint32_t requestID)
{
    m_Server->GetKeyboardConfiguration(this, requestID);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ServerApplication::SlotSetKeyboardConfiguration(uint32_t requestID, const PString& layout, const PString& variant, const PString& options)
{
    m_Server->SetKeyboardConfiguration(this, requestID, layout, variant, options);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ServerApplication::SlotGetGUIStyles(uint32_t requestID, size_t firstIndex)
{
    m_Server->GetGUIStyles(this, requestID, firstIndex);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ServerApplication::SlotGetGUIStyleConfiguration(uint32_t requestID)
{
    m_Server->GetGUIStyleConfiguration(this, requestID);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ServerApplication::SlotSetGUIStyleConfiguration(uint32_t requestID, const PString& style, const PString& variant)
{
    m_Server->SetGUIStyleConfiguration(this, requestID, style, variant);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ServerApplication::SlotCreateView(PViewID id, PViewID parentHandle, PViewDockType dockType, size_t index, const PViewFullState& state)
{
    PServerView* parent = nullptr;

    if (dockType == PViewDockType::RootLevelView)
    {
        parent = ptr_raw_pointer_cast(m_Server->GetTopView());
    }
    else if (dockType == PViewDockType::ChildView)
    {
        // A rejected ancestor already reports failure for the whole branch.
        parent = FindView(parentHandle);

        if (parent == nullptr) {
            return;
        }
    }
    try {
        CreateView(id, parent, dockType, index, state);
    }
    PERROR_CATCH(([this, id, &state](PErrorCode error) { ReportCreationFailure(id, state.Name, error); }));
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ServerApplication::CreateView(PViewID id, PServerView* parent, PViewDockType dockType, size_t index, const PViewFullState& state)
{
    Ptr<PServerFontInstance> font = GetFont(state.FontHandle);

    if (font == nullptr) {
        PERROR_THROW_CODE(PErrorCode::INVAL);
    }
    PRenderTarget&      target      = (parent != nullptr) ? parent->GetRenderTarget() : m_Server->GetTopView()->GetRenderTarget();
    const PServerBrush  background  = ResolveBrush(state.BackgroundBrush);
    const PServerBrush  drawing     = ResolveBrush(state.DrawingBrush);

    Ptr<PServerView> view = ptr_new_cast(new PServerView(target, state, std::move(font), background, drawing));

    view->Invalidate(true);
    RegisterView(id, view);
    PScopeFail rollback([this, &view]() { ReleaseTree(view); });

    view->SetClientHandle(id, this);

    if (parent != nullptr)
    {
        parent->AddChild(view, index);

        PIRect                  frame   = view->GetFrame();
        const Ptr<PServerView>  opaque  = PServerView::GetOpacParent(ptr_tmp_cast(parent), &frame);

        if (opaque != nullptr)
        {
            opaque->MarkModified(frame);
            m_Server->UpdateLowestInvalidView(opaque);
        }
    }
    else
    {
        m_Server->RegisterViewWithWindowManager(*view, dockType);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ServerApplication::SlotDeleteView(PViewID clientHandle)
{
    const Ptr<PServerView> view = ptr_tmp_cast(FindView(clientHandle));

    // Structural bitmap roots are owned and released by their render target.
    if (view != nullptr && view->GetClientHandle() != INVALID_HANDLE) {
        DeleteView(view);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ServerApplication::SlotSetPointerCapture(
    PViewID rootViewHandle,
    PPointerID pointerID,
    PPointerCaptureID captureID,
    PPointerCaptureRequestID requestID,
    PPointerCaptureMode mode)
{
    const Ptr<PServerView> rootView = ptr_tmp_cast(FindView(rootViewHandle));
    if (rootView != nullptr && rootView->GetOwnerApplication() == this && rootView->IsOnScreen())
    {
        SetPointerCapture(pointerID, rootView, captureID, requestID, mode);
    }
    else
    {
        if (requestID != PInvalidPointerCaptureRequestID)
        {
            PPointerEvent invalidEvent;
            HandlePointerCaptureRequestReply(
                pointerID,
                requestID,
                nullptr,
                PInvalidPointerCaptureID,
                invalidEvent);
        }
        else if (captureID != PInvalidPointerCaptureID)
        {
            HandlePointerCaptureLost(
                pointerID, captureID, PPointerCaptureLostReason::Stolen);
        }
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ServerApplication::SlotReleasePointerCapture(
    PPointerID pointerID, PPointerCaptureID captureID)
{
    ReleasePointerCapture(pointerID, captureID);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ServerApplication::SlotSetKeyboardFocus(PViewID clientHandle, bool focus)
{
    const Ptr<PServerView> view = ptr_tmp_cast(FindView(clientHandle));
    if (view != nullptr && view->IsOnScreen()) {
        m_Server->SetKeyboardFocus(view, focus);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ServerApplication::SlotCreateBitmap(
    int32_t width,
    int32_t height,
    PEColorSpace colorSpace,
    void* raster,
    size_t bytesPerRow,
    uint32_t flags,
    PViewID rootID)
{
    MsgCreateBitmapReply reply;
    try
    {
        const bool  acceptViews = (flags & PBitmap::ACCEPT_VIEWS) != 0;
        const bool  readOnly    = (flags & PBitmap::READ_ONLY) != 0;

        if (acceptViews && readOnly) {
            PERROR_THROW_CODE(PErrorCode::INVAL);
        }
        const Ptr<PSrvBitmap> bitmap = ptr_new<PSrvBitmap>(PIPoint(width, height), colorSpace, static_cast<uint8_t*>(raster), bytesPerRow, readOnly);
        m_Server->GetDisplayDriver()->RegisterBitmap(ptr_raw_pointer_cast(bitmap));
        const handle_id handle = AllocateBitmapHandle();
        m_BitmapMap.emplace(handle, bitmap);
        if (acceptViews)
        {
            PScopeFail rollback([this, handle]() { m_BitmapTargets.erase(handle); m_BitmapMap.erase(handle); });

            const Ptr<PRenderTarget> target = ptr_new<PRenderTarget>(*m_Server, bitmap, this, rootID);

            m_BitmapTargets.emplace(handle, target);
            RegisterView(rootID, target->GetRootView());
        }
        reply.m_BitmapHandle = handle;
        reply.m_Framebuffer = bitmap->m_Raster;
        reply.m_BytesPerRow = bitmap->m_BytesPerLine;
    }
    PERROR_CATCH([](PErrorCode error) { p_system_log<PLogSeverity::ERROR>(LogCategoryAppServer, "Creating bitmap failed: {}", p_strerror(error)); });
    if (!SendReply<ASCreateBitmapReply>(reply)) {
        SlotDeleteBitmap(reply.m_BitmapHandle);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ServerApplication::SlotLoadBitmap(const PString& path)
{
    MsgLoadBitmapReply reply;
    try
    {
        Ptr<PSrvBitmap> bitmap = m_Server->LoadBitmap(path);
        const handle_id handle = AllocateBitmapHandle();
        m_BitmapMap.emplace(handle, bitmap);
        reply.BitmapHandle = handle;
        reply.Framebuffer = bitmap->m_Raster;
        reply.BytesPerRow = bitmap->m_BytesPerLine;
        reply.Bounds = PIRect(PIPoint(0, 0), bitmap->m_Size);
        reply.ColorSpace = bitmap->m_ColorSpace;
    }
    PERROR_CATCH([&reply](PErrorCode error) { reply.Error = error; });
    if (!SendReply<ASLoadBitmapReply>(reply)) {
        m_BitmapMap.erase(reply.BitmapHandle);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ServerApplication::SlotDeleteBitmap(handle_id bitmapHandle)
{
    const auto target = m_BitmapTargets.find(bitmapHandle);

    if (target != m_BitmapTargets.end())
    {
        ReleaseTree(target->second->GetRootView());
        m_Views[view_id_index(target->second->GetRootID())] = {};
        m_BitmapTargets.erase(target);
    }
    m_BitmapMap.erase(bitmapHandle);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ServerApplication::SlotDefineImage(PImageID imageID, handle_id bitmapHandle, const PImageDescription& description)
{
    if (imageID == INVALID_IMAGE_ID || m_ImageMap.contains(imageID)) {
        PERROR_THROW_CODE(PErrorCode::INVAL);
    }
    Ptr<PSrvBitmap> bitmap = GetBitmap(bitmapHandle);
    if (bitmap == nullptr) {
        PERROR_THROW_CODE(PErrorCode::INVAL);
    }
    Ptr<PServerImage> image = ptr_new<PServerImage>(*m_Server->GetDisplayDriver(), description, std::move(bitmap));
    m_ImageMap.emplace(imageID, std::move(image));
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ServerApplication::SlotDeleteImage(PImageID imageID)
{
    m_ImageMap.erase(imageID);
}

void ServerApplication::SlotGetFontFamilies(size_t firstFace)
{
    MsgGetFontFamiliesReply reply;
    try
    {
        reply = MsgGetFontFamiliesReply::MakePage(m_Server->GetFontFaces(), firstFace, PAPPSERVER_MSG_PAYLOAD_SIZE);
    }
    PERROR_CATCH([&reply](PErrorCode error) { reply.Error = error; });
    SendReply<ASGetFontFamiliesReply>(reply);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ServerApplication::SlotCreateFont(const PFontDescription& description)
{
    MsgCreateFontReply reply;
    try
    {
        Ptr<PServerFontInstance> font = m_Server->GetFont(description);
        const handle_id handle = AllocateFontHandle();
        m_FontMap.emplace(handle, font);
        reply.FontHandle = handle;
        reply.Height = font->GetHeight();
    }
    PERROR_CATCH([&reply](PErrorCode error) { reply.Error = error; });
    if (!SendReply<ASCreateFontReply>(reply)) {
        m_FontMap.erase(reply.FontHandle);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ServerApplication::SlotDeleteFont(handle_id fontHandle)
{
    m_FontMap.erase(fontHandle);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ServerApplication::SlotMeasureFont(handle_id fontHandle, const PString& text, float width, bool includeLast, uint32_t previousGlyph)
{
    MsgMeasureFontReply reply;
    reply.PreviousGlyph = previousGlyph;
    try
    {
        const auto font = m_FontMap.find(fontHandle);
        if (font == m_FontMap.end()) {
            PERROR_THROW_CODE(PErrorCode::NOENT);
        }
        reply.Metrics = font->second->MeasureTextChunk(std::string_view(text.data(), text.size()), width, includeLast, reply.PreviousGlyph);
    }
    PERROR_CATCH([&reply](PErrorCode error) { reply.Error = error; });
    SendReply<ASMeasureFontReply>(reply);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ServerApplication::SlotPushMouseCursor(PMouseCursorToken token, PMouseCursorID cursorID)
{
    m_Server->PushMouseCursor(this, token, cursorID);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ServerApplication::SlotPopMouseCursor(PMouseCursorToken token)
{
    m_Server->PopMouseCursor(this, token);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ServerApplication::SlotViewSetFrame(PViewID clientHandle, const PRect& frame)
{
    PServerView* view = FindView(clientHandle, true);

    if (view != nullptr)
    {
        PIRect modifiedFrame = view->GetIFrame();

        view->SetFrame(frame, view->GetOwnerApplication() != this);
        modifiedFrame |= view->GetIFrame();

        const Ptr<PServerView> opacParent = PServerView::GetOpacParent(view->GetParent(), &modifiedFrame);

        if (opacParent != nullptr)
        {
            opacParent->MarkModified(modifiedFrame);
            m_Server->UpdateLowestInvalidView(opacParent);
        }
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ServerApplication::SlotViewSetFlags(PViewID viewHandle, PViewFlags flags)
{
    PServerView* view = FindView(viewHandle);

    if (view == nullptr) {
        return;
    }
    const PViewFlags changedFlags = view->GetFlags() ^ flags;
    view->ReplaceFlags(flags);
    if (changedFlags.HasAny(PViewFlag::Transparent | PViewFlag::DrawOnChildren))
    {
        const Ptr<PServerView> opaqueParent = PServerView::GetOpacParent(view->GetParent());
        const Ptr<PServerView> updateRoot = (opaqueParent != nullptr) ? opaqueParent : view->GetRoot();
        updateRoot->SetDirtyRegFlags();
        view->Invalidate(true);
        m_Server->UpdateLowestInvalidView(updateRoot);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ServerApplication::SlotViewInvalidate(PViewID clientHandle, const PIRect& frame)
{
    const Ptr<PServerView> view = ptr_tmp_cast(FindView(clientHandle));
    if (view != nullptr)
    {
        PIRect invalidFrame = frame + PIPoint(view->GetScrollOffset());
        view->Invalidate(invalidFrame);

        const Ptr<PServerView> opaqueParent = PServerView::GetOpacParent(view, &invalidFrame);
        assert(opaqueParent != nullptr);
        if (opaqueParent != view) {
            opaqueParent->Invalidate(invalidFrame);
        }
        m_Server->UpdateLowestInvalidView(opaqueParent);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ServerApplication::SlotViewInvalidateFull(PViewID viewHandle, bool recursive)
{
    const Ptr<PServerView> view = ptr_tmp_cast(FindView(viewHandle));
    if (view != nullptr)
    {
        view->Invalidate(recursive);

        PIRect invalidFrame = view->GetNormalizedIBounds();
        const Ptr<PServerView> opaqueParent = PServerView::GetOpacParent(view, &invalidFrame);
        assert(opaqueParent != nullptr);
        if (opaqueParent != view) {
            opaqueParent->Invalidate(invalidFrame);
        }
        m_Server->UpdateLowestInvalidView(opaqueParent);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ServerApplication::SlotViewAddChild(size_t index, PViewID parentID, PViewID windowID, PViewID proxyID)
{
    PServerView*            parent  = FindView(parentID);
    const Ptr<PServerView>  child   = ptr_tmp_cast(m_Server->FindWindow(this, windowID));

    // A window can have been withdrawn while its registration was in transit.
    if (child == nullptr || child->GetManagerHandle() != INVALID_HANDLE) {
        return;
    }
    ServerApplication* owner = child->GetOwnerApplication();

    try
    {
        if (parent == nullptr || !parent->IsOnScreen() || owner == this) {
            PERROR_THROW_CODE(PErrorCode::INVAL);
        }
        AttachWindow(*parent, child, proxyID, index);
    }
    PERROR_CATCH(([owner, &child](PErrorCode error)
    {
        const PViewID id = child->GetClientHandle();

        owner->DeleteView(child);
        owner->ReportCreationFailure(id, child->GetName(), error);
    }));
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ServerApplication::AttachWindow(PServerView& parent, const Ptr<PServerView>& child, PViewID proxyID, size_t index)
{
    RegisterView(proxyID, child);
    child->SetManagerHandle(proxyID);
    parent.AddChild(child, index);

    PIRect                  frame   = child->GetIFrame();
    const Ptr<PServerView>  opaque  = PServerView::GetOpacParent(ptr_tmp_cast(&parent), &frame);

    if (opaque != nullptr)
    {
        opaque->MarkModified(frame);
        m_Server->UpdateLowestInvalidView(opaque);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ServerApplication::SlotWindowManagerViewReleased(PViewID windowID)
{
    m_Server->AcknowledgeWindow(this, windowID);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ServerApplication::SlotViewSetDrawRegion(PViewID viewHandle, bool enabled, const PRegion& region)
{
    PServerView* view = FindView(viewHandle);

    if (view != nullptr) {
        view->SetDrawRegion(enabled ? ptr_new<PRegion>(region) : nullptr);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ServerApplication::SlotViewSetShapeRegion(PViewID viewHandle, bool enabled, const PRegion& region)
{
    const Ptr<PServerView> view = ptr_tmp_cast(FindView(viewHandle));
    if (view != nullptr)
    {
        view->SetShapeRegion(enabled ? ptr_new<PRegion>(region) : nullptr);
        const Ptr<PServerView> opaqueParent = PServerView::GetOpacParent(view->GetParent());
        m_Server->UpdateLowestInvalidView(opaqueParent);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ServerApplication::SlotSync()
{
    // Failed submissions also release client raster references. Always unblock the waiting client.
    PScopeExit sendReply([this] { SendReply<ASSyncReply>(); });
    SlotFlush();
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ServerApplication::SlotViewShow(PViewID viewHandle, bool show)
{
    PServerView* view = FindView(viewHandle, true);

    if (view != nullptr)
    {
        const bool wasVisible = view->IsVisible();
        view->Show(show);
        if (view->IsVisible() != wasVisible)
        {
            PIRect modifiedFrame = view->GetIFrame();
            const Ptr<PServerView> opacParent = PServerView::GetOpacParent(view->GetParent(), &modifiedFrame);
            if (opacParent != nullptr)
            {
                opacParent->MarkModified(modifiedFrame);
                m_Server->UpdateLowestInvalidView(opacParent);
            }
        }
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ServerApplication::SlotViewSetFont(PViewID viewHandle, handle_id fontHandle)
{
    PServerView* view = FindView(viewHandle);

    if (view != nullptr)
    {
        Ptr<PServerFontInstance> font = GetFont(fontHandle);

        if (font == nullptr) {
            PERROR_THROW_CODE(PErrorCode::NOENT);
        }
        view->SetFont(std::move(font));
    }
}
