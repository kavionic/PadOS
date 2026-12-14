// This file is part of PadOS.
//
// Copyright (c) 2018-2026 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////
// Created: 28.03.2018 20:48:36

#pragma once


#include <cstddef>
#include <deque>
#include <limits>
#include <span>
#include <tuple>
#include <utility>
#include <vector>

#include <errno.h>

#include <ApplicationServer/ApplicationServer.h>
#include <ApplicationServer/AppserverMessageReader.h>
#include <ApplicationServer/Protocol.h>
#include <Math/Rect.h>
#include <RPC/RPCDispatcher.h>
#include <System/ExceptionHandling.h>
#include <Threads/EventHandler.h>

#include "ServerView.h"

class ServerApplication : public PEventHandler
{
public:
    ServerApplication(ApplicationServer* server, const PString& name, int requestFileDescriptor, int replyFileDescriptor, int eventFileDescriptor);
    ~ServerApplication();

    int GetRequestDescriptor() const { return m_RequestDescriptor; }
    int GetEventDescriptor() const { return m_EventDescriptor; }

    void    MarkStreamReady(ObjectWaitMode mode);
    void    ProcessIO();
    bool    IsTerminal() const noexcept { return m_Terminal; }
    void    Disconnect() noexcept;
    void    SetWindowManager() { m_IsWindowManager = true; }

    template<typename TDefinition, typename... TArgs>
    bool SendEvent(TArgs&&... args) noexcept
    {
        return SendMessage<TDefinition>(false, std::forward<TArgs>(args)...);
    }

    template<typename TDefinition, typename... TArgs>
    bool SendReply(TArgs&&... args) noexcept
    {
        return SendMessage<TDefinition>(true, std::forward<TArgs>(args)...);
    }

    Ptr<PSrvBitmap> GetBitmap(handle_id bitmapHandle) const;
    PServerBrush ResolveBrush(const PBrushData& data) const;
    Ptr<PServerFontInstance> GetFont(handle_id fontHandle) const;
    void SetPointerCapture(PPointerID pointerID, Ptr<PServerView> rootView, PPointerCaptureID captureID, PPointerCaptureRequestID requestID, PPointerCaptureMode mode);
    void ReleasePointerCapture(PPointerID pointerID, PPointerCaptureID captureID);
    void HandlePointerCaptureRequestReply(PPointerID pointerID, PPointerCaptureRequestID requestID, Ptr<PServerView> rootView, PPointerCaptureID captureID, const PPointerEvent& pointerEvent);
    void HandlePointerCaptureLost(PPointerID pointerID, PPointerCaptureID captureID, PPointerCaptureLostReason reason);

private:
    bool    SendEventMessage(std::span<const uint8_t> message);
    void    SendReplyMessage(std::span<const uint8_t> message);
    void    FlushEvents();
    void    HandleTransportError(PErrorCode error);
    void    ProcessRequests();
    void    SlotFlush();

    handle_id AllocateBitmapHandle();
    handle_id AllocateFontHandle();

    void    ProcessMessage(int32_t code, const void* data, size_t length);
    bool    CanDeferRegionUpdate(int32_t messageCode) const;

    void    SlotUnregisterApplication();
    void    SlotRegisterWindowManager();
    void    SlotVirtualKeyboardEvent(const PKeyEvent& keyEvent, const PString& text);
    void    SlotGetKeyboardLayouts(uint32_t requestID, uint32_t firstIndex);
    void    SlotGetKeyboardConfiguration(uint32_t requestID);
    void    SlotSetKeyboardConfiguration(uint32_t requestID, const PString& layout, const PString& variant, const PString& options);
    void    SlotGetGUIStyles(uint32_t requestID, size_t firstIndex);
    void    SlotGetGUIStyleConfiguration(uint32_t requestID);
    void    SlotSetGUIStyleConfiguration(uint32_t requestID, const PString& style, const PString& variant);

