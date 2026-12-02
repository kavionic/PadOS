// This file is part of PadOS.
//
// Copyright (c) 2018-2026 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////
// Created: 19.03.2018 20:56:30


#pragma once

#include <algorithm>
#include <array>
#include <span>

#include <GUI/View.h>
#include <ApplicationServer/ServerBrush.h>


class PSrvBitmap;
class ServerApplication;
class PServerFontInstance;

class PServerView : public PViewBase<PServerView>
{
public:
    PServerView(
        PSrvBitmap*          bitmap,
        const PString&      name,
        const PRect&         frame,
        const PPoint&        scrollOffset,
        PViewDockType        dockType,
        PViewFlags          flags,
        PViewHitMode        hitMode,
        int32_t             hideCount,
        PFocusKeyboardMode   focusKeyboardMode,
        PDrawingMode         drawingMode,
        float               penWidth,
        PCapStyle            capStyle,
        PJointStyle          jointStyle,
        float                miterLimit,
        const std::vector<float>& dashPattern,
        float                dashOffset,
        Ptr<PServerFontInstance> font,
        const PServerBrush&  backgroundBrush,
        const PServerBrush&  drawingBrush,
        PColor               fgColor,
        const PPoint& backgroundBrushOrigin = PPoint(0.0f, 0.0f),
        const PPoint& drawingBrushOrigin = PPoint(0.0f, 0.0f)
    );

    virtual ~PServerView();
    void        SetClientHandle(handler_id handle, ServerApplication* ownerApplication);
    port_id     GetClientPort() const;
    handler_id  GetClientHandle() const { return m_ClientHandle; }
    ServerApplication* GetOwnerApplication() const { return m_OwnerApplication; }

    PViewDockType   GetDockType() const { return m_DockType; }

    void SetIsWindowManagerControlled(bool value)   { m_IsWindowManagerControlled = value; }
    bool IsWindowManagerControlled() const          { return m_IsWindowManagerControlled; }

    void SetManagerHandle(handler_id handle)              { m_ManagerHandle = handle; }

    void HandleAddedToParent(Ptr<PServerView> parent, size_t index);
    void HandleRemovedFromParent(Ptr<PServerView> parent);

    Ptr<PServerView> FindPointerEventRootView(const PPoint& position);
    bool        SendPointerEvent(const PPointerEvent& event, PPointerCaptureID captureID);
    bool        SendKeyboardEvent(const PKeyEvent& event, const PString& text);
    bool        SendPointerRootViewUpdate(const PPointerEvent& event, PPointerRootViewUpdateType updateType);

    void        AddChild(Ptr<PServerView> child, size_t index);
    // Detach from the view hierarchy without changing handler registration.
    void        RemoveChild(Ptr<PServerView> child);
    void        RemoveThis();

    void        Show(bool show = true);
    bool        IsVisible() const;

    void        SetFrame(const PRect& frame, handler_id requestingClient);

    void        SetDrawRegion(Ptr<PRegion> pcReg);
    void        SetShapeRegion(Ptr<PRegion> pcReg);
    
    void        Invalidate(const PIRect& rect);
    void        Invalidate(bool reqursive = false);
    void        InvalidateNewAreas();
    
    void        MoveChilds();
    void        RebuildRegion();
    bool        ExcludeFromRegion(Ptr<PRegion> region, const PIPoint& offset);
    void        ClearDirtyRegFlags();
    void        HandleDisplayDriverReset();
    void        UpdateRegions(bool requestPaint = true);
    void        FlushPendingDamage();
    void        DeleteRegions();
    Ptr<PRegion> GetRegion();
    
    void        ToggleDepth();
    void        BeginUpdate();
    void        EndUpdate();
    void        Paint(const PIRect& updateRect);
    
    void        RequestPaintIfNeeded();
    void        MarkModified(const PIRect& rect);
    void        SetDirtyRegFlags();

    void                SetFocusKeyboardMode(PFocusKeyboardMode mode);
    PFocusKeyboardMode   GetFocusKeyboardMode() const                 { return m_FocusKeyboardMode; }

