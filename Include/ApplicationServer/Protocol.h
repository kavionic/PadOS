// This file is part of PadOS.
//
// Copyright (c) 2018 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////
// Created: 17.03.2018 22:45:33

#pragma once

#include <cstdint>
#include <vector>

#include <sys/pados_types.h>

#include <ApplicationServer/FontProtocol.h>
#include <ApplicationServer/GUIStyleProtocol.h>
#include <ApplicationServer/KeyboardProtocol.h>
#include <ApplicationServer/RegionProtocol.h>
#include <ApplicationServer/TransportProtocol.h>
#include <ApplicationServer/ViewID.h>
#include <ApplicationServer/ViewProtocol.h>
#include <GUI/BrushTypes.h>
#include <GUI/Color.h>
#include <GUI/ColorTransform.h>
#include <GUI/GUIDefines.h>
#include <GUI/GUIEvent.h>
#include <GUI/MouseCursor.h>
#include <RPC/RPCDefinition.h>
#include <RPC/RPCInvoker.h>

class PString;

class PRect;

enum class PViewDockType : int32_t;
enum class PViewHitMode : uint8_t;

enum class PPointerRootViewUpdateType : uint8_t
{
    Reevaluate,
    Exited
};

typedef int32_t app_handle;

template<typename TDefinition>
using PAppserverInvoker = PRPCInvoker<TDefinition::IsConst, typename TDefinition::Signature, PRPCStackAllocator, PRPCNoTransmission>;

namespace PAppserverProtocol
{
    enum Type
    {
        NONE,
        // Appserver messages:
        FLUSH,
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
        VIEW_CREATION_FAILED,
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
        REGISTER_WINDOW_MANAGER,
        REGISTER_WINDOW_MANAGER_REPLY,
        GET_FONT_FAMILIES,
        GET_FONT_FAMILIES_REPLY,
        FLUSH_WITH_VIEW_ID_BARRIER,
        SYNC_WITH_VIEW_ID_BARRIER,
        VIEW_ID_BARRIER_REACHED,
        WINDOW_MANAGER_VIEW_RELEASED,
    };
}

