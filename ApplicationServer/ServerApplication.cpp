// This file is part of PadOS.
//
// Copyright (c) 2018-2026 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////
// Created: 28.03.2018 20:48:35

#include "System/Platform.h"

#include <limits>
#include <string.h>
#include <string_view>

#include "ServerApplication.h"
#include <ApplicationServer/Fonts/ServerFontInstance.h>
#include <ApplicationServer/ApplicationServer.h>
#include <ApplicationServer/DisplayDriver.h>
#include <ApplicationServer/ServerBitmap.h>
#include <ApplicationServer/Protocol.h>
#include <System/ExceptionHandling.h>
#include <Utils/Utils.h>

handle_id ServerApplication::s_NextFontHandle = 1;


///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

ServerApplication::ServerApplication(ApplicationServer* server, const PString& name, port_id clientPort) : PEventHandler(name), m_Server(server), m_ClientPort(clientPort)
{
    RegisterRemoteSignal(&RSSync,                   &ServerApplication::SlotSync);
    RegisterRemoteSignal(&RSCreateView,             &ServerApplication::SlotCreateView);
    RegisterRemoteSignal(&RSDeleteView,             &ServerApplication::SlotDeleteView);
    RegisterRemoteSignal(&RSSetPointerCapture,      &ServerApplication::SlotSetPointerCapture);
    RegisterRemoteSignal(&RSReleasePointerCapture,  &ServerApplication::SlotReleasePointerCapture);
    RegisterRemoteSignal(&RSSetKeyboardFocus,       &ServerApplication::SlotSetKeyboardFocus);
    RegisterRemoteSignal(&RSCreateBitmap,           &ServerApplication::SlotCreateBitmap);
    RegisterRemoteSignal(&RSLoadBitmap,             &ServerApplication::SlotLoadBitmap);
    RegisterRemoteSignal(&RSDeleteBitmap,           &ServerApplication::SlotDeleteBitmap);
    RegisterRemoteSignal(&RSDefineImage,            &ServerApplication::SlotDefineImage);
    RegisterRemoteSignal(&RSDeleteImage,            &ServerApplication::SlotDeleteImage);
    RegisterRemoteSignal(&RSCreateFont,             &ServerApplication::SlotCreateFont);
    RegisterRemoteSignal(&RSDeleteFont,             &ServerApplication::SlotDeleteFont);
    RegisterRemoteSignal(&RSMeasureFont,            &ServerApplication::SlotMeasureFont);
    RegisterRemoteSignal(&RSPushMouseCursor,        &ServerApplication::SlotPushMouseCursor);
    RegisterRemoteSignal(&RSPopMouseCursor,         &ServerApplication::SlotPopMouseCursor);
    RegisterRemoteSignal(&RSViewSetFrame,           &ServerApplication::SlotViewSetFrame);
    RegisterRemoteSignal(&RSViewSetFlags,           &ServerApplication::SlotViewSetFlags);
    RegisterRemoteSignal(&RSViewInvalidate,         &ServerApplication::SlotViewInvalidate);
    RegisterRemoteSignal(&RSViewInvalidateFull,     &ServerApplication::SlotViewInvalidateFull);
    RegisterRemoteSignal(&RSViewAddChild,           &ServerApplication::SlotViewAddChild);
    RegisterRemoteSignal(&RSViewSetDrawRegion,      &ServerApplication::SlotViewSetDrawRegion);
    RegisterRemoteSignal(&RSViewToggleDepth,        &ServerApplication::SlotViewToggleDepth);
    RegisterRemoteSignal(&RSViewBeginUpdate,        &ServerApplication::SlotViewBeginUpdate);
    RegisterRemoteSignal(&RSViewEndUpdate,          &ServerApplication::SlotViewEndUpdate);

    RegisterRemoteSignal(&RSViewShow,                   &ServerApplication::SlotViewShow);
    RegisterRemoteSignal(&RSViewSetHitMode,             &ServerApplication::SlotViewSetHitMode);
    RegisterRemoteSignal(&RSViewSetFgColor,             &ServerApplication::SlotViewSetFgColor);
    RegisterRemoteSignal(&RSViewSetBrush,               &ServerApplication::SlotViewSetBrush);
    RegisterRemoteSignal(&RSViewSetBrushOrigin,         &ServerApplication::SlotViewSetBrushOrigin);
    RegisterRemoteSignal(&RSViewSetBackgroundBrush,     &ServerApplication::SlotViewSetBackgroundBrush);
    RegisterRemoteSignal(&RSViewSetBackgroundBrushOrigin, &ServerApplication::SlotViewSetBackgroundBrushOrigin);
    RegisterRemoteSignal(&RSViewSetColorTransform,       &ServerApplication::SlotViewSetColorTransform);
    RegisterRemoteSignal(&RSViewSetDrawingBrushColorTransform, &ServerApplication::SlotViewSetDrawingBrushColorTransform);
    RegisterRemoteSignal(&RSViewSetBackgroundColorTransform, &ServerApplication::SlotViewSetBackgroundColorTransform);
    RegisterRemoteSignal(&RSViewEraseRect,              &ServerApplication::SlotViewEraseRect);
    RegisterRemoteSignal(&RSViewSetFocusKeyboardMode,   &ServerApplication::SlotViewSetFocusKeyboardMode);
    RegisterRemoteSignal(&RSViewSetDrawingMode,         &ServerApplication::SlotViewSetDrawingMode);
    RegisterRemoteSignal(&RSViewSetFont,                &ServerApplication::SlotViewSetFont);
    RegisterRemoteSignal(&RSViewSetPenWidth,            &ServerApplication::SlotViewSetPenWidth);
    RegisterRemoteSignal(&RSViewSetCapStyle,            &ServerApplication::SlotViewSetCapStyle);
    RegisterRemoteSignal(&RSViewSetJointStyle,          &ServerApplication::SlotViewSetJointStyle);
    RegisterRemoteSignal(&RSViewSetMiterLimit,          &ServerApplication::SlotViewSetMiterLimit);
    RegisterRemoteSignal(&RSViewSetDashPattern,         &ServerApplication::SlotViewSetDashPattern);
    RegisterRemoteSignal(&RSViewSetDashOffset,          &ServerApplication::SlotViewSetDashOffset);
    RegisterRemoteSignal(&RSViewBeginPolyline,          &ServerApplication::SlotViewBeginPolyline);
    RegisterRemoteSignal(&RSViewAddPolylinePoint,       &ServerApplication::SlotViewAddPolylinePoint);
    RegisterRemoteSignal(&RSViewEndPolyline,            &ServerApplication::SlotViewEndPolyline);
    RegisterRemoteSignal(&RSViewMovePenTo,              &ServerApplication::SlotViewMovePenTo);
    RegisterRemoteSignal(&RSViewDrawLine1,              &ServerApplication::SlotViewDrawLine1);
    RegisterRemoteSignal(&RSViewDrawLine2,              &ServerApplication::SlotViewDrawLine2);
    RegisterRemoteSignal(&RSViewDrawRect,               &ServerApplication::SlotViewDrawRect);
    RegisterRemoteSignal(&RSViewFillRect,               &ServerApplication::SlotViewFillRect);
    RegisterRemoteSignal(&RSViewFillRectBrush,          &ServerApplication::SlotViewFillRectBrush);
    RegisterRemoteSignal(&RSViewFillRectBrushFrame,     &ServerApplication::SlotViewFillRectBrushFrame);
    RegisterRemoteSignal(&RSViewFillCircle,             &ServerApplication::SlotViewFillCircle);
    RegisterRemoteSignal(&RSViewDrawEllipse,            &ServerApplication::SlotViewDrawEllipse);
    RegisterRemoteSignal(&RSViewDrawPie,                &ServerApplication::SlotViewDrawPie);
    RegisterRemoteSignal(&RSViewFillTriangle,           &ServerApplication::SlotViewFillTriangle);
    RegisterRemoteSignal(&RSViewBeginTriangles,         &ServerApplication::SlotViewBeginTriangles);
    RegisterRemoteSignal(&RSViewAddTriangle,            &ServerApplication::SlotViewAddTriangle);
    RegisterRemoteSignal(&RSViewEndTriangles,           &ServerApplication::SlotViewEndTriangles);
    RegisterRemoteSignal(&RSViewDrawString,             &ServerApplication::SlotViewDrawString);
    RegisterRemoteSignal(&RSViewDrawStringWidth,        &ServerApplication::SlotViewDrawStringWidth);
    RegisterRemoteSignal(&RSViewScrollBy,               &ServerApplication::SlotViewScrollBy);
    RegisterRemoteSignal(&RSViewCopyRect,               &ServerApplication::SlotViewCopyRect);
    RegisterRemoteSignal(&RSViewDrawBitmap,             &ServerApplication::SlotViewDrawBitmap);
    RegisterRemoteSignal(&RSViewDrawScaledBitmap,       &ServerApplication::SlotViewDrawScaledBitmap);
    RegisterRemoteSignal(&RSViewDebugDraw,              &ServerApplication::SlotViewDebugDraw);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

ServerApplication::~ServerApplication()
{
    if (m_Server != nullptr) {
        m_Server->ServerApplicationDestructed(this);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

bool ServerApplication::HandleMessage(int32_t code, const void* data, size_t length)
{
    bool wasHandled = false;
    switch(code)
    {
        case PAppserverProtocol::MESSAGE_BUNDLE:
        {
            for (size_t i = 0; i < length;)
            {
                const AppserverMessage* const message = reinterpret_cast<const AppserverMessage*>(reinterpret_cast<const uint8_t*>(data) + i);

                if (message->m_Length < sizeof(AppserverMessage) || (i + message->m_Length) > length)
                {
                    p_system_log<PLogSeverity::ERROR>(LogCategoryAppServer, "{}: Message {} has invalid length {} ({})", __PRETTY_FUNCTION__, message->m_Code, message->m_Length, length);
                    break;
                }

                ProcessMessage(message->m_Code, message + 1, message->m_Length - sizeof(AppserverMessage));

                i += message->m_Length;
            }
            wasHandled = true;
            break;
        }
        default:
            return PEventHandler::HandleMessage(code, data, length);
    }
    try
    {
        if (m_HaveInvalidRegions) {
            UpdateRegions();
        }
        m_Server->GetDisplayDriver()->Flush();
    }
    PERROR_CATCH([this](PErrorCode error) { m_Server->HandleDisplayDriverError(error); });
    return wasHandled;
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
    if (m_HaveInvalidRegions && !CanDeferRegionUpdate(code))
    {
        try
        {
            UpdateRegions();
        }
        PERROR_CATCH([this](PErrorCode error) { m_Server->HandleDisplayDriverError(error); });
    }

    PRemoteSignalRXBase* const handler = GetSignalForMessage(code);
    if (handler != nullptr)
    {
        try
        {
            handler->Dispatch(data, length);
        }
        // Recover per message so later EndUpdate and Sync messages in the bundle still run.
        PERROR_CATCH([this](PErrorCode error) { m_Server->HandleDisplayDriverError(error); });
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

bool ServerApplication::CanDeferRegionUpdate(int32_t messageCode) const
{
    switch (messageCode)
    {
        case PAppserverProtocol::CREATE_VIEW:
        case PAppserverProtocol::DELETE_FONT:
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
    const handler_id rootViewHandle = (rootView != nullptr) ? rootView->GetClientHandle() : INVALID_HANDLE;
    if (!p_post_to_remotesignal<ASHandlePointerCaptureRequestReply>(
        m_ClientPort,
        INVALID_HANDLE,
        TimeValNanos::zero,
        pointerID,
        requestID,
        rootViewHandle,
        captureID,
        pointerEvent))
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
    if (!p_post_to_remotesignal<ASHandlePointerCaptureLost>(m_ClientPort, INVALID_HANDLE, TimeValNanos::zero, pointerID, captureID, reason)) {
        p_system_log<PLogSeverity::ERROR>(LogCategoryAppServer, "ServerApplication::HandlePointerCaptureLost() failed to send message: {}", strerror(get_last_error()));
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ServerApplication::UpdateRegions()
{
    Ptr<PServerView> updateView = (m_LowestInvalidView != nullptr) ? m_LowestInvalidView : m_Server->GetTopView();
    if (updateView != nullptr) {
        updateView->UpdateRegions();
    }
    m_LowestInvalidView = nullptr;
    m_HaveInvalidRegions = false;
}

///////////////////////////////////////////////////////////////////////////////
/// Find the deepest common ancestor for two views with pending region changes.
///
/// m_LowestInvalidView is the root used for a deferred UpdateRegions() call.
/// When another view changes, the update root must be high enough to contain
/// both the previously dirty subtree and the new one, because visible/full
/// regions are computed from parent and sibling relationships. A nullptr input
/// means there is no current candidate yet. If the views are unexpectedly
/// disconnected, fall back to the top view so the next update rebuilds from a
/// known common root.
/// 
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

Ptr<PServerView> ServerApplication::GetCommonInvalidView(Ptr<PServerView> currentInvalidRoot, Ptr<PServerView> newInvalidView) const
{
    if (currentInvalidRoot == nullptr) {
        return newInvalidView;
    }
    if (newInvalidView == nullptr) {
        return currentInvalidRoot;
    }
    while (currentInvalidRoot != nullptr && currentInvalidRoot->m_Level > newInvalidView->m_Level) {
        currentInvalidRoot = currentInvalidRoot->GetParent();
    }
    while (currentInvalidRoot != nullptr && newInvalidView != nullptr && newInvalidView->m_Level > currentInvalidRoot->m_Level) {
        newInvalidView = newInvalidView->GetParent();
    }
    while (currentInvalidRoot != nullptr && newInvalidView != nullptr && currentInvalidRoot != newInvalidView)
    {
        currentInvalidRoot = currentInvalidRoot->GetParent();
        newInvalidView = newInvalidView->GetParent();
    }
    if (currentInvalidRoot != nullptr) {
        return currentInvalidRoot;
    }
    return m_Server->GetTopView();
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ServerApplication::UpdateLowestInvalidView(Ptr<PServerView> view)
{
    if (view != nullptr)
    {
        m_HaveInvalidRegions = true;
        m_LowestInvalidView = GetCommonInvalidView(m_LowestInvalidView, view);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ServerApplication::SlotCreateView(port_id              replyPort,
                                       handler_id           replyTarget,
                                       handler_id           parentHandle,
                                       PViewDockType         dockType,
                                       size_t               index,
                                       const PString&       name,
                                       const PRect&          frame,
                                       const PPoint&         scrollOffset,
                                       PViewFlags           flags,
                                       PViewHitMode         hitMode,
                                       int32_t              hideCount,
                                       PFocusKeyboardMode    focusKeyboardMode,
                                       PDrawingMode          drawingMode,
                                       float                penWidth,
                                       PCapStyle             capStyle,
                                       PJointStyle           jointStyle,
                                       float                 miterLimit,
                                       const std::vector<float>& dashPattern,
                                       float                 dashOffset,
                                       handle_id             fontHandle,
                                       const PBrushData& backgroundBrush,
                                       const PBrushData& drawingBrush,
                                       PColor                fgColor,
                                       const PPoint& backgroundBrushOrigin,
                                       const PPoint& drawingBrushOrigin,
                                       const PColorTransform& colorTransform,
                                       const PColorTransform& drawingBrushColorTransform,
                                       const PColorTransform& backgroundColorTransform)
{
    Ptr<PServerFontInstance> font = GetFont(fontHandle);
    PServerBrush background;
    PServerBrush drawing;
    PErrorCode brushError = PErrorCode::Success;
    try
    {
        background = ResolveBrush(backgroundBrush);
        drawing = ResolveBrush(drawingBrush);
    }
    PERROR_CATCH([&brushError](PErrorCode error) { brushError = error; });
    Ptr<PServerView> parent;

    if (dockType == PViewDockType::RootLevelView) {
        parent = m_Server->GetTopView();
    } else if (dockType == PViewDockType::ChildView) {
        parent = m_Server->FindView(parentHandle);
    }
    if (font == nullptr || (dockType == PViewDockType::ChildView && parent == nullptr) || brushError != PErrorCode::Success
        || !colorTransform.IsFinite() || !drawingBrushColorTransform.IsFinite() || !backgroundColorTransform.IsFinite())
    {
        MsgCreateViewReply reply{};
        reply.m_ViewHandle = INVALID_HANDLE;
        const PErrorCode result = message_port_send_timeout_ns(
            replyPort,
            INVALID_HANDLE,
            PAppserverProtocol::CREATE_VIEW_REPLY,
            &reply,
            sizeof(reply),
            0);
        if (result != PErrorCode::Success)
        {
            p_system_log<PLogSeverity::ERROR>(
                LogCategoryAppServer,
                "{}: failed to send message: {}",
                __PRETTY_FUNCTION__,
                strerror(std::to_underlying(result)));
        }
        return;
    }

    Ptr<PServerView> view = ptr_new<PServerView>(
        ApplicationServer::GetScreenBitmap(),
        name,
        frame,
        scrollOffset,
        dockType,
        flags,
        hitMode,
        hideCount,
        focusKeyboardMode,
        drawingMode,
        penWidth,
        capStyle,
        jointStyle,
        miterLimit,
        dashPattern,
        dashOffset,
        std::move(font),
        std::move(background),
        std::move(drawing),
        fgColor,
        backgroundBrushOrigin,
        drawingBrushOrigin);
    view->SetColorTransform(colorTransform);
    view->SetDrawingBrushColorTransform(drawingBrushColorTransform);
    view->SetBackgroundColorTransform(backgroundColorTransform);
    m_Server->RegisterView(view);
    if (parent != nullptr) {
        parent->AddChild(view, index);
    } else {
        view->SetIsWindowManagerControlled(true);
        p_post_to_window_manager<ASWindowManagerRegisterView>(INVALID_HANDLE, view->GetHandle(), dockType, view->GetName(), frame);
    }
    view->SetClientHandle(replyTarget, this);
        
    MsgCreateViewReply reply;
    reply.m_ViewHandle = view->GetHandle();
    reply.m_ScreenPosition = view->m_ScreenPos;
    const PErrorCode result = message_port_send_timeout_ns(replyPort, INVALID_HANDLE, PAppserverProtocol::CREATE_VIEW_REPLY, &reply, sizeof(reply), 0);
    if (result != PErrorCode::Success) {
        p_system_log<PLogSeverity::ERROR>(LogCategoryAppServer, "{}: failed to send message: {}", __PRETTY_FUNCTION__, strerror(std::to_underlying(result)));
    }
    view->Invalidate(true);
    if (parent != nullptr)
    {
        PIRect modifiedFrame = view->GetFrame();
        const Ptr<PServerView> opacParent = PServerView::GetOpacParent(parent, &modifiedFrame);
        opacParent->MarkModified(modifiedFrame);
        UpdateLowestInvalidView(opacParent);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ServerApplication::SlotDeleteView(handler_id clientHandle)
{
    const Ptr<PServerView> view = m_Server->FindView(clientHandle);
    if (view != nullptr)
    {
        const Ptr<PServerView> parent = view->GetParent();
        
        
        PIRect modifiedFrame = view->GetIFrame();
        const Ptr<PServerView> opacParent = PServerView::GetOpacParent(parent, &modifiedFrame);

        if (view->IsWindowManagerControlled()) {
            p_post_to_window_manager<ASWindowManagerUnregisterView>(INVALID_HANDLE, view->GetHandle());
        }
        view->RemoveThis();
        m_Server->RemoveHandler(view);

        if (opacParent != nullptr)
        {
            opacParent->MarkModified(modifiedFrame);
            UpdateLowestInvalidView(opacParent);
        }
    }
    else
    {
        p_system_log<PLogSeverity::ERROR>(LogCategoryAppServer, "{}: no view with ID {}", __PRETTY_FUNCTION__, clientHandle);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ServerApplication::SlotSetPointerCapture(
    handler_id rootViewHandle,
    PPointerID pointerID,
    PPointerCaptureID captureID,
    PPointerCaptureRequestID requestID,
    PPointerCaptureMode mode)
{
    const Ptr<PServerView> rootView = m_Server->FindView(rootViewHandle);
    if (rootView != nullptr && rootView->GetOwnerApplication() == this)
    {
        SetPointerCapture(pointerID, rootView, captureID, requestID, mode);
    }
    else
    {
        if (rootView == nullptr) {
            p_system_log<PLogSeverity::ERROR>(LogCategoryAppServer, "{}: no view with ID {}", __PRETTY_FUNCTION__, rootViewHandle);
        } else {
            p_system_log<PLogSeverity::ERROR>(LogCategoryAppServer, "{}: application attempted to capture root view {} owned by another application", __PRETTY_FUNCTION__, rootViewHandle);
        }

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

void ServerApplication::SlotSetKeyboardFocus(handler_id clientHandle, bool focus)
{
    const Ptr<PServerView> view = m_Server->FindView(clientHandle);
    if (view != nullptr)
    {
        m_Server->SetKeyboardFocus(view, focus);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ServerApplication::SlotCreateBitmap(port_id replyPort, int width, int height, PEColorSpace colorSpace, void* raster, size_t bytesPerRow, uint32_t flags)
{
    MsgCreateBitmapReply reply;
    try
    {
        const Ptr<PSrvBitmap> bitmap = ptr_new<PSrvBitmap>(
            PIPoint(width, height), colorSpace, static_cast<uint8_t*>(raster), bytesPerRow, (flags & PBitmap::READ_ONLY) != 0);
        m_Server->GetDisplayDriver()->RegisterBitmap(ptr_raw_pointer_cast(bitmap));
        const handle_id handle = AllocateBitmapHandle();
        m_BitmapMap.emplace(handle, bitmap);
        reply.m_BitmapHandle = handle;
        reply.m_Framebuffer = bitmap->m_Raster;
        reply.m_BytesPerRow = bitmap->m_BytesPerLine;
    }
    PERROR_CATCH([](PErrorCode error) { p_system_log<PLogSeverity::ERROR>(LogCategoryAppServer, "Creating bitmap failed: {}", p_strerror(error)); });
    if (!PMessagePort(replyPort).SendMessageTimeout(
        INVALID_HANDLE, PAppserverProtocol::CREATE_BITMAP_REPLY, &reply, sizeof(reply), TimeValNanos::zero)) {
        m_BitmapMap.erase(reply.m_BitmapHandle);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ServerApplication::SlotLoadBitmap(port_id replyPort, const PString& path)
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
    if (!PMessagePort(replyPort).SendMessageTimeout(INVALID_HANDLE, PAppserverProtocol::LOAD_BITMAP_REPLY, &reply, sizeof(reply), TimeValNanos::zero)) {
        m_BitmapMap.erase(reply.BitmapHandle);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ServerApplication::SlotDeleteBitmap(handle_id bitmapHandle)
{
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

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ServerApplication::SlotCreateFont(port_id replyPort, const PFontDescription& description)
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
    if (!PMessagePort(replyPort).SendMessageTimeout(
        INVALID_HANDLE,
        PAppserverProtocol::CREATE_FONT_REPLY,
        &reply,
        sizeof(reply),
        TimeValNanos::zero)) {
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

void ServerApplication::SlotMeasureFont(
    port_id replyPort,
    handle_id fontHandle,
    const PString& text,
    float width,
    bool includeLast,
    uint32_t previousGlyph)
{
    MsgMeasureFontReply reply;
    reply.PreviousGlyph = previousGlyph;
    try
    {
        const auto font = m_FontMap.find(fontHandle);
        if (font == m_FontMap.end()) {
            PERROR_THROW_CODE(PErrorCode::NOENT);
        }
        reply.Metrics = font->second->MeasureTextChunk(
            std::string_view(text.data(), text.size()),
            width,
            includeLast,
            reply.PreviousGlyph);
    }
    PERROR_CATCH([&reply](PErrorCode error) { reply.Error = error; });
    PMessagePort(replyPort).SendMessageTimeout(
        INVALID_HANDLE,
        PAppserverProtocol::MEASURE_FONT_REPLY,
        &reply,
        sizeof(reply),
        TimeValNanos::zero);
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

void ServerApplication::SlotViewSetFrame(handler_id clientHandle, const PRect& frame, handler_id requestingClient)
{
    const Ptr<PServerView> view = m_Server->FindView(clientHandle);
    if (view != nullptr)
    {
        PIRect modifiedFrame = view->GetIFrame();
        view->SetFrame(frame, requestingClient);
        modifiedFrame |= view->GetIFrame();
        const Ptr<PServerView> opacParent = PServerView::GetOpacParent(view->GetParent(), &modifiedFrame);
        if (opacParent != nullptr)
        {
            opacParent->MarkModified(modifiedFrame);
            UpdateLowestInvalidView(opacParent);
        }
    }
    else
    {
        p_system_log<PLogSeverity::ERROR>(LogCategoryAppServer, "{}: no view with ID {}", __PRETTY_FUNCTION__, clientHandle);
    }    
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ServerApplication::SlotViewSetFlags(handler_id viewHandle, PViewFlags flags)
{
    const Ptr<PServerView> view = m_Server->FindView(viewHandle);
    if (view == nullptr)
    {
        p_system_log<PLogSeverity::ERROR>(LogCategoryAppServer, "{}: no view with ID {}", __PRETTY_FUNCTION__, viewHandle);
        return;
    }
    if (view->GetOwnerApplication() != this)
    {
        p_system_log<PLogSeverity::ERROR>(
            LogCategoryAppServer,
            "{}: application attempted to set flags on view {} owned by another application",
            __PRETTY_FUNCTION__,
            viewHandle);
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
        UpdateLowestInvalidView(updateRoot);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ServerApplication::SlotViewInvalidate(handler_id clientHandle, const PIRect& frame)
{
    const Ptr<PServerView> view = m_Server->FindView(clientHandle);
    if (view != nullptr)
    {
        PIRect invalidFrame = frame + PIPoint(view->GetScrollOffset());
        view->Invalidate(invalidFrame);

        const Ptr<PServerView> opaqueParent = PServerView::GetOpacParent(view, &invalidFrame);
        assert(opaqueParent != nullptr);
        if (opaqueParent != view) {
            opaqueParent->Invalidate(invalidFrame);
        }
        UpdateLowestInvalidView(opaqueParent);
    }
    else
    {
        p_system_log<PLogSeverity::ERROR>(LogCategoryAppServer, "{}: no view with ID {}", __PRETTY_FUNCTION__, clientHandle);
    }    
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ServerApplication::SlotViewInvalidateFull(handler_id viewHandle, bool recursive)
{
    const Ptr<PServerView> view = m_Server->FindView(viewHandle);
    if (view != nullptr)
    {
        view->Invalidate(recursive);

        PIRect invalidFrame = view->GetNormalizedIBounds();
        const Ptr<PServerView> opaqueParent = PServerView::GetOpacParent(view, &invalidFrame);
        assert(opaqueParent != nullptr);
        if (opaqueParent != view) {
            opaqueParent->Invalidate(invalidFrame);
        }
        UpdateLowestInvalidView(opaqueParent);
    }
    else
    {
        p_system_log<PLogSeverity::ERROR>(LogCategoryAppServer, "{}: no view with ID {}", __PRETTY_FUNCTION__, viewHandle);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ServerApplication::SlotViewAddChild(size_t index, handler_id viewHandle, handler_id childHandle, handler_id managerHandle)
{
    const Ptr<PServerView> view = m_Server->FindView(viewHandle);
    if (view != nullptr)
    {
        Ptr<PServerView> child = m_Server->FindView(childHandle);
        if (child != nullptr)
        {
            child->SetManagerHandle(managerHandle);
            view->AddChild(child, index);

            PIRect modifiedFrame = view->GetIFrame();
            Ptr<PServerView> opacParent = PServerView::GetOpacParent(view->GetParent(), &modifiedFrame);
            if (opacParent != nullptr)
            {
                opacParent->MarkModified(modifiedFrame);
                UpdateLowestInvalidView(opacParent);
            }
        }
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////


void ServerApplication::SlotViewSetDrawRegion(handler_id viewHandle, bool enabled, const std::vector<PIRect>& rectangles)
{
    Ptr<PRegion> region;
    if (enabled)
    {
        region = ptr_new<PRegion>();
        region->m_Rects = rectangles;
    }
    ForwardToView(viewHandle, &PServerView::SetDrawRegion, std::move(region));
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ServerApplication::SlotSync(port_id replyPort)
{
    // Failed submissions also release client raster references. Always unblock the waiting client.
    PScopeExit sendReply([replyPort]
    {
        p_post_to_remotesignal<ASSyncReply>(PMessagePort(replyPort), INVALID_HANDLE, TimeValNanos::zero);
    });
    m_Server->GetDisplayDriver()->Flush();
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ServerApplication::SlotViewShow(handler_id viewHandle, bool show)
{
    const Ptr<PServerView> view = m_Server->FindView(viewHandle);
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
                UpdateLowestInvalidView(opacParent);
            }
        }
    }
    else
    {
        p_system_log<PLogSeverity::ERROR>(LogCategoryAppServer, "{}: no view with ID {}", __PRETTY_FUNCTION__, viewHandle);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ServerApplication::SlotViewSetFont(handler_id viewHandle, handle_id fontHandle)
{
    Ptr<PServerFontInstance> font = GetFont(fontHandle);
    if (font == nullptr) {
        PERROR_THROW_CODE(PErrorCode::NOENT);
    }
    ForwardToView(viewHandle, &PServerView::SetFont, std::move(font));
}