    void SlotCreateView(handler_id replyTarget, handler_id parentHandle, PViewDockType dockType, size_t index, const PViewFullState& state);
    void SlotDeleteView(handler_id clientHandle);
    void SlotSetPointerCapture(handler_id rootViewHandle, PPointerID pointerID, PPointerCaptureID captureID, PPointerCaptureRequestID requestID, PPointerCaptureMode mode);
    void SlotReleasePointerCapture(PPointerID pointerID, PPointerCaptureID captureID);
    void SlotSetKeyboardFocus(handler_id clientHandle, bool focus);
    void SlotCreateBitmap(int width, int height, PEColorSpace colorSpace, void* raster, size_t bytesPerRow, uint32_t flags);
    void SlotLoadBitmap(const PString& path);
    void SlotDeleteBitmap(handle_id bitmapHandle);
    void SlotDefineImage(PImageID imageID, handle_id bitmapHandle, const PImageDescription& description);
    void SlotDeleteImage(PImageID imageID);
    void SlotCreateFont(const PFontDescription& description);
    void SlotDeleteFont(handle_id fontHandle);
    void SlotMeasureFont(handle_id fontHandle, const PString& text, float width, bool includeLast, uint32_t previousGlyph);
    void SlotPushMouseCursor(PMouseCursorToken token, PMouseCursorID cursorID);
    void SlotPopMouseCursor(PMouseCursorToken token);
    void SlotViewSetFrame(handler_id clientHandle, const PRect& frame, handler_id requestingClient);
    void SlotViewSetFlags(handler_id viewHandle, PViewFlags flags);
    void SlotViewInvalidate(handler_id clientHandle, const PIRect& frame);
    void SlotViewInvalidateFull(handler_id viewHandle, bool recursive);
    void SlotViewAddChild(size_t index, handler_id viewHandle, handler_id childHandle, handler_id managerHandle);
    void SlotViewSetDrawRegion(handler_id viewHandle, bool enabled, const PRegion& region);
    void SlotViewSetShapeRegion(handler_id viewHandle, bool enabled, const PRegion& region);
    void SlotSync();
    void SlotViewToggleDepth(handler_id viewHandle)                                         { ForwardToView(viewHandle, &PServerView::ToggleDepth); }
    void SlotViewBeginUpdate(handler_id viewHandle)                                         { ForwardToView(viewHandle, &PServerView::BeginUpdate); }
    void SlotViewEndUpdate(handler_id viewHandle)                                           { ForwardToView(viewHandle, &PServerView::EndUpdate); }
    void SlotViewShow(handler_id viewHandle, bool show);
    void SlotViewSetHitMode(handler_id viewHandle, PViewHitMode mode)                       { ForwardToView(viewHandle, &PServerView::SetHitMode, mode); }
    void SlotViewSetFgColor(handler_id viewHandle, PColor color)                             { ForwardToView(viewHandle, &PServerView::SetFgColor, color); }
    void SlotViewSetFocusKeyboardMode(handler_id viewHandle, PFocusKeyboardMode mode)        { ForwardToView(viewHandle, &PServerView::SetFocusKeyboardMode, mode); }
    void SlotViewSetDrawingMode(handler_id viewHandle, PDrawingMode mode)                    { ForwardToView(viewHandle, &PServerView::SetDrawingMode, mode); }
    void SlotViewSetFont(handler_id viewHandle, handle_id fontHandle);
    void SlotViewSetPenWidth(handler_id viewHandle, float width)                            { ForwardToView(viewHandle, &PServerView::SetPenWidth, width); }
    void SlotViewSetCapStyle(handler_id viewHandle, PCapStyle style)                        { ForwardToView(viewHandle, &PServerView::SetCapStyle, style); }
    void SlotViewSetJointStyle(handler_id viewHandle, PJointStyle style)                    { ForwardToView(viewHandle, &PServerView::SetJointStyle, style); }
    void SlotViewSetMiterLimit(handler_id viewHandle, float limit)                          { ForwardToView(viewHandle, &PServerView::SetMiterLimit, limit); }
    void SlotViewSetDashPattern(handler_id viewHandle, const std::vector<float>& pattern)   { ForwardToView(viewHandle, &PServerView::SetDashPattern, pattern); }
    void SlotViewSetDashOffset(handler_id viewHandle, float offset)                         { ForwardToView(viewHandle, &PServerView::SetDashOffset, offset); }
    void SlotViewBeginPolyline(handler_id viewHandle)                                       { ForwardToView(viewHandle, &PServerView::BeginPolyline); }
    void SlotViewAddPolylinePoint(handler_id viewHandle, const PPoint& point)               { ForwardToView(viewHandle, &PServerView::AddPolylinePoint, point); }
    void SlotViewEndPolyline(handler_id viewHandle)                                         { ForwardToView(viewHandle, &PServerView::EndPolyline); }
    void SlotViewMovePenTo(handler_id viewHandle, const PPoint& pos)                         { ForwardToView(viewHandle, &PServerView::MovePenTo, pos); }
    void SlotViewDrawLine1(handler_id viewHandle, const PPoint& toPoint)                     { ForwardToView(viewHandle, &PServerView::DrawLineTo, toPoint); }
    void SlotViewDrawLine2(handler_id viewHandle, const PPoint& fromPnt, const PPoint& toPnt) { ForwardToView(viewHandle, &PServerView::DrawLine, fromPnt, toPnt); }
    void SlotViewDrawRect(handler_id viewHandle, const PRect& rect) { ForwardToView(viewHandle, &PServerView::DrawRect, rect); }
    void SlotViewFillRect(handler_id viewHandle, const PRect& rect, PColor color)
    {
        const auto callback = static_cast<void (PServerView::*)(const PRect&, PColor)>(&PServerView::FillRect);
        ForwardToView(viewHandle, callback, rect, color);
    }
    void SlotViewFillRectBrush(handler_id viewHandle, const PRect& rect, const PBrushData& brush)
    {
        const auto callback = static_cast<void (PServerView::*)(const PRect&, const PServerBrush&)>(&PServerView::FillRect);
        ForwardToView(viewHandle, callback, rect, ResolveBrush(brush));
    }
    void SlotViewFillRectBrushFrame(handler_id viewHandle, const PRect& rect, const PBrushData& brush, const PRect& brushFrame)
    {
        const auto callback = static_cast<void (PServerView::*)(const PRect&, const PServerBrush&, const PRect&)>(&PServerView::FillRect);
        ForwardToView(viewHandle, callback, rect, ResolveBrush(brush), brushFrame);
    }
    void SlotViewFillCircle(handler_id viewHandle, const PPoint& position, float radius)     { ForwardToView(viewHandle, &PServerView::FillCircle, position, radius); }
    void SlotViewDrawEllipse(handler_id viewHandle, const PRect& rect)                       { ForwardToView(viewHandle, &PServerView::DrawEllipse, rect); }
    void SlotViewDrawPie(handler_id viewHandle, const PRect& rect, float startAngle, float spanAngle) { ForwardToView(viewHandle, &PServerView::DrawPie, rect, startAngle, spanAngle); }
    void SlotViewFillTriangle(handler_id viewHandle, const PPoint& pos1, const PPoint& pos2, const PPoint& pos3) { ForwardToView(viewHandle, &PServerView::FillTriangle, pos1, pos2, pos3); }
    void SlotViewBeginTriangles(handler_id viewHandle, PTriangleMode mode, size_t countHint)  { ForwardToView(viewHandle, &PServerView::BeginTriangles, mode, countHint); }
    void SlotViewAddTriangle(handler_id viewHandle, const PPoint& position)                   { ForwardToView(viewHandle, &PServerView::AddTriangle, position); }
    void SlotViewEndTriangles(handler_id viewHandle)                                          { ForwardToView(viewHandle, &PServerView::EndTriangles); }
    void SlotViewDrawString(handler_id viewHandle, const PBrushData& backgroundBrush, const PString& string)
    {
        SlotViewDrawStringWidth(viewHandle, backgroundBrush, string, std::numeric_limits<float>::infinity(), true);
    }
    void SlotViewDrawStringWidth(
        handler_id viewHandle,
        const PBrushData& backgroundBrush,
        const PString& string,
        float width,
        bool allowPartialCharacter)
    {
        ForwardToView(viewHandle, &PServerView::DrawString, ResolveBrush(backgroundBrush), string, width, allowPartialCharacter);
    }
    void SlotViewScrollBy(handler_id viewHandle, const PPoint& delta)                        { ForwardToView(viewHandle, &PServerView::ScrollBy, delta); }
    void SlotViewCopyRect(handler_id viewHandle, const PRect& srcRect, const PPoint& dstPos)  { ForwardToView(viewHandle, &PServerView::CopyRect, srcRect, dstPos); }
    void SlotViewDrawBitmap(handler_id viewHandle, handle_id bitmapHandle, const PRect& srcRect, const PPoint& dstPos)        { ForwardToView(viewHandle, &PServerView::DrawBitmap, GetBitmap(bitmapHandle), srcRect, dstPos); }
    void SlotViewDrawScaledBitmap(handler_id viewHandle, handle_id bitmapHandle, const PRect& srcRect, const PRect& dstRect)  { ForwardToView(viewHandle, &PServerView::DrawScaledBitmap, GetBitmap(bitmapHandle), srcRect, dstRect); }
    void SlotViewDebugDraw(handler_id viewHandle, PColor color, uint32_t drawFlags)          { ForwardToView(viewHandle, &PServerView::DebugDraw, color, drawFlags); }

