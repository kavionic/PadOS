// This file is part of PadOS.
//
// Copyright (c) 2018 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////
// Created: 17.03.2018 22:45:33

#pragma once

#include <inttypes.h>
#include <vector>

#include <Signals/RemoteSignal.h>
#include <Utils/MessagePort.h>
#include <GUI/GUIEvent.h>
#include <GUI/Color.h>
#include <GUI/ColorTransform.h>
#include <GUI/GUIDefines.h>
#include <GUI/MouseCursor.h>
#include <ApplicationServer/KeyboardProtocol.h>
#include <ApplicationServer/FontProtocol.h>
#include <ApplicationServer/GUIStyleProtocol.h>
#include <GUI/BrushTypes.h>

class PString;

class PRect;

enum class PViewDockType : int32_t;
enum class PViewHitMode : uint8_t;
enum class PFocusKeyboardMode : uint8_t;

enum class PPointerRootViewUpdateType : uint8_t
{
    Reevaluate,
    Exited
};

port_id p_get_appserver_port();
port_id p_get_window_manager_port();

typedef int32_t app_handle;

template<typename SIGNAL, typename... ARGS>
bool p_post_to_window_manager(handler_id targetHandler, ARGS&&... args)
{
    return p_post_to_remotesignal<SIGNAL>(p_get_window_manager_port(), targetHandler, TimeValNanos::infinit, args...);
}

namespace PAppserverProtocol
{
    enum Type
    {
        NONE,
        // Appserver messages:
        MESSAGE_BUNDLE,
        REGISTER_APPLICATION,
        UNREGISTER_APPLICATION,
        VIRTUAL_KEYBOARD_EVENT,

        // Application messages:
        SYNC,
        CREATE_VIEW,
        DELETE_VIEW,
        SET_POINTER_CAPTURE,
        RELEASE_POINTER_CAPTURE,
        SET_KEYBOARD_FOCUS,
        CREATE_BITMAP,
        DELETE_BITMAP,
        LOAD_BITMAP,
        CREATE_FONT,
        DELETE_FONT,
        MEASURE_FONT,
        PUSH_MOUSE_CURSOR,
        POP_MOUSE_CURSOR,

        // View messages:
        VIEW_SET_FRAME,
        VIEW_SET_FLAGS,
        VIEW_INVALIDATE,
        VIEW_INVALIDATE_FULL,
        VIEW_ADD_CHILD,
        VIEW_SET_DRAW_REGION,
        VIEW_SET_SHAPE_REGION,
        VIEW_TOGGLE_DEPTH,
                
        VIEW_BEGIN_UPDATE,
        VIEW_END_UPDATE,
        VIEW_SHOW,
        VIEW_SET_HIT_MODE,
        VIEW_SET_FOCUS_KEYBOARD_MODE,
        VIEW_SET_DRAWING_MODE,
        VIEW_SET_FG_COLOR,
        VIEW_SET_COLOR_TRANSFORM,
        VIEW_SET_FONT,
        VIEW_MOVE_PEN_TO,
        VIEW_SET_PEN_WIDTH,
        VIEW_SET_BRUSH,
        VIEW_SET_BRUSH_ORIGIN,
        VIEW_SET_DRAWING_BRUSH_COLOR_TRANSFORM,
        VIEW_SET_BACKGROUND_BRUSH,
        VIEW_SET_BACKGROUND_BRUSH_ORIGIN,
        VIEW_SET_BACKGROUND_COLOR_TRANSFORM,
        VIEW_DRAW_LINE1,
        VIEW_DRAW_LINE2,
        VIEW_DRAW_RECT,
        VIEW_FILL_RECT,
        VIEW_FILL_RECT_BRUSH,
        VIEW_FILL_RECT_BRUSH_FRAME,
        VIEW_ERASE_RECT,
        VIEW_FILL_CIRCLE,
        VIEW_DRAW_ELLIPSE,
        VIEW_DRAW_PIE,
        VIEW_FILL_TRIANGLE,
        VIEW_BEGIN_TRIANGLES,
        VIEW_ADD_TRIANGLE,
        VIEW_END_TRIANGLES,
        VIEW_DRAW_STRING,
        VIEW_DRAW_STRING_WIDTH,
        VIEW_SCROLL_BY,
        VIEW_COPY_RECT,
        VIEW_DRAW_BITMAP,
        VIEW_DRAW_SCALED_BITMAP,
        VIEW_DEBUG_DRAW,
        VIEW_SET_CAP_STYLE,
        VIEW_SET_JOINT_STYLE,
        VIEW_SET_MITER_LIMIT,
        VIEW_SET_DASH_PATTERN,
        VIEW_SET_DASH_OFFSET,
        VIEW_BEGIN_POLYLINE,
        VIEW_ADD_POLYLINE_POINT,
        VIEW_END_POLYLINE,