struct MsgCreateBitmapReply
{
    handle_id   m_BitmapHandle      = INVALID_HANDLE;
    uint8_t*    m_Framebuffer       = nullptr;
    size_t      m_BytesPerRow       = 0;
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

using ASRegisterApplication = PRPCDefinition<PAppserverProtocol::REGISTER_APPLICATION, false, void(pid_t processID, const PString& name)>;
using ASRegisterApplicationReply = PRPCDefinition<PAppserverProtocol::REGISTER_APPLICATION_REPLY, false,
    void(
        handler_id serverHandle,
        const PString& style,
        const PString& variant
    )>;
using ASUnregisterApplication = PRPCDefinition<PAppserverProtocol::UNREGISTER_APPLICATION, false, void()>;
using ASVirtualKeyboardEvent = PRPCDefinition<PAppserverProtocol::VIRTUAL_KEYBOARD_EVENT, false, void(const PKeyEvent& keyEvent, const PString& text)>;
using ASFlush = PRPCDefinition<PAppserverProtocol::FLUSH, false, void()>;
using ASSync = PRPCDefinition<PAppserverProtocol::SYNC, false, void()>;
using ASFlushWithViewIDBarrier = PRPCDefinition<PAppserverProtocol::FLUSH_WITH_VIEW_ID_BARRIER, false, void()>;
using ASSyncWithViewIDBarrier = PRPCDefinition<PAppserverProtocol::SYNC_WITH_VIEW_ID_BARRIER, false, void()>;
using ASViewIDBarrierReached = PRPCDefinition<PAppserverProtocol::VIEW_ID_BARRIER_REACHED, false, void()>;
using ASViewCreationFailed = PRPCDefinition<PAppserverProtocol::VIEW_CREATION_FAILED, false, void(PViewID viewID, PErrorCode error)>;

using ASCreateView = PRPCDefinition<PAppserverProtocol::CREATE_VIEW, false,
    void(
        PViewID viewID,
        PViewID parent,
        PViewDockType dockType,
        size_t index,
        const PViewFullState& state
    )>;

using ASDeleteView = PRPCDefinition<PAppserverProtocol::DELETE_VIEW, false, void(PViewID viewHandle)>;

using ASSetPointerCapture = PRPCDefinition<PAppserverProtocol::SET_POINTER_CAPTURE, false,
    void(
        PViewID rootViewHandle,
        PPointerID pointerID,
        PPointerCaptureID captureID,
        PPointerCaptureRequestID requestID,
        PPointerCaptureMode mode
    )>;
using ASReleasePointerCapture = PRPCDefinition<PAppserverProtocol::RELEASE_POINTER_CAPTURE, false, void(PPointerID pointerID, PPointerCaptureID captureID)>;

using ASSetKeyboardFocus = PRPCDefinition<PAppserverProtocol::SET_KEYBOARD_FOCUS, false, void(PViewID viewHandle, bool focus)>;

using ASCreateBitmap = PRPCDefinition<PAppserverProtocol::CREATE_BITMAP, false,
    void(
        int32_t width,
        int32_t height,
        PEColorSpace colorSpace,
        void* raster,
        size_t bytesPerRow,
        uint32_t flags,
        PViewID rootID
    )>;

using ASLoadBitmap = PRPCDefinition<PAppserverProtocol::LOAD_BITMAP, false, void(const PString& path)>;

using ASDeleteBitmap = PRPCDefinition<PAppserverProtocol::DELETE_BITMAP, false, void(handler_id handle)>;
using ASPushMouseCursor = PRPCDefinition<PAppserverProtocol::PUSH_MOUSE_CURSOR, false, void(PMouseCursorToken token, PMouseCursorID cursorID)>;
using ASPopMouseCursor = PRPCDefinition<PAppserverProtocol::POP_MOUSE_CURSOR, false, void(PMouseCursorToken token)>;
using ASDefineImage = PRPCDefinition<PAppserverProtocol::DEFINE_IMAGE, false,
    void(
        PImageID imageID,
        handle_id bitmapHandle,
        const PImageDescription& description
    )>;
using ASDeleteImage = PRPCDefinition<PAppserverProtocol::DELETE_IMAGE, false, void(PImageID imageID)>;
using ASViewSetBrush = PRPCDefinition<PAppserverProtocol::VIEW_SET_BRUSH, false, void(PViewID viewHandle, const PBrushData& brush)>;
using ASViewSetBrushOrigin = PRPCDefinition<PAppserverProtocol::VIEW_SET_BRUSH_ORIGIN, false, void(PViewID viewHandle, const PPoint& origin)>;
using ASViewSetBackgroundBrush = PRPCDefinition<PAppserverProtocol::VIEW_SET_BACKGROUND_BRUSH, false, void(PViewID viewHandle, const PBrushData& brush)>;
using ASViewSetBackgroundBrushOrigin = PRPCDefinition<PAppserverProtocol::VIEW_SET_BACKGROUND_BRUSH_ORIGIN, false,
    void(
        PViewID viewHandle,
        const PPoint& origin
    )>;
using ASViewSetColorTransform = PRPCDefinition<PAppserverProtocol::VIEW_SET_COLOR_TRANSFORM, false,
    void(
        PViewID viewHandle,
        const PColorTransform& transform
    )>;
using ASViewSetDrawingBrushColorTransform = PRPCDefinition<PAppserverProtocol::VIEW_SET_DRAWING_BRUSH_COLOR_TRANSFORM, false,
    void(
        PViewID viewHandle,
        const PColorTransform& transform
    )>;
using ASViewSetBackgroundColorTransform = PRPCDefinition<PAppserverProtocol::VIEW_SET_BACKGROUND_COLOR_TRANSFORM, false,
    void(
        PViewID viewHandle,
        const PColorTransform& transform
    )>;
using ASViewEraseRect = PRPCDefinition<PAppserverProtocol::VIEW_ERASE_RECT, false, void(PViewID viewHandle, const PRect& rect)>;

using ASViewSetFrame = PRPCDefinition<PAppserverProtocol::VIEW_SET_FRAME, false, void(PViewID viewHandle, const PRect& frame)>;
using ASViewSetFlags = PRPCDefinition<PAppserverProtocol::VIEW_SET_FLAGS, false, void(PViewID viewHandle, PViewFlags flags)>;
using ASViewInvalidate = PRPCDefinition<PAppserverProtocol::VIEW_INVALIDATE, false, void(PViewID viewHandle, const PIRect& frame)>;
using ASViewInvalidateFull = PRPCDefinition<PAppserverProtocol::VIEW_INVALIDATE_FULL, false, void(PViewID viewHandle, bool recursive)>;
using ASViewAddChild = PRPCDefinition<PAppserverProtocol::VIEW_ADD_CHILD, false,
    void(
        size_t index,
        PViewID parentID,
        PViewID windowID,
        PViewID proxyID
    )>;
using ASViewSetDrawRegion = PRPCDefinition<PAppserverProtocol::VIEW_SET_DRAW_REGION, false, void(PViewID viewHandle, bool enabled, const PRegion& region)>;
using ASViewSetShapeRegion = PRPCDefinition<PAppserverProtocol::VIEW_SET_SHAPE_REGION, false, void(PViewID viewHandle, bool enabled, const PRegion& region)>;
using ASViewToggleDepth = PRPCDefinition<PAppserverProtocol::VIEW_TOGGLE_DEPTH, false, void(PViewID viewHandle)>;
using ASViewBeginUpdate = PRPCDefinition<PAppserverProtocol::VIEW_BEGIN_UPDATE, false, void(PViewID viewHandle)>;
using ASViewEndUpdate = PRPCDefinition<PAppserverProtocol::VIEW_END_UPDATE, false, void(PViewID viewHandle)>;
using ASViewShow = PRPCDefinition<PAppserverProtocol::VIEW_SHOW, false, void(PViewID viewHandle, bool show)>;
using ASViewSetHitMode = PRPCDefinition<PAppserverProtocol::VIEW_SET_HIT_MODE, false, void(PViewID viewHandle, PViewHitMode mode)>;
using ASViewSetFocusKeyboardMode = PRPCDefinition<PAppserverProtocol::VIEW_SET_FOCUS_KEYBOARD_MODE, false,
    void(
        PViewID viewHandle,
        PFocusKeyboardMode mode
    )>;
using ASViewSetDrawingMode = PRPCDefinition<PAppserverProtocol::VIEW_SET_DRAWING_MODE, false, void(PViewID viewHandle, PDrawingMode Mode)>;
using ASViewSetFgColor = PRPCDefinition<PAppserverProtocol::VIEW_SET_FG_COLOR, false, void(PViewID viewHandle, PColor color)>;
using ASViewSetFont = PRPCDefinition<PAppserverProtocol::VIEW_SET_FONT, false, void(PViewID viewHandle, handle_id fontHandle)>;
using ASViewMovePenTo = PRPCDefinition<PAppserverProtocol::VIEW_MOVE_PEN_TO, false, void(PViewID viewHandle, const PPoint& pos)>;
using ASViewSetPenWidth = PRPCDefinition<PAppserverProtocol::VIEW_SET_PEN_WIDTH, false, void(PViewID viewHandle, float width)>;

using ASViewDrawLine1 = PRPCDefinition<PAppserverProtocol::VIEW_DRAW_LINE1, false, void(PViewID viewHandle, const PPoint& position)>;
using ASViewDrawLine2 = PRPCDefinition<PAppserverProtocol::VIEW_DRAW_LINE2, false, void(PViewID viewHandle, const PPoint& pos1, const PPoint& pos2)>;
using ASViewDrawRect = PRPCDefinition<PAppserverProtocol::VIEW_DRAW_RECT, false, void(PViewID viewHandle, const PRect& rect)>;
using ASViewFillRect = PRPCDefinition<PAppserverProtocol::VIEW_FILL_RECT, false, void(PViewID viewHandle, const PRect& rect, PColor color)>;
using ASViewFillRectBrush = PRPCDefinition<PAppserverProtocol::VIEW_FILL_RECT_BRUSH, false,
    void(
        PViewID viewHandle,
        const PRect& rect,
        const PBrushData& brush
    )>;
using ASViewFillRectBrushFrame = PRPCDefinition<PAppserverProtocol::VIEW_FILL_RECT_BRUSH_FRAME, false,
    void(
        PViewID viewHandle,
        const PRect& rect,
        const PBrushData& brush,
        const PRect& brushFrame
    )>;
using ASViewFillCircle = PRPCDefinition<PAppserverProtocol::VIEW_FILL_CIRCLE, false, void(PViewID viewHandle, const PPoint& position, float radius)>;
using ASViewDrawEllipse = PRPCDefinition<PAppserverProtocol::VIEW_DRAW_ELLIPSE, false, void(PViewID viewHandle, const PRect& rect)>;
using ASViewDrawPie = PRPCDefinition<PAppserverProtocol::VIEW_DRAW_PIE, false,
    void(
        PViewID viewHandle,
        const PRect& rect,
        float startAngle,
        float spanAngle
    )>;
using ASViewFillTriangle = PRPCDefinition<PAppserverProtocol::VIEW_FILL_TRIANGLE, false,
    void(
        PViewID viewHandle,
        const PPoint& pos1,
        const PPoint& pos2,
        const PPoint& pos3
    )>;
using ASViewBeginTriangles = PRPCDefinition<PAppserverProtocol::VIEW_BEGIN_TRIANGLES, false, void(PViewID viewHandle, PTriangleMode mode, size_t countHint)>;
using ASViewAddTriangle = PRPCDefinition<PAppserverProtocol::VIEW_ADD_TRIANGLE, false, void(PViewID viewHandle, const PPoint& position)>;
using ASViewEndTriangles = PRPCDefinition<PAppserverProtocol::VIEW_END_TRIANGLES, false, void(PViewID viewHandle)>;
using ASViewDrawString = PRPCDefinition<PAppserverProtocol::VIEW_DRAW_STRING, false,
    void(
        PViewID viewHandle,
        const PBrushData& backgroundBrush,
        const PString& string
    )>;
using ASViewDrawStringWidth = PRPCDefinition<PAppserverProtocol::VIEW_DRAW_STRING_WIDTH, false,
    void(
        PViewID viewHandle,
        const PBrushData& backgroundBrush,
        const PString& string,
        float width,
        bool allowPartialCharacter
    )>;
using ASViewScrollBy = PRPCDefinition<PAppserverProtocol::VIEW_SCROLL_BY, false, void(PViewID viewHandle, const PPoint& delta)>;
using ASViewCopyRect = PRPCDefinition<PAppserverProtocol::VIEW_COPY_RECT, false, void(PViewID viewHandle, const PRect& srcRect, const PPoint& dstPos)>;
using ASViewDrawBitmap = PRPCDefinition<PAppserverProtocol::VIEW_DRAW_BITMAP, false,
    void(
        PViewID viewHandle,
        handle_id bitmapHandle,
        const PRect& srcRect,
        const PPoint& dstPos
    )>;
using ASViewDrawScaledBitmap = PRPCDefinition<PAppserverProtocol::VIEW_DRAW_SCALED_BITMAP, false,
    void(
        PViewID viewHandle,
        handle_id bitmapHandle,
        const PRect& srcRect,
        const PRect& dstRect
    )>;
using ASViewDebugDraw = PRPCDefinition<PAppserverProtocol::VIEW_DEBUG_DRAW, false, void(PViewID viewHandle, PColor renderColor, uint32_t drawFlags)>;
using ASPaintView = PRPCDefinition<PAppserverProtocol::PAINT_VIEW, false, void(PViewID viewHandle, const PRect& updateRect)>;
using ASViewFrameChanged = PRPCDefinition<PAppserverProtocol::VIEW_FRAME_CHANGED, false, void(PViewID viewHandle, const PRect& frame)>;
using ASViewScreenPositionChanged = PRPCDefinition<PAppserverProtocol::VIEW_SCREEN_POSITION_CHANGED, false,
    void(
        PViewID viewHandle,
        const PPoint& screenPosition
    )>;
using ASViewFocusChanged = PRPCDefinition<PAppserverProtocol::VIEW_FOCUS_CHANGED, false, void(PViewID viewHandle, bool hasFocus)>;


using ASWindowManagerRegisterView = PRPCDefinition<PAppserverProtocol::WINDOW_MANAGER_REGISTER_VIEW, false,
    void(
        PViewID viewHandle,
        PViewDockType dockType,
        const PString& name,
        const PRect& frame
    )>;
using ASWindowManagerUnregisterView = PRPCDefinition<PAppserverProtocol::WINDOW_MANAGER_UNREGISTER_VIEW, false, void(PViewID windowID)>;
using ASWindowManagerViewReleased = PRPCDefinition<PAppserverProtocol::WINDOW_MANAGER_VIEW_RELEASED, false, void(PViewID windowID)>;
using ASWindowManagerEnableVKeyboard = PRPCDefinition<PAppserverProtocol::WINDOW_MANAGER_ENABLE_VKEYBOARD, false,
    void(
        const PRect& focusViewEditArea,
        bool numerical
    )>;
using ASWindowManagerDisableVKeyboard = PRPCDefinition<PAppserverProtocol::WINDOW_MANAGER_DISABLE_VKEYBOARD, false, void()>;

using ASSyncReply = PRPCDefinition<PAppserverProtocol::SYNC_REPLY, false, void()>;
                                        
using ASHandlePointerEvent = PRPCDefinition<PAppserverProtocol::HANDLE_POINTER_EVENT, false,
    void(
        PViewID viewHandle,
        const PPointerEvent& pointerEvent,
        PPointerCaptureID captureID
    )>;
using ASHandlePointerCaptureRequestReply = PRPCDefinition<PAppserverProtocol::HANDLE_POINTER_CAPTURE_REQUEST_REPLY, false,
    void(
        PPointerID pointerID,
        PPointerCaptureRequestID requestID,
        PViewID rootViewHandle,
        PPointerCaptureID captureID,
        const PPointerEvent& pointerEvent
    )>;
using ASHandlePointerCaptureLost = PRPCDefinition<PAppserverProtocol::HANDLE_POINTER_CAPTURE_LOST, false,
    void(
        PPointerID pointerID,
        PPointerCaptureID captureID,
        PPointerCaptureLostReason reason
    )>;
using ASUpdatePointerRootView = PRPCDefinition<PAppserverProtocol::UPDATE_POINTER_ROOT_VIEW, false,
    void(
        PViewID rootViewHandle,
        const PPointerEvent& pointerEvent,
        PPointerRootViewUpdateType updateType
    )>;

using ASHandleKeyboardEvent = PRPCDefinition<PAppserverProtocol::HANDLE_KEYBOARD_EVENT, false,
    void(
        PViewID viewHandle,
        const PKeyEvent& keyEvent,
        const PString& text
    )>;

using ASViewSetCapStyle = PRPCDefinition<PAppserverProtocol::VIEW_SET_CAP_STYLE, false, void(PViewID viewHandle, PCapStyle style)>;
using ASViewSetJointStyle = PRPCDefinition<PAppserverProtocol::VIEW_SET_JOINT_STYLE, false, void(PViewID viewHandle, PJointStyle style)>;
using ASViewSetMiterLimit = PRPCDefinition<PAppserverProtocol::VIEW_SET_MITER_LIMIT, false, void(PViewID viewHandle, float limit)>;
using ASViewSetDashPattern = PRPCDefinition<PAppserverProtocol::VIEW_SET_DASH_PATTERN, false, void(PViewID viewHandle, const std::vector<float>& pattern)>;
using ASViewSetDashOffset = PRPCDefinition<PAppserverProtocol::VIEW_SET_DASH_OFFSET, false, void(PViewID viewHandle, float offset)>;
using ASViewBeginPolyline = PRPCDefinition<PAppserverProtocol::VIEW_BEGIN_POLYLINE, false, void(PViewID viewHandle)>;
using ASViewAddPolylinePoint = PRPCDefinition<PAppserverProtocol::VIEW_ADD_POLYLINE_POINT, false, void(PViewID viewHandle, const PPoint& point)>;
using ASViewEndPolyline = PRPCDefinition<PAppserverProtocol::VIEW_END_POLYLINE, false, void(PViewID viewHandle)>;

// Catalog requests return one bounded page; request the next page using firstIndex + layouts.size().
static constexpr size_t KEYBOARD_LAYOUT_PAGE_SIZE = 16;

using ASGetKeyboardLayouts = PRPCDefinition<PAppserverProtocol::GET_KEYBOARD_LAYOUTS, false, void(uint32_t requestID, uint32_t firstIndex)>;

using ASGetKeyboardConfiguration = PRPCDefinition<PAppserverProtocol::GET_KEYBOARD_CONFIGURATION, false, void(uint32_t requestID)>;

using ASSetKeyboardConfiguration = PRPCDefinition<PAppserverProtocol::SET_KEYBOARD_CONFIGURATION, false,
    void(
        uint32_t requestID,
        const PString& layout,
        const PString& variant,
        const PString& options
    )>;
using ASKeyboardLayoutsReply = PRPCDefinition<PAppserverProtocol::KEYBOARD_LAYOUTS_REPLY, false,
    void(
        uint32_t requestID,
        PErrorCode error,
        uint32_t firstIndex,
        uint32_t totalCount,
        const std::vector<PKeyboardLayoutInfo>& layouts
    )>;
using ASKeyboardConfigurationReply = PRPCDefinition<PAppserverProtocol::KEYBOARD_CONFIGURATION_REPLY, false,
    void(
        uint32_t requestID,
        PErrorCode error,
        const PString& layout,
        const PString& variant,
        const PString& options
    )>;

// Style catalog replies fit within the application message buffer.
static constexpr size_t GUI_STYLE_PAGE_SIZE = 16;

using ASGetGUIStyles = PRPCDefinition<PAppserverProtocol::GET_GUI_STYLES, false, void(uint32_t requestID, size_t firstIndex)>;
using ASGetGUIStyleConfiguration = PRPCDefinition<PAppserverProtocol::GET_GUI_STYLE_CONFIGURATION, false, void(uint32_t requestID)>;
using ASSetGUIStyleConfiguration = PRPCDefinition<PAppserverProtocol::SET_GUI_STYLE_CONFIGURATION, false,
    void(
        uint32_t requestID,
        const PString& style,
        const PString& variant
    )>;
using ASGetGUIStylesReply = PRPCDefinition<PAppserverProtocol::GET_GUI_STYLES_REPLY, false,
    void(
        uint32_t requestID,
        PErrorCode error,
        size_t firstIndex,
        size_t totalCount,
        const std::vector<PGUIStyleInfo>& styles
    )>;
using ASGUIStyleConfigurationReply = PRPCDefinition<PAppserverProtocol::GUI_STYLE_CONFIGURATION_REPLY, false,
    void(
        uint32_t requestID,
        PErrorCode error,
        const PString& style,
        const PString& variant
    )>;
using ASGUIStyleChanged = PRPCDefinition<PAppserverProtocol::GUI_STYLE_CHANGED, false, void(const PString& style, const PString& variant)>;

using ASGetFontFamilies = PRPCDefinition<PAppserverProtocol::GET_FONT_FAMILIES, false, void(size_t firstFace)>;
using ASCreateFont = PRPCDefinition<PAppserverProtocol::CREATE_FONT, false, void(const PFontDescription& description)>;
using ASDeleteFont = PRPCDefinition<PAppserverProtocol::DELETE_FONT, false, void(handle_id fontHandle)>;
using ASMeasureFont = PRPCDefinition<PAppserverProtocol::MEASURE_FONT, false,
    void(
        handle_id fontHandle,
        const PString& text,
        float width,
        bool includeLast,
        uint32_t previousGlyph
    )>;

using ASCreateBitmapReply = PRPCDefinition<PAppserverProtocol::CREATE_BITMAP_REPLY, false, void(const MsgCreateBitmapReply& reply)>;
using ASLoadBitmapReply = PRPCDefinition<PAppserverProtocol::LOAD_BITMAP_REPLY, false, void(const MsgLoadBitmapReply& reply)>;
using ASGetFontFamiliesReply = PRPCDefinition<PAppserverProtocol::GET_FONT_FAMILIES_REPLY, false, void(MsgGetFontFamiliesReply& reply)>;
using ASCreateFontReply = PRPCDefinition<PAppserverProtocol::CREATE_FONT_REPLY, false, void(const MsgCreateFontReply& reply)>;
using ASMeasureFontReply = PRPCDefinition<PAppserverProtocol::MEASURE_FONT_REPLY, false, void(const MsgMeasureFontReply& reply)>;
using ASRegisterWindowManager = PRPCDefinition<PAppserverProtocol::REGISTER_WINDOW_MANAGER, false, void()>;
using ASRegisterWindowManagerReply = PRPCDefinition<PAppserverProtocol::REGISTER_WINDOW_MANAGER_REPLY, false, void()>;