    void SlotViewSetBrush(handler_id viewHandle, const PBrushData& brush)
    {
        ForwardToView(viewHandle, &PServerView::SetBrush, ResolveBrush(brush));
    }
    void SlotViewSetBrushOrigin(handler_id viewHandle, const PPoint& origin)
    {
        ForwardToView(viewHandle, &PServerView::SetBrushOrigin, origin);
    }
    void SlotViewSetBackgroundBrush(handler_id viewHandle, const PBrushData& brush)
    {
        ForwardToView(viewHandle, &PServerView::SetBackgroundBrush, ResolveBrush(brush));
    }
    void SlotViewSetBackgroundBrushOrigin(handler_id viewHandle, const PPoint& origin)
    {
        ForwardToView(viewHandle, &PServerView::SetBackgroundBrushOrigin, origin);
    }
    void SlotViewSetColorTransform(handler_id viewHandle, const PColorTransform& transform)
    {
        ForwardToView(viewHandle, &PServerView::SetColorTransform, transform);
    }
    void SlotViewSetDrawingBrushColorTransform(handler_id viewHandle, const PColorTransform& transform)
    {
        ForwardToView(viewHandle, &PServerView::SetDrawingBrushColorTransform, transform);
    }
    void SlotViewSetBackgroundColorTransform(handler_id viewHandle, const PColorTransform& transform)
    {
        ForwardToView(viewHandle, &PServerView::SetBackgroundColorTransform, transform);
    }
    void SlotViewEraseRect(handler_id viewHandle, const PRect& rect)
    {
        ForwardToView(viewHandle, &PServerView::EraseRect, rect);
    }