        // Appserver -> view reply messages:
        REGISTER_APPLICATION_REPLY,
        CREATE_VIEW_REPLY,
        CREATE_BITMAP_REPLY,
        LOAD_BITMAP_REPLY,
        PAINT_VIEW,
        VIEW_FRAME_CHANGED,
        VIEW_SCREEN_POSITION_CHANGED,
        VIEW_FOCUS_CHANGED,
        
        // Appserver <-> Window manager messages:
        WINDOW_MANAGER_REGISTER_VIEW,
        WINDOW_MANAGER_UNREGISTER_VIEW,
        WINDOW_MANAGER_ENABLE_VKEYBOARD,
        WINDOW_MANAGER_DISABLE_VKEYBOARD,
        
        // Appserver -> application messages:
        SYNC_REPLY,
        CREATE_FONT_REPLY,
        MEASURE_FONT_REPLY,
        HANDLE_POINTER_EVENT,
        HANDLE_POINTER_CAPTURE_REQUEST_REPLY,
        HANDLE_POINTER_CAPTURE_LOST,
        UPDATE_POINTER_ROOT_VIEW,
        HANDLE_KEYBOARD_EVENT,
        GET_KEYBOARD_LAYOUTS,
        GET_KEYBOARD_CONFIGURATION,
        SET_KEYBOARD_CONFIGURATION,
        KEYBOARD_LAYOUTS_REPLY,
        KEYBOARD_CONFIGURATION_REPLY,
        DEFINE_IMAGE,
        DELETE_IMAGE,
        GET_GUI_STYLES,
        GET_GUI_STYLE_CONFIGURATION,
        SET_GUI_STYLE_CONFIGURATION,
        GET_GUI_STYLES_REPLY,
        GUI_STYLE_CONFIGURATION_REPLY,
        GUI_STYLE_CHANGED,
    };
}

static const int PAPPSERVER_MSG_BUFFER_SIZE = 1024 * 8;

struct AppserverMessage
{
    int32_t    m_Length;
    handler_id m_TargetHandler;
    int32_t    m_Code;
};

struct MsgCreateViewReply
{
    handler_id m_ViewHandle;
    PPoint     m_ScreenPosition;
};

struct MsgCreateBitmapReply
{
    handler_id  m_BitmapHandle = INVALID_HANDLE;
    uint8_t*    m_Framebuffer = nullptr;
    size_t      m_BytesPerRow = 0;
};

struct MsgLoadBitmapReply
{
    handle_id       BitmapHandle = INVALID_HANDLE;
    const uint8_t*  Framebuffer = nullptr;
    size_t          BytesPerRow = 0;
    PIRect          Bounds;
    PEColorSpace    ColorSpace  = PEColorSpace::NO_COLOR_SPACE;
    PErrorCode      Error       = PErrorCode::Success;
};

using ASRegisterApplication = PRemoteSignal<PAppserverProtocol::REGISTER_APPLICATION, void(port_id replyPort, port_id clientPort, const PString& name)>;
using ASRegisterApplicationReply = PRemoteSignal<PAppserverProtocol::REGISTER_APPLICATION_REPLY,
    void(handler_id serverHandle, const PString& style, const PString& variant)>;
using ASUnregisterApplication = PRemoteSignal<PAppserverProtocol::UNREGISTER_APPLICATION, void(handler_id applicationHandle)>;
using ASVirtualKeyboardEvent = PRemoteSignal<PAppserverProtocol::VIRTUAL_KEYBOARD_EVENT,
    void(const PKeyEvent& keyEvent, const PString& text)>;