    void        SetHitMode(PViewHitMode mode);
    void        SetDrawingMode(PDrawingMode mode) { m_DrawingMode = mode; }
    void        InvalidateBrushCaches();
    static void InvalidateAllBrushCaches();
    void        SetBrush(const PServerBrush& brush);
    void        SetBackgroundBrush(const PServerBrush& brush);
    void        SetBrushOrigin(const PPoint& origin);
    void        SetBackgroundBrushOrigin(const PPoint& origin);
    void        SetFgColor(PColor color) { m_FgColor = color; m_RenderFgColor = TransformDrawingColor(color); }
    void        SetColorTransform(const PColorTransform& transform);
    void        SetDrawingBrushColorTransform(const PColorTransform& transform);
    void        SetBackgroundColorTransform(const PColorTransform& transform);

    void        SetFont(Ptr<PServerFontInstance> font);
    void        SetPenWidth(float width) { m_PenWidth = width; }
    void        SetCapStyle(PCapStyle style)                       { m_CapStyle = style; }
    void        SetJointStyle(PJointStyle style)                   { m_JointStyle = style; }
    void        SetMiterLimit(float limit)                         { m_MiterLimit = limit; }
    void        SetDashPattern(const std::vector<float>& pattern)  { m_DashPattern = pattern; }
    void        SetDashOffset(float offset)                        { m_DashOffset = offset; }

    void        MovePenTo(const PPoint& pos) { m_PenPosition = pos; }

    void        DrawLineTo(const PPoint& toPoint);
    void        DrawLine(const PPoint& fromPnt, const PPoint& toPnt);
    void        DrawThinLine(const PPoint& fromPnt, const PPoint& toPnt);
    void        DrawRect(const PRect& rect);
    void        DrawEllipse(const PRect& rect);
    void        DrawPie(const PRect& rect, float startAngle, float spanAngle);
    
    void        FillRect(const PRect& rect, PColor color);
    void        FillRect(const PRect& rect, const PServerBrush& brush);
    void        FillRect(const PRect& rect, const PServerBrush& brush, const PRect& brushFrame);
    void        EraseRect(const PRect& rect);
    void        FillCircle(const PPoint& position, float radius);
    void        FillTriangle(const PPoint& pos1, const PPoint& pos2, const PPoint& pos3);
    void        FillTriangleFan(std::span<const PPoint> points);
    void        FillTriangleStrip(std::span<const PPoint> points);
    void        BeginTriangles(PTriangleMode mode, size_t countHint);
    void        AddTriangle(const PPoint& position);
    void        EndTriangles();
    void        DrawPolyline(std::span<const PPoint> points);
    void        BeginPolyline();
    void        AddPolylinePoint(const PPoint& point);
    void        EndPolyline();
    void        DrawString(const PServerBrush& backgroundBrush, const PString& string, float width, bool allowPartialCharacter);
    void        CopyRect(const PRect& srcRect, const PPoint& dstPos);
    void        DrawBitmap(Ptr<PSrvBitmap> bitmap, const PRect& srcRect, const PPoint& dstPos);
    void        DrawScaledBitmap(Ptr<PSrvBitmap> bitmap, const PRect& srcRect, const PRect& dstRect);
    void        DebugDraw(PColor color, uint32_t drawFlags);
    void        ScrollBy( const PPoint& cDelta );

private:
    friend class PViewBase<PServerView>;

    struct PolylineSegData
    {
        PPoint dir;
        PPoint norm;
        float  segLen;
        float  cumLen;
        PPoint srcStart;
        PPoint startL;
        PPoint startR;
        PPoint endL;
        PPoint endR;
    };

    struct PolylineJointData
    {
        PPoint vertex;
        PPoint innerPoint;
        PPoint outerPrev;
        PPoint outerNext;
        PPoint prevDir;
        PPoint dir;
        float  crossZ   = 0.0f;
        float  sign     = -1.0f;
        bool   isCollinear = false;
        bool   isHairpin   = false;
    };

    static constexpr size_t RECTANGLE_OUTLINE_SEGMENT_COUNT = 5;

    void HandleFlagsChanged(PViewFlags changedFlags) { OnFlagsChanged(changedFlags); }
    PColor TransformDrawingColor(PColor color) const noexcept { return m_HasColorTransform ? m_ColorTransform.Transform(color) : color; }

    static void AdvanceBackgroundGeneration();