    template<typename CB, typename... ARGS>
    void ForwardToView(handler_id viewHandle, CB callback, ARGS&&... args)
    {
        Ptr<PServerView> view = m_Server->FindView(viewHandle);
        if (view != nullptr) {
            (*view.*callback)(args...);
        } else {
            p_system_log<PLogSeverity::ERROR>(LogCategoryAppServer, "ServerView::ForwardToView() failed to find view {}.", viewHandle);
        }
    }

    template<typename TDefinition, auto TCallback>
    void RegisterCommand()
    {
        RegisterCommand<TDefinition, TCallback>(std::type_identity<typename TDefinition::ArgumentTypes>());
    }

    template<typename TDefinition, auto TCallback, typename... TArgs>
    void RegisterCommand(std::type_identity<std::tuple<TArgs...>>)
    {
        m_Dispatcher.AddHandler<TDefinition>(this, &ServerApplication::InvokeCommand<TCallback, TArgs...>);
    }

    template<auto TCallback, typename... TArgs>
    void InvokeCommand(TArgs... args)
    {
        try
        {
            (this->*TCallback)(std::forward<TArgs>(args)...);
        }
        // Keep command errors separate from failures decoding their arguments.
        PERROR_CATCH([this](PErrorCode error) { m_CommandError = error; });
    }

    template<typename TDefinition, typename... TArgs>
    bool SendMessage(bool reply, TArgs&&... args) noexcept
    {
        if (m_Terminal)
        {
            set_last_error(EPIPE);
            return false;
        }
        try
        {
            const size_t argumentSize = PAppserverInvoker<TDefinition>::GetSize(args...);
            if (argumentSize > PAPPSERVER_MSG_PAYLOAD_SIZE)
            {
                if (reply) {
                    Disconnect();
                }
                set_last_error(EMSGSIZE);
                return false;
            }
            const size_t                        messageSize = sizeof(AppserverMessage) + argumentSize;
            alignas(std::max_align_t) uint8_t   messageBuffer[messageSize];
            AppserverMessage*                   message     = reinterpret_cast<AppserverMessage*>(messageBuffer);
            message->Length = uint32_t(messageSize);
            message->Code = TDefinition::HandlerID;
            PAppserverInvoker<TDefinition> invoker;
            invoker(message + 1, argumentSize, std::forward<TArgs>(args)...);
            if (reply)
            {
                SendReplyMessage({messageBuffer, messageSize});
                return true;
            }
            return SendEventMessage({messageBuffer, messageSize});
        }
        PERROR_CATCH(([this, reply](PErrorCode error)
        {
            if (reply) {
                Disconnect();
            }
            set_last_error(std::to_underlying(error));
        }));
        return false;
    }

    // Accessed only by the application-server looper.
    static handle_id s_NextFontHandle;

    static constexpr size_t MAX_PENDING_EVENTS = 1000;

    ApplicationServer*                  m_Server;
    PAppserverMessageReader             m_RequestReader;
    PRPCDispatcher                      m_Dispatcher;
    std::deque<std::vector<uint8_t>>    m_PendingEvents;

    std::map<handle_id, Ptr<PSrvBitmap>>            m_BitmapMap;
    std::map<PImageID, Ptr<PServerImage>>           m_ImageMap;
    std::map<handle_id, Ptr<PServerFontInstance>>   m_FontMap;

    size_t      m_EventOffset               = 0;
    int         m_RequestDescriptor;
    int         m_ReplyDescriptor;
    int         m_EventDescriptor;
    handle_id   m_NextBitmapHandle          = 1;
    PErrorCode  m_CommandError              = PErrorCode::Success;
    bool        m_RequestStreamReadReady    = false;
    bool        m_EventStreamWriteReady     = false;
    bool        m_IsWindowManager           = false;
    bool        m_Terminal                  = false;

    ServerApplication(const ServerApplication&) = delete;
    ServerApplication& operator=(const ServerApplication&) = delete;
};