using ASSync                = PRemoteSignal<PAppserverProtocol::SYNC,                 void(port_id replyPort)>;

using ASCreateView = PRemoteSignal<PAppserverProtocol::CREATE_VIEW,
    void(
        port_id           replyPort,
        handler_id        replyTarget,
        handler_id        parent,
        PViewDockType      dockType,
        size_t            index,
        const PString&    name,
        const PRect&       frame,
        const PPoint&      scrollOffset,
        PViewFlags        flags,
        PViewHitMode      hitMode,
        int32_t           hideCount,
        PFocusKeyboardMode focusKeyboardMode,
        PDrawingMode       drawingMode,
        float             penWidth,
        PCapStyle          capStyle,
        PJointStyle        jointStyle,
        float              miterLimit,
        const std::vector<float>& dashPattern,
        float              dashOffset,
        handle_id          fontHandle,
        const PBrushData& backgroundBrush,
        const PBrushData& drawingBrush,
        PColor             fgColor,
        const PPoint&      backgroundBrushOrigin,
        const PPoint&      drawingBrushOrigin,
        const PColorTransform& colorTransform,
        const PColorTransform& drawingBrushColorTransform,
        const PColorTransform& backgroundColorTransform
    )
>;

using ASDeleteView = PRemoteSignal<PAppserverProtocol::DELETE_VIEW, void(handler_id viewHandle)>;

using ASSetPointerCapture = PRemoteSignal<PAppserverProtocol::SET_POINTER_CAPTURE,
    void(
        handler_id                 rootViewHandle,
        PPointerID                 pointerID,
        PPointerCaptureID          captureID,
        PPointerCaptureRequestID   requestID,
        PPointerCaptureMode        mode
        )
>;
using ASReleasePointerCapture = PRemoteSignal<PAppserverProtocol::RELEASE_POINTER_CAPTURE, void(PPointerID pointerID, PPointerCaptureID captureID)>;

using ASSetKeyboardFocus = PRemoteSignal<PAppserverProtocol::SET_KEYBOARD_FOCUS,
    void(
        handler_id viewHandle,
        bool focus // 'true' for set, 'false' for clear focus.
        )
>; 

using ASCreateBitmap = PRemoteSignal<PAppserverProtocol::CREATE_BITMAP,
    void(
        port_id     replyPort,
        int32_t     width,
        int32_t     height,
        PEColorSpace colorSpace,
        void*       raster,
        size_t      bytesPerRow,
        uint32_t    flags
        )
>;

using ASLoadBitmap = PRemoteSignal<PAppserverProtocol::LOAD_BITMAP, void(port_id replyPort, const PString& path)>;

using ASDeleteBitmap        = PRemoteSignal<PAppserverProtocol::DELETE_BITMAP,        void(handler_id handle)>;
using ASPushMouseCursor     = PRemoteSignal<PAppserverProtocol::PUSH_MOUSE_CURSOR,    void(PMouseCursorToken token, PMouseCursorID cursorID)>;
using ASPopMouseCursor      = PRemoteSignal<PAppserverProtocol::POP_MOUSE_CURSOR,     void(PMouseCursorToken token)>;
using ASDefineImage = PRemoteSignal<PAppserverProtocol::DEFINE_IMAGE,
    void(PImageID imageID, handle_id bitmapHandle, const PImageDescription& description)>;
using ASDeleteImage = PRemoteSignal<PAppserverProtocol::DELETE_IMAGE, void(PImageID imageID)>;
using ASViewSetBrush = PRemoteSignal<PAppserverProtocol::VIEW_SET_BRUSH, void(handler_id viewHandle, const PBrushData& brush)>;
using ASViewSetBrushOrigin = PRemoteSignal<PAppserverProtocol::VIEW_SET_BRUSH_ORIGIN, void(handler_id viewHandle, const PPoint& origin)>;
using ASViewSetBackgroundBrush = PRemoteSignal<PAppserverProtocol::VIEW_SET_BACKGROUND_BRUSH, void(handler_id viewHandle, const PBrushData& brush)>;
using ASViewSetBackgroundBrushOrigin = PRemoteSignal<PAppserverProtocol::VIEW_SET_BACKGROUND_BRUSH_ORIGIN,
    void(handler_id viewHandle, const PPoint& origin)>;