    void                        EraseDamage(const PRegion& damage);
    void                        FillResolvedRect(const PRect& rect, const PServerBrushState& state);
    void                        FillColorRect(const PRect& rect, PColor color);
    const PServerBrushState&    GetBackgroundBrushState() const;
    const PServerBrushState&    GetDrawingBrushState() const;
    const PServerBrushState&    GetDrawingBrushState(const PServerBrush& brush) const;
    bool                        HasPen() const noexcept { return m_RenderFgColor.GetAlpha() != 0; }
    bool                        HasDrawingBrush() const;
    PColor                      GetDrawingBrushColor() const;
    bool                        BrushCoversView(const PServerBrushBinding& binding) const;
    void ResolveBrushState(
        PServerBrushState& state,
        const PServerBrushBinding& binding,
        const PServerBrushState* base,
        const PColorTransform& colorTransform,
        const PIRect* brushFrame = nullptr) const;
    void                        BackgroundBrushChanged();
    void                        MarkBackgroundBrushes();
    void                        InvalidateResizedBackground(const PIPoint& previousSize, const PIPoint& newSize);
    bool                        InvalidateBackgroundDependents(bool invalidateSelf, PViewFlags requiredFlags = PViewFlags::zero);
    void                        CaptureBackgrounds();
    void                        ClearBackgroundSnapshots();
    bool                        CanReuseBackground(const PIPoint& movement) const;
    void                        ExcludeStableBackgrounds(PRegion& region, const PIPoint& movement) const;
    void                        ExcludeChangedBackgrounds(PRegion& region, const PIPoint& movement);

    void                        UpdateClientRootState();
    void                        NotifyScreenPositionChanged();
    void                        UpdateScreenPos();
    void                        DebugDrawRect(const PIRect& frame, PColor color);
    void                        FillPolygon(std::span<const PPoint> points, PColor fillColor);

    // Resolve the pen to at least one device pixel for raster geometry.
    float GetRasterPenWidth() const noexcept { return std::max(1.0f, m_PenWidth); }
    void DrawRectOutline(const PIRect& bounds);
    void BuildRectOutlineGeometry(
        const PRect& rect,
        std::array<PolylineSegData, RECTANGLE_OUTLINE_SEGMENT_COUNT>& segments,
        std::array<PolylineJointData, RECTANGLE_OUTLINE_SEGMENT_COUNT>& joints) const;
    void RenderDashedRectOutline(std::span<const PolylineSegData> segments, std::span<const PolylineJointData> joints, float totalLength);

    void RenderSolidPolyline(std::span<const PPoint> points);
    void RenderDashedPolyline(std::span<const PPoint> points);
    void RenderDashedThinPolyline(std::span<const PPoint> points);

    void BuildPolylineGeometry(std::span<const PPoint> points, float halfWidth,
                               std::vector<PolylineSegData>& outSegs,
                               std::vector<PolylineJointData>& outJoints);
    void BuildPolylineElement(const std::vector<PolylineSegData>& segs,
                              const std::vector<PolylineJointData>& joints,
                              float halfWidth,
                              size_t firstSeg, float firstT,
                              size_t lastSeg,  float lastT,
                              bool addStartCap, bool addEndCap,
                              std::vector<PPoint>& strip);
    void RenderClippedPolylineElement(std::span<const PolylineSegData> segs,
                                      std::span<const PolylineJointData> joints,
                                      float halfWidth, float arcStart, float arcEnd,
                                      float totalLength, bool addCaps = true);
    void FillClippedPolylineTriangle(const PPoint& point1, float point1Arc,
                                     const PPoint& point2, float point2Arc,
                                     const PPoint& point3, float point3Arc,
                                     float arcStart, float arcEnd);
    void FillClippedPolylinePolygon(std::span<const PPoint> points,
                                    std::span<const float> arcPositions,
                                    float arcStart, float arcEnd);
    void RenderClippedPolylineJoint(std::span<const PolylineSegData> segs,
                                    const PolylineJointData& joint, size_t jointIndex,
                                    float halfWidth, float arcStart, float arcEnd);
    void RenderClippedPolylineCap(const PPoint& endpoint, const PPoint& lineDirection,
                                  float halfWidth, bool isStart, float endpointArc,
                                  float arcStart, float arcEnd);
    void EmitJointToStrip(std::vector<PPoint>& strip,
                          std::vector<PPoint>& additionalTrianglePoints,
                          const PolylineJointData& joint, float halfWidth);
    void AppendDisconnectedTriangleToStrip(std::vector<PPoint>& strip,
                                           const PPoint& point1,
                                           const PPoint& point2,
                                           const PPoint& point3);
    void AppendPolylineCapTriangles(std::vector<PPoint>& trianglePoints,
                                    const PPoint& endpoint, const PPoint& lineDir,
                                    float halfWidth, bool isStart);
    void AppendPolylineBevelJointTriangle(std::vector<PPoint>& trianglePoints,
                                          const PPoint& vertex,
                                          const PPoint& outerPrev,
                                          const PPoint& outerNext);
    void RenderPolylineMiterJoint(const PPoint& vertex,
                                  const PPoint& outerPrev, const PPoint& outerNext,
                                  const PPoint& dirPrev,   const PPoint& dirNext);
    void AppendPolylineRoundJointTriangles(std::vector<PPoint>& trianglePoints,
                                           const PPoint& vertex,
                                           const PPoint& innerPoint,
                                           const PPoint& outerPrev,
                                           const PPoint& outerNext,
                                           float crossZ, float halfWidth);

