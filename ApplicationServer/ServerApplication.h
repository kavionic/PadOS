// This file is part of PadOS.
//
// Copyright (c) 2018-2026 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////
// Created: 28.03.2018 20:48:36

#pragma once


#include <limits>
#include <System/ExceptionHandling.h>
#include "Threads/EventHandler.h"
#include "Utils/MessagePort.h"
#include "Math/Rect.h"

#include "ApplicationServer/ApplicationServer.h"
#include "ServerView.h"


class ServerApplication : public PEventHandler, public SignalTarget
{
public:
    ServerApplication(ApplicationServer* server, const PString& name, port_id clientPort);
    ~ServerApplication();
    
    virtual bool HandleMessage(int32_t code, const void* data, size_t length) override;
    
    port_id         GetClientPort() const { return m_ClientPort; }

    Ptr<PSrvBitmap> GetBitmap(handle_id bitmapHandle) const;
    PServerBrush ResolveBrush(const PBrushData& data) const;
    Ptr<PServerFontInstance> GetFont(handle_id fontHandle) const;
    void SetPointerCapture(PPointerID pointerID, Ptr<PServerView> rootView, PPointerCaptureID captureID, PPointerCaptureRequestID requestID, PPointerCaptureMode mode);
    void ReleasePointerCapture(PPointerID pointerID, PPointerCaptureID captureID);
    void HandlePointerCaptureRequestReply(PPointerID pointerID, PPointerCaptureRequestID requestID, Ptr<PServerView> rootView, PPointerCaptureID captureID, const PPointerEvent& pointerEvent);
    void HandlePointerCaptureLost(PPointerID pointerID, PPointerCaptureID captureID, PPointerCaptureLostReason reason);

private:
    handle_id AllocateBitmapHandle();
    handle_id AllocateFontHandle();

    void ProcessMessage(int32_t code, const void* data, size_t length);
    bool CanDeferRegionUpdate(int32_t messageCode) const;
    void UpdateRegions();
    Ptr<PServerView> GetCommonInvalidView(Ptr<PServerView> currentInvalidRoot, Ptr<PServerView> newInvalidView) const;
    void UpdateLowestInvalidView(Ptr<PServerView> view);

    void SlotCreateView(port_id replyPort,
                        handler_id replyTarget,
                        handler_id parentHandle,
                        PViewDockType dockType,
                        size_t index,
                        const PString& name,
                        const PRect& frame,
                        const PPoint& scrollOffset,
                        PViewFlags flags,
                        PViewHitMode hitMode,
                        int32_t hideCount,
                        PFocusKeyboardMode focusKeyboardMode,
                        PDrawingMode drawingMode,
                        float       penWidth,
                        PCapStyle    capStyle,
                        PJointStyle  jointStyle,
                        float        miterLimit,
                        const std::vector<float>& dashPattern,
                        float        dashOffset,
                        handle_id    fontHandle,
                        const PBrushData& backgroundBrush,
                        const PBrushData& drawingBrush,
                        PColor fgColor,
                        const PPoint& backgroundBrushOrigin,
                        const PPoint& drawingBrushOrigin,
                        const PColorTransform& colorTransform,
                        const PColorTransform& drawingBrushColorTransform,
                        const PColorTransform& backgroundColorTransform);
    void SlotDeleteView(handler_id clientHandle);
    void SlotSetPointerCapture(handler_id rootViewHandle, PPointerID pointerID, PPointerCaptureID captureID, PPointerCaptureRequestID requestID, PPointerCaptureMode mode);
    void SlotReleasePointerCapture(PPointerID pointerID, PPointerCaptureID captureID);
    void SlotSetKeyboardFocus(handler_id clientHandle, bool focus);
    void SlotCreateBitmap(port_id replyPort, int width, int height, PEColorSpace colorSpace, void* raster, size_t bytesPerRow, uint32_t flags);
    void SlotLoadBitmap(port_id replyPort, const PString& path);
    void SlotDeleteBitmap(handle_id bitmapHandle);
    void SlotDefineImage(PImageID imageID, handle_id bitmapHandle, const PImageDescription& description);
    void SlotDeleteImage(PImageID imageID);
    void SlotCreateFont(port_id replyPort, const PFontDescription& description);
    void SlotDeleteFont(handle_id fontHandle);
    void SlotMeasureFont(
        port_id replyPort,
        handle_id fontHandle,
        const PString& text,
        float width,
        bool includeLast,
        uint32_t previousGlyph);
    void SlotPushMouseCursor(PMouseCursorToken token, PMouseCursorID cursorID);
    void SlotPopMouseCursor(PMouseCursorToken token);
    void SlotViewSetFrame(handler_id clientHandle, const PRect& frame, handler_id requestingClient);
    void SlotViewSetFlags(handler_id viewHandle, PViewFlags flags);
    void SlotViewInvalidate(handler_id clientHandle, const PIRect& frame);
    void SlotViewInvalidateFull(handler_id viewHandle, bool recursive);
    void SlotViewAddChild(size_t index, handler_id viewHandle, handler_id childHandle, handler_id managerHandle);
    void SlotViewSetDrawRegion(handler_id viewHandle, bool enabled, const std::vector<PIRect>& rectangles);
    void SlotSync(port_id replyPort);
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