using ASViewSetColorTransform = PRemoteSignal<PAppserverProtocol::VIEW_SET_COLOR_TRANSFORM, void(handler_id viewHandle, const PColorTransform& transform)>;
using ASViewSetDrawingBrushColorTransform = PRemoteSignal<PAppserverProtocol::VIEW_SET_DRAWING_BRUSH_COLOR_TRANSFORM,
    void(handler_id viewHandle, const PColorTransform& transform)>;
using ASViewSetBackgroundColorTransform = PRemoteSignal<PAppserverProtocol::VIEW_SET_BACKGROUND_COLOR_TRANSFORM,
    void(handler_id viewHandle, const PColorTransform& transform)>;
using ASViewEraseRect = PRemoteSignal<PAppserverProtocol::VIEW_ERASE_RECT, void(handler_id viewHandle, const PRect& rect)>;

using ASViewSetFrame        = PRemoteSignal<PAppserverProtocol::VIEW_SET_FRAME,       void(handler_id viewHandle, const PRect& frame, handler_id requestingClient)>;
using ASViewSetFlags = PRemoteSignal<PAppserverProtocol::VIEW_SET_FLAGS, void(handler_id viewHandle, PViewFlags flags)>;
using ASViewInvalidate      = PRemoteSignal<PAppserverProtocol::VIEW_INVALIDATE,      void(handler_id viewHandle, const PIRect& frame)>;
using ASViewInvalidateFull  = PRemoteSignal<PAppserverProtocol::VIEW_INVALIDATE_FULL, void(handler_id viewHandle, bool recursive)>;
using ASViewAddChild        = PRemoteSignal<PAppserverProtocol::VIEW_ADD_CHILD,       void(size_t index, handler_id viewHandle, handler_id childHandle, handler_id managerHandle)>;
using ASViewSetDrawRegion = PRemoteSignal<PAppserverProtocol::VIEW_SET_DRAW_REGION,
    void(handler_id viewHandle, bool enabled, const std::vector<PIRect>& rectangles)>;
using ASViewToggleDepth     = PRemoteSignal<PAppserverProtocol::VIEW_TOGGLE_DEPTH,    void(handler_id viewHandle)>;
using ASViewBeginUpdate     = PRemoteSignal<PAppserverProtocol::VIEW_BEGIN_UPDATE,    void(handler_id viewHandle)>;
using ASViewEndUpdate       = PRemoteSignal<PAppserverProtocol::VIEW_END_UPDATE,      void(handler_id viewHandle)>;
using ASViewShow            = PRemoteSignal<PAppserverProtocol::VIEW_SHOW,            void(handler_id viewHandle, bool show)>;
using ASViewSetHitMode      = PRemoteSignal<PAppserverProtocol::VIEW_SET_HIT_MODE,    void(handler_id viewHandle, PViewHitMode mode)>;
using ASViewSetFocusKeyboardMode= PRemoteSignal<PAppserverProtocol::VIEW_SET_FOCUS_KEYBOARD_MODE, void(handler_id viewHandle, PFocusKeyboardMode mode)>;
using ASViewSetDrawingMode  = PRemoteSignal<PAppserverProtocol::VIEW_SET_DRAWING_MODE,    void(handler_id viewHandle, PDrawingMode Mode)>;
using ASViewSetFgColor      = PRemoteSignal<PAppserverProtocol::VIEW_SET_FG_COLOR,        void(handler_id viewHandle, PColor color)>;
using ASViewSetFont         = PRemoteSignal<PAppserverProtocol::VIEW_SET_FONT, void(handler_id viewHandle, handle_id fontHandle)>;
using ASViewMovePenTo       = PRemoteSignal<PAppserverProtocol::VIEW_MOVE_PEN_TO,         void(handler_id viewHandle, const PPoint pos)>;
using ASViewSetPenWidth     = PRemoteSignal<PAppserverProtocol::VIEW_SET_PEN_WIDTH,       void(handler_id viewHandle, float width)>;