    static uint32_t s_BackgroundGeneration;

    PColorTransform m_ColorTransform;
    PColorTransform m_DrawingBrushColorTransform;
    PColorTransform m_BackgroundColorTransform;
    PColor          m_RenderFgColor;

    mutable uint32_t                m_BackgroundCacheGeneration = 0;
    PServerBrushBinding             m_BackgroundBrush;
    PServerBrushBinding             m_DrawingBrush;
    mutable PServerBrushState       m_BackgroundBrushState;
    mutable PServerBrushState       m_DrawingBrushState;
    mutable PServerBrush            m_DrawingCacheBrush;
    mutable uint32_t                m_DrawingCacheGeneration = 0;
    std::vector<PServerBrushLayer>  m_PreviousBackgroundLayers;
    PColor                          m_PreviousBackgroundColor;

    PSrvBitmap*         m_Bitmap        = nullptr;
    ServerApplication*  m_OwnerApplication = nullptr;
    handler_id          m_ClientHandle  = INVALID_HANDLE;
    handler_id          m_ManagerHandle = INVALID_HANDLE;
    
    PViewDockType       m_DockType;

    Ptr<PServerFontInstance>    m_Font;
    std::vector<PIRect>         m_TextClipRects;
    
    PIPoint      m_DeltaMove;             // Relative movement since last region update
    PIPoint      m_DeltaSize;             // Relative sizing since last region update

    Ptr<PRegion> m_DrawConstrainReg;  // User specified "local" clipping list.
    Ptr<PRegion> m_ShapeConstrainReg; // User specified clipping list specifying the shape of the view.

    Ptr<PRegion> m_VisibleReg;        // Visible areas, not including non-transparent children
    Ptr<PRegion> m_FullReg;           // All visible areas, including children
    Ptr<PRegion> m_PrevVisibleReg;    // Temporary storage for m_VisibleReg during region rebuild
    Ptr<PRegion> m_PrevFullReg;       // Temporary storage for m_FullReg during region rebuild
    Ptr<PRegion> m_DrawReg;           // Only valid between BeginPaint()/EndPaint()
    Ptr<PRegion> m_DamageReg;         // Contains areas made visible since the last M_PAINT message sent
    Ptr<PRegion> m_ActiveDamageReg;

    std::vector<PPoint> m_TrianglePoints;

    std::vector<PPoint> m_PolylinePoints;

    PFocusKeyboardMode  m_FocusKeyboardMode = PFocusKeyboardMode::None;
    PDrawingMode        m_DrawingMode  = PDrawingMode::Copy;
    PTriangleMode       m_TriangleMode = PTriangleMode::Fan;

    bool            m_HasColorTransform = false;
    bool            m_HasBackgroundBrushes = false;
    bool            m_HasBackgroundSnapshot = false;
    bool            m_IsScrolling = false;
    bool            m_HasInvalidRegs = true; // True if something made our clipping region invalid
    bool            m_IsUpdating = false;    // True while we paint areas from the damage list
    bool            m_IsClientRoot = false;
    bool            m_IsWindowManagerControlled = false;
};