    ApplicationServer*  m_Server;
    port_id             m_ClientPort;
    
    Ptr<PServerView> m_LowestInvalidView;
    bool            m_HaveInvalidRegions = false;

    handle_id                           m_NextBitmapHandle = 1;
    std::map<handle_id, Ptr<PSrvBitmap>> m_BitmapMap;
    std::map<PImageID, Ptr<PServerImage>> m_ImageMap;
    std::map<handle_id, Ptr<PServerFontInstance>> m_FontMap;

    // Accessed only by the application-server looper.
    static handle_id s_NextFontHandle;

    ASSync                      RSSync;
    ASCreateView                RSCreateView;
    ASDeleteView                RSDeleteView;
    ASSetPointerCapture         RSSetPointerCapture;
    ASReleasePointerCapture     RSReleasePointerCapture;
    ASSetKeyboardFocus          RSSetKeyboardFocus;
    ASCreateBitmap              RSCreateBitmap;
    ASLoadBitmap                RSLoadBitmap;
    ASDeleteBitmap              RSDeleteBitmap;
    ASDefineImage RSDefineImage;
    ASDeleteImage RSDeleteImage;
    ASCreateFont                RSCreateFont;
    ASDeleteFont                RSDeleteFont;
    ASMeasureFont               RSMeasureFont;
    ASPushMouseCursor           RSPushMouseCursor;
    ASPopMouseCursor            RSPopMouseCursor;
    ASViewSetFrame              RSViewSetFrame;
    ASViewSetFlags              RSViewSetFlags;
    ASViewInvalidate            RSViewInvalidate;
    ASViewInvalidateFull        RSViewInvalidateFull;
    ASViewAddChild              RSViewAddChild;
    ASViewSetDrawRegion         RSViewSetDrawRegion;
    ASViewToggleDepth           RSViewToggleDepth;
    ASViewBeginUpdate           RSViewBeginUpdate;
    ASViewEndUpdate             RSViewEndUpdate;
    ASViewShow                  RSViewShow;
    ASViewSetHitMode            RSViewSetHitMode;
    ASViewSetFgColor            RSViewSetFgColor;
    ASViewSetBrush              RSViewSetBrush;
    ASViewSetBrushOrigin        RSViewSetBrushOrigin;
    ASViewSetBackgroundBrush    RSViewSetBackgroundBrush;
    ASViewSetBackgroundBrushOrigin RSViewSetBackgroundBrushOrigin;
    ASViewSetColorTransform RSViewSetColorTransform;
    ASViewSetDrawingBrushColorTransform RSViewSetDrawingBrushColorTransform;
    ASViewSetBackgroundColorTransform RSViewSetBackgroundColorTransform;
    ASViewEraseRect RSViewEraseRect;
    ASViewSetFocusKeyboardMode  RSViewSetFocusKeyboardMode;
    ASViewSetDrawingMode        RSViewSetDrawingMode;
    ASViewSetFont               RSViewSetFont;
    ASViewSetPenWidth           RSViewSetPenWidth;
    ASViewSetCapStyle           RSViewSetCapStyle;
    ASViewSetJointStyle         RSViewSetJointStyle;
    ASViewSetMiterLimit         RSViewSetMiterLimit;
    ASViewSetDashPattern        RSViewSetDashPattern;
    ASViewSetDashOffset         RSViewSetDashOffset;
    ASViewBeginPolyline         RSViewBeginPolyline;
    ASViewAddPolylinePoint      RSViewAddPolylinePoint;
    ASViewEndPolyline           RSViewEndPolyline;
    ASViewMovePenTo             RSViewMovePenTo;
    ASViewDrawLine1             RSViewDrawLine1;
    ASViewDrawLine2             RSViewDrawLine2;
    ASViewDrawRect              RSViewDrawRect;
    ASViewFillRect              RSViewFillRect;
    ASViewFillRectBrush         RSViewFillRectBrush;
    ASViewFillRectBrushFrame    RSViewFillRectBrushFrame;
    ASViewFillCircle            RSViewFillCircle;
    ASViewDrawEllipse           RSViewDrawEllipse;
    ASViewDrawPie               RSViewDrawPie;
    ASViewFillTriangle          RSViewFillTriangle;
    ASViewBeginTriangles        RSViewBeginTriangles;
    ASViewAddTriangle           RSViewAddTriangle;
    ASViewEndTriangles          RSViewEndTriangles;
    ASViewDrawString            RSViewDrawString;
    ASViewDrawStringWidth       RSViewDrawStringWidth;
    ASViewScrollBy              RSViewScrollBy;
    ASViewCopyRect              RSViewCopyRect;
    ASViewDrawBitmap            RSViewDrawBitmap;
    ASViewDrawScaledBitmap      RSViewDrawScaledBitmap;
    ASViewDebugDraw             RSViewDebugDraw;
    
    ServerApplication(const ServerApplication&) = delete;
    ServerApplication& operator=(const ServerApplication&) = delete;
};