using ASViewDrawLine1       = PRemoteSignal<PAppserverProtocol::VIEW_DRAW_LINE1,          void(handler_id viewHandle, const PPoint& position)>;
using ASViewDrawLine2       = PRemoteSignal<PAppserverProtocol::VIEW_DRAW_LINE2,          void(handler_id viewHandle, const PPoint& pos1, const PPoint& pos2)>;
using ASViewDrawRect = PRemoteSignal<PAppserverProtocol::VIEW_DRAW_RECT, void(handler_id viewHandle, const PRect& rect)>;
using ASViewFillRect        = PRemoteSignal<PAppserverProtocol::VIEW_FILL_RECT,           void(handler_id viewHandle, const PRect& rect, PColor color)>;
using ASViewFillRectBrush = PRemoteSignal<PAppserverProtocol::VIEW_FILL_RECT_BRUSH,
    void(
        handler_id viewHandle,
        const PRect& rect,
        const PBrushData& brush)>;
using ASViewFillRectBrushFrame = PRemoteSignal<PAppserverProtocol::VIEW_FILL_RECT_BRUSH_FRAME,
    void(
        handler_id viewHandle,
        const PRect& rect,
        const PBrushData& brush,
        const PRect& brushFrame)>;
using ASViewFillCircle      = PRemoteSignal<PAppserverProtocol::VIEW_FILL_CIRCLE,         void(handler_id viewHandle, const PPoint& position, float radius)>;
using ASViewDrawEllipse     = PRemoteSignal<PAppserverProtocol::VIEW_DRAW_ELLIPSE,        void(handler_id viewHandle, const PRect& rect)>;
using ASViewDrawPie         = PRemoteSignal<PAppserverProtocol::VIEW_DRAW_PIE,            void(handler_id viewHandle, const PRect& rect, float startAngle, float spanAngle)>;
using ASViewFillTriangle    = PRemoteSignal<PAppserverProtocol::VIEW_FILL_TRIANGLE,       void(handler_id viewHandle, const PPoint& pos1, const PPoint& pos2, const PPoint& pos3)>;
using ASViewBeginTriangles  = PRemoteSignal<PAppserverProtocol::VIEW_BEGIN_TRIANGLES,     void(handler_id viewHandle, PTriangleMode mode, size_t countHint)>;
using ASViewAddTriangle     = PRemoteSignal<PAppserverProtocol::VIEW_ADD_TRIANGLE,        void(handler_id viewHandle, const PPoint& position)>;
using ASViewEndTriangles    = PRemoteSignal<PAppserverProtocol::VIEW_END_TRIANGLES,       void(handler_id viewHandle)>;
using ASViewDrawString = PRemoteSignal<PAppserverProtocol::VIEW_DRAW_STRING,
    void(handler_id viewHandle, const PBrushData& backgroundBrush, const PString& string)>;
using ASViewDrawStringWidth = PRemoteSignal<PAppserverProtocol::VIEW_DRAW_STRING_WIDTH,
    void(handler_id viewHandle, const PBrushData& backgroundBrush, const PString& string, float width, bool allowPartialCharacter)>;
using ASViewScrollBy        = PRemoteSignal<PAppserverProtocol::VIEW_SCROLL_BY,           void(handler_id viewHandle, const PPoint& delta)>;
using ASViewCopyRect        = PRemoteSignal<PAppserverProtocol::VIEW_COPY_RECT,           void(handler_id viewHandle, const PRect& srcRect, const PPoint& dstPos)>;
using ASViewDrawBitmap      = PRemoteSignal<PAppserverProtocol::VIEW_DRAW_BITMAP,         void(handler_id viewHandle, handle_id bitmapHandle, const PRect& srcRect, const PPoint& dstPos)>;
using ASViewDrawScaledBitmap= PRemoteSignal<PAppserverProtocol::VIEW_DRAW_SCALED_BITMAP,  void (handler_id viewHandle, handle_id bitmapHandle, const PRect& srcRect, const PRect& dstRect)>;
using ASViewDebugDraw       = PRemoteSignal<PAppserverProtocol::VIEW_DEBUG_DRAW,          void(handler_id viewHandle, PColor renderColor, uint32_t drawFlags)>;
using ASPaintView           = PRemoteSignal<PAppserverProtocol::PAINT_VIEW,               void(handler_id viewHandle, const PRect& updateRect)>;
using ASViewFrameChanged    = PRemoteSignal<PAppserverProtocol::VIEW_FRAME_CHANGED,       void(handler_id viewHandle, const PRect& frame)>;
using ASViewScreenPositionChanged = PRemoteSignal<PAppserverProtocol::VIEW_SCREEN_POSITION_CHANGED, void(handler_id viewHandle, const PPoint& screenPosition)>;
using ASViewFocusChanged    = PRemoteSignal<PAppserverProtocol::VIEW_FOCUS_CHANGED,       void(handler_id viewHandle, bool hasFocus)>;


using ASWindowManagerRegisterView       = PRemoteSignal<PAppserverProtocol::WINDOW_MANAGER_REGISTER_VIEW,     void(handler_id viewHandle, PViewDockType dockType, const PString& name, const PRect& frame)>;
using ASWindowManagerUnregisterView     = PRemoteSignal<PAppserverProtocol::WINDOW_MANAGER_UNREGISTER_VIEW,   void(handler_id viewHandle)>;
using ASWindowManagerEnableVKeyboard    = PRemoteSignal<PAppserverProtocol::WINDOW_MANAGER_ENABLE_VKEYBOARD,  void(const PRect& focusViewEditArea, bool numerical)>;
using ASWindowManagerDisableVKeyboard   = PRemoteSignal<PAppserverProtocol::WINDOW_MANAGER_DISABLE_VKEYBOARD>;

using ASSyncReply = PRemoteSignal<PAppserverProtocol::SYNC_REPLY>;
                                        
using ASHandlePointerEvent = PRemoteSignal<PAppserverProtocol::HANDLE_POINTER_EVENT, void(handler_id viewHandle, const PPointerEvent& pointerEvent, PPointerCaptureID captureID)>;
using ASHandlePointerCaptureRequestReply = PRemoteSignal<PAppserverProtocol::HANDLE_POINTER_CAPTURE_REQUEST_REPLY, void(PPointerID pointerID, PPointerCaptureRequestID requestID, handler_id rootViewHandle, PPointerCaptureID captureID, const PPointerEvent& pointerEvent)>;
using ASHandlePointerCaptureLost = PRemoteSignal<PAppserverProtocol::HANDLE_POINTER_CAPTURE_LOST, void(PPointerID pointerID, PPointerCaptureID captureID, PPointerCaptureLostReason reason)>;
using ASUpdatePointerRootView = PRemoteSignal<PAppserverProtocol::UPDATE_POINTER_ROOT_VIEW, void(handler_id rootViewHandle, const PPointerEvent& pointerEvent, PPointerRootViewUpdateType updateType)>;

using ASHandleKeyboardEvent = PRemoteSignal<PAppserverProtocol::HANDLE_KEYBOARD_EVENT,
    void(
        handler_id viewHandle,
        const PKeyEvent& keyEvent,
        const PString& text
        )
>;

using ASViewSetCapStyle      = PRemoteSignal<PAppserverProtocol::VIEW_SET_CAP_STYLE,        void(handler_id viewHandle, PCapStyle style)>;
using ASViewSetJointStyle    = PRemoteSignal<PAppserverProtocol::VIEW_SET_JOINT_STYLE,      void(handler_id viewHandle, PJointStyle style)>;
using ASViewSetMiterLimit    = PRemoteSignal<PAppserverProtocol::VIEW_SET_MITER_LIMIT,      void(handler_id viewHandle, float limit)>;
using ASViewSetDashPattern   = PRemoteSignal<PAppserverProtocol::VIEW_SET_DASH_PATTERN,     void(handler_id viewHandle, const std::vector<float>& pattern)>;
using ASViewSetDashOffset    = PRemoteSignal<PAppserverProtocol::VIEW_SET_DASH_OFFSET,      void(handler_id viewHandle, float offset)>;
using ASViewBeginPolyline    = PRemoteSignal<PAppserverProtocol::VIEW_BEGIN_POLYLINE,       void(handler_id viewHandle)>;
using ASViewAddPolylinePoint = PRemoteSignal<PAppserverProtocol::VIEW_ADD_POLYLINE_POINT,   void(handler_id viewHandle, const PPoint& point)>;
using ASViewEndPolyline      = PRemoteSignal<PAppserverProtocol::VIEW_END_POLYLINE,         void(handler_id viewHandle)>;

// Catalog requests return one bounded page; request the next page using firstIndex + layouts.size().
static constexpr size_t KEYBOARD_LAYOUT_PAGE_SIZE = 16;

using ASGetKeyboardLayouts = PRemoteSignal<PAppserverProtocol::GET_KEYBOARD_LAYOUTS, void(port_id replyPort, uint32_t requestID, uint32_t firstIndex)>;

using ASGetKeyboardConfiguration = PRemoteSignal<PAppserverProtocol::GET_KEYBOARD_CONFIGURATION,
    void(
        port_id replyPort,
        uint32_t requestID
        )
>;

using ASSetKeyboardConfiguration = PRemoteSignal<PAppserverProtocol::SET_KEYBOARD_CONFIGURATION,
    void(
        port_id replyPort,
        uint32_t requestID,
        const PString& layout,
        const PString& variant,
        const PString& options
        )
>;
using ASKeyboardLayoutsReply = PRemoteSignal<PAppserverProtocol::KEYBOARD_LAYOUTS_REPLY,
    void(
        uint32_t requestID,
        PErrorCode error,
        uint32_t firstIndex,
        uint32_t totalCount,
        const std::vector<PKeyboardLayoutInfo>& layouts
        )
>;
using ASKeyboardConfigurationReply = PRemoteSignal<PAppserverProtocol::KEYBOARD_CONFIGURATION_REPLY,
    void(
        uint32_t requestID,
        PErrorCode error,
        const PString& layout,
        const PString& variant,
        const PString& options
        )
>;

// Style catalog replies fit within the application message buffer.
static constexpr size_t GUI_STYLE_PAGE_SIZE = 16;

using ASGetGUIStyles = PRemoteSignal<PAppserverProtocol::GET_GUI_STYLES, void(port_id replyPort, uint32_t requestID, size_t firstIndex)>;
using ASGetGUIStyleConfiguration = PRemoteSignal<PAppserverProtocol::GET_GUI_STYLE_CONFIGURATION, void(port_id replyPort, uint32_t requestID)>;
using ASSetGUIStyleConfiguration = PRemoteSignal<PAppserverProtocol::SET_GUI_STYLE_CONFIGURATION,
    void(port_id replyPort, uint32_t requestID, const PString& style, const PString& variant)>;
using ASGetGUIStylesReply = PRemoteSignal<PAppserverProtocol::GET_GUI_STYLES_REPLY,
    void(uint32_t requestID, PErrorCode error, size_t firstIndex, size_t totalCount, const std::vector<PGUIStyleInfo>& styles)>;
using ASGUIStyleConfigurationReply = PRemoteSignal<PAppserverProtocol::GUI_STYLE_CONFIGURATION_REPLY,
    void(uint32_t requestID, PErrorCode error, const PString& style, const PString& variant)>;
using ASGUIStyleChanged = PRemoteSignal<PAppserverProtocol::GUI_STYLE_CHANGED, void(const PString& style, const PString& variant)>;

using ASCreateFont = PRemoteSignal<PAppserverProtocol::CREATE_FONT,
    void(port_id replyPort, const PFontDescription& description)>;
using ASDeleteFont = PRemoteSignal<PAppserverProtocol::DELETE_FONT, void(handle_id fontHandle)>;
using ASMeasureFont = PRemoteSignal<PAppserverProtocol::MEASURE_FONT,
    void(port_id replyPort, handle_id fontHandle, const PString& text, float width, bool includeLast, uint32_t previousGlyph)>;
