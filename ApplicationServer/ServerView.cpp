// This file is part of PadOS.
//
// Copyright (c) 2018-2026 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////
// Created: 19.03.2018 20:56:30

#include <System/Platform.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <string.h>

#include <ApplicationServer/ApplicationServer.h>
#include <ApplicationServer/DisplayDriver.h>
#include <ApplicationServer/ServerBitmap.h>
#include <ApplicationServer/Fonts/ServerFontInstance.h>
#include <GUI/Region.h>
#include <Math/Misc.h>
#include <System/ExceptionHandling.h>
#include <Utils/Utils.h>

#include "RenderTarget.h"
#include "ServerApplication.h"
#include "ServerView.h"


uint32_t PServerView::s_BackgroundGeneration = 1;

static int g_ServerViewCount = 0;
static constexpr float FULL_CIRCLE_RADIANS = 2.0f * float(M_PI);
static constexpr float MIN_ELLIPSE_SPAN = 1.0e-6f;
static constexpr float MIN_POINT_LENGTH = 1.0e-6f;
static constexpr float MIN_POINT_LENGTH_SQUARED = PMath::square(MIN_POINT_LENGTH);

namespace
{
enum class TriangleClipEdge
{
    Left,
    Right,
    Top,
    Bottom
};

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

bool IsInsideTriangleClipEdge(const PPoint& point, const PRect& clipRect, TriangleClipEdge edge)
{
    switch (edge)
    {
        case TriangleClipEdge::Left:
            return point.x >= clipRect.left;
        case TriangleClipEdge::Right:
            return point.x <= clipRect.right;
        case TriangleClipEdge::Top:
            return point.y >= clipRect.top;
        case TriangleClipEdge::Bottom:
            return point.y <= clipRect.bottom;
        default:
            return false;
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PPoint IntersectTriangleClipEdge(const PPoint& startPoint, const PPoint& endPoint, const PRect& clipRect, TriangleClipEdge edge)
{
    const PPoint delta = endPoint - startPoint;

    switch (edge)
    {
        case TriangleClipEdge::Left:
        {
            const float ratio = (clipRect.left - startPoint.x) / delta.x;
            return PPoint(clipRect.left, startPoint.y + delta.y * ratio);
        }
        case TriangleClipEdge::Right:
        {
            const float ratio = (clipRect.right - startPoint.x) / delta.x;
            return PPoint(clipRect.right, startPoint.y + delta.y * ratio);
        }
        case TriangleClipEdge::Top:
        {
            const float ratio = (clipRect.top - startPoint.y) / delta.y;
            return PPoint(startPoint.x + delta.x * ratio, clipRect.top);
        }
        case TriangleClipEdge::Bottom:
        {
            const float ratio = (clipRect.bottom - startPoint.y) / delta.y;
            return PPoint(startPoint.x + delta.x * ratio, clipRect.bottom);
        }
        default:
            return endPoint;
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

size_t ClipTrianglePolygonEdge(
    const std::array<PPoint, 8>& inputPoints,
    size_t inputPointCount,
    std::array<PPoint, 8>& outputPoints,
    const PRect& clipRect,
    TriangleClipEdge edge)
{
    size_t outputPointCount = 0;

    if (inputPointCount == 0) {
        return 0;
    }

    PPoint startPoint = inputPoints[inputPointCount - 1];
    bool startInside = IsInsideTriangleClipEdge(startPoint, clipRect, edge);

    for (size_t pointIndex = 0; pointIndex < inputPointCount; ++pointIndex)
    {
        const PPoint endPoint = inputPoints[pointIndex];
        const bool endInside = IsInsideTriangleClipEdge(endPoint, clipRect, edge);

        if (endInside)
        {
            if (!startInside) {
                outputPoints[outputPointCount++] = IntersectTriangleClipEdge(startPoint, endPoint, clipRect, edge);
            }
            outputPoints[outputPointCount++] = endPoint;
        }
        else if (startInside)
        {
            outputPoints[outputPointCount++] = IntersectTriangleClipEdge(startPoint, endPoint, clipRect, edge);
        }
        startPoint = endPoint;
        startInside = endInside;
    }
    return outputPointCount;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

size_t ClipTrianglePolygon(std::array<PPoint, 8>& points, size_t pointCount, const PIRect& clipRect)
{
    if (clipRect.Width() <= 0 || clipRect.Height() <= 0) {
        return 0;
    }

    std::array<PPoint, 8> scratchPoints;
    const PRect floatClipRect(float(clipRect.left), float(clipRect.top), float(clipRect.right - 1), float(clipRect.bottom - 1));

    pointCount = ClipTrianglePolygonEdge(points, pointCount, scratchPoints, floatClipRect, TriangleClipEdge::Left);
    pointCount = ClipTrianglePolygonEdge(scratchPoints, pointCount, points, floatClipRect, TriangleClipEdge::Right);
    pointCount = ClipTrianglePolygonEdge(points, pointCount, scratchPoints, floatClipRect, TriangleClipEdge::Top);
    pointCount = ClipTrianglePolygonEdge(scratchPoints, pointCount, points, floatClipRect, TriangleClipEdge::Bottom);

    return pointCount;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

struct PolylineClipVertex
{
    PPoint Point;
    float  ArcPosition;
};

size_t ClipPolylineTriangleBoundary(
    const std::array<PolylineClipVertex, 8>& inputPoints,
    size_t inputPointCount,
    std::array<PolylineClipVertex, 8>& outputPoints,
    float boundaryArc,
    bool keepAfter)
{
    size_t outputPointCount = 0;

    if (inputPointCount == 0) {
        return 0;
    }

    PolylineClipVertex startPoint = inputPoints[inputPointCount - 1];
    float startDistance = startPoint.ArcPosition - boundaryArc;
    bool startInside = keepAfter ? (startDistance >= 0.0f) : (startDistance <= 0.0f);

    for (size_t pointIndex = 0; pointIndex < inputPointCount; ++pointIndex)
    {
        const PolylineClipVertex endPoint = inputPoints[pointIndex];
        const float endDistance = endPoint.ArcPosition - boundaryArc;
        const bool endInside = keepAfter ? (endDistance >= 0.0f) : (endDistance <= 0.0f);

        if (endInside != startInside)
        {
            const float ratio = startDistance / (startDistance - endDistance);
            outputPoints[outputPointCount++] = {
                startPoint.Point + (endPoint.Point - startPoint.Point) * ratio,
                boundaryArc
            };
        }
        if (endInside) {
            outputPoints[outputPointCount++] = endPoint;
        }

        startPoint = endPoint;
        startDistance = endDistance;
        startInside = endInside;
    }
    return outputPointCount;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PIPoint RoundAndClampTrianglePoint(const PPoint& point, const PIRect& clipRect)
{
    const int x = std::clamp(int(std::round(point.x)), clipRect.left, clipRect.right - 1);
    const int y = std::clamp(int(std::round(point.y)), clipRect.top, clipRect.bottom - 1);
    return PIPoint(x, y);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

int GetEllipseSegmentCount(float radiusX, float radiusY, float spanAngle)
{
    const float largestRadius = std::max(std::abs(radiusX), std::abs(radiusY));
    const float absoluteSpan = std::abs(spanAngle);

    if (largestRadius < 1.0f || absoluteSpan < MIN_ELLIPSE_SPAN) {
        return 0;
    }

    int segmentCount = int(std::ceil(absoluteSpan * largestRadius * 0.25f));
    segmentCount = std::clamp(segmentCount, 8, 256);
    return segmentCount;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void AppendEllipseArcPoints(std::vector<PPoint>& points, const PPoint& center, float radiusX, float radiusY, float startAngle, float spanAngle, int segmentCount)
{
    const float angleStep = spanAngle / float(segmentCount);
    const float stepCosine = std::cosf(angleStep);
    const float stepSine = std::sinf(angleStep);
    float angleCosine = std::cosf(startAngle);
    float angleSine = std::sinf(startAngle);

    for (int segmentIndex = 0; segmentIndex <= segmentCount; ++segmentIndex)
    {
        points.push_back(center + PPoint(angleCosine * radiusX, angleSine * radiusY));

        const float nextAngleCosine = angleCosine * stepCosine - angleSine * stepSine;
        angleSine = angleSine * stepCosine + angleCosine * stepSine;
        angleCosine = nextAngleCosine;
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PPoint GetNormalizedPoint(const PPoint& point)
{
    const float lengthSquared = point.LengthSqr();
    if (lengthSquared < MIN_POINT_LENGTH_SQUARED) {
        return PPoint(0.0f, 0.0f);
    }
    const float length = std::sqrtf(lengthSquared);
    return point / length;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

float GetDotProduct(const PPoint& lhs, const PPoint& rhs)
{
    return lhs.x * rhs.x + lhs.y * rhs.y;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

float GetEllipseAngleForDirection(const PPoint& direction, float radiusX, float radiusY)
{
    return std::atan2f(direction.y / radiusY, direction.x / radiusX);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void AppendCircularArcPoints(std::vector<PPoint>& points,
                             const PPoint& center,
                             float radius,
                             const PPoint& startVector,
                             const PPoint& endVector,
                             bool clockwise)
{
    const PPoint startDirection = GetNormalizedPoint(startVector);
    const PPoint endDirection = GetNormalizedPoint(endVector);
    if (radius < MIN_POINT_LENGTH
        || startDirection.LengthSqr() < MIN_POINT_LENGTH_SQUARED
        || endDirection.LengthSqr() < MIN_POINT_LENGTH_SQUARED)
    {
        return;
    }

    const float startAngle = std::atan2f(startDirection.y, startDirection.x);
    const float endAngle = std::atan2f(endDirection.y, endDirection.x);
    float angleSpan = endAngle - startAngle;

    if (clockwise)
    {
        if (angleSpan > 0.0f) {
            angleSpan -= FULL_CIRCLE_RADIANS;
        }
    }
    else if (angleSpan < 0.0f)
    {
        angleSpan += FULL_CIRCLE_RADIANS;
    }

    const int segmentCount = std::clamp(int(std::ceil(std::abs(angleSpan) * radius * 0.25f)), 1, 16);
    for (int segmentIndex = 1; segmentIndex <= segmentCount; ++segmentIndex)
    {
        const float angle = startAngle + angleSpan * float(segmentIndex) / float(segmentCount);
        points.push_back(center + PPoint(std::cosf(angle), std::sinf(angle)) * radius);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

bool GetLineIntersectionPoint(const PPoint& firstLinePoint,
                              const PPoint& firstLineDirection,
                              const PPoint& secondLinePoint,
                              const PPoint& secondLineDirection,
                              PPoint& intersection)
{
    const float denominator = firstLineDirection.x * secondLineDirection.y - firstLineDirection.y * secondLineDirection.x;
    if (std::abs(denominator) < 1.0e-6f) {
        return false;
    }

    const PPoint delta = secondLinePoint - firstLinePoint;
    const float firstLineMultiplier = (delta.x * secondLineDirection.y - delta.y * secondLineDirection.x) / denominator;
    intersection = firstLinePoint + firstLineDirection * firstLineMultiplier;
    return true;
}
}

static inline void validate_brush_origin(const PPoint& origin)
{
    if (!PMath::is_finite(origin.x) || !PMath::is_finite(origin.y)) {
        PERROR_THROW_CODE(PErrorCode::INVAL);
    }
}

static inline bool background_needs_tracking(const PServerBrush& brush)
{
    return brush.GetData().Style != PBrushStyle::SolidPattern || !brush.IsOpaque();
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PServerView::PServerView(
    PRenderTarget& target,
    const PViewFullState& state,
    Ptr<PServerFontInstance> font,
    const PServerBrush& backgroundBrush,
    const PServerBrush& drawingBrush)
    : PViewBase(
        state.Frame,
        state.ScrollOffset,
        state.Flags,
        state.HitMode,
        state.IsVisible ? 0 : 1,
        state.PenWidth,
        state.CapStyle,
        state.JointStyle,
        state.MiterLimit,
        state.DashPattern,
        state.DashOffset)
    , m_BackgroundBrush{backgroundBrush, state.BackgroundBrushOrigin}
    , m_DrawingBrush{drawingBrush, state.DrawingBrushOrigin}
    , m_Name(state.Name)
    , m_RenderTarget(target)
    , m_Bitmap(target.GetBitmap())
    , m_Font(std::move(font))
    , m_FocusKeyboardMode(state.FocusKeyboardMode)
    , m_DrawingMode(state.DrawingMode)
    , m_HasColorTransform(!state.ColorTransform.IsIdentity())
    , m_HasBackgroundBrushes(background_needs_tracking(backgroundBrush))
{
    validate_brush_origin(state.BackgroundBrushOrigin);
    validate_brush_origin(state.DrawingBrushOrigin);

    if (m_HasColorTransform || !state.DrawingBrushColorTransform.IsIdentity() || !state.BackgroundColorTransform.IsIdentity()) {
        m_ColorTransforms = std::make_unique<ColorTransforms>(state.ColorTransform, state.DrawingBrushColorTransform, state.BackgroundColorTransform);
    }
    m_PenPosition = state.PenPosition;
    SetFgColor(state.FgColor);

    if (state.HasDrawingRegion) {
        SetDrawRegion(ptr_new<PRegion>(state.DrawingRegion));
    }
    if (state.HasShapeRegion) {
        SetShapeRegion(ptr_new<PRegion>(state.ShapeRegion));
    }
    g_ServerViewCount++;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PServerView::~PServerView()
{
    g_ServerViewCount--;

    while (!m_ChildrenList.empty())
    {
        const Ptr<PServerView> child = m_ChildrenList.back();
        RemoveChild(child);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PServerView::SetClientHandle(PViewID handle, ServerApplication* ownerApplication)
{
    m_ClientHandle = handle;
    m_OwnerApplication = ownerApplication;
    UpdateClientRootState();
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

bool PServerView::IsOnScreen() const
{
    return m_Bitmap == ApplicationServer::GetScreenBitmap();
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PServerView::HandleAddedToParent(Ptr<PServerView> parent, size_t index)
{
    if (!m_SubtreeRegsDirty) {
        ClearAncestorSubtreeFlags(parent);
    }
    if (m_SubtreeMayHavePixels) {
        MarkAncestorSubtreesWithPixels(parent);
    }
    AdvanceBackgroundGeneration();
    if (m_HasBackgroundBrushes) {
        MarkBackgroundBrushes();
    }

    UpdateClientRootState();

    if (m_IsClientRoot && m_WindowID != INVALID_HANDLE) {
        NotifyScreenPositionChanged();
    }
    if (!parent->IsVisible()) {
        Show(false);
    }
    if (IsOnScreen()) {
        m_RenderTarget.GetServer().InvalidatePointerRoutes();
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PServerView::HandleRemovedFromParent(Ptr<PServerView> parent)
{
    AdvanceBackgroundGeneration();
    if (m_HasBackgroundBrushes) {
        MarkBackgroundBrushes();
    }

    UpdateClientRootState();
    if (IsOnScreen()) {
        m_RenderTarget.GetServer().ViewDetached(this);
    }
    if (!parent->IsVisible()) {
        Show(true);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

    
Ptr<PServerView> PServerView::FindPointerEventRootView(const PPoint& position)
{
    if (!IsVisible() || m_HitMode == PViewHitMode::IgnoreRecursive || !GetBounds().DoIntersect(position)) {
        return nullptr;
    }
    if (m_ShapeConstrainReg != nullptr)
    {
        const PPoint normalizedPosition = position + m_ScrollOffset;
        if (!std::any_of(
            m_ShapeConstrainReg->m_Rects.begin(),
            m_ShapeConstrainReg->m_Rects.end(),
            [normalizedPosition](const PIRect& rect) { return PRect(rect).DoIntersect(normalizedPosition); })) {
            return nullptr;
        }
    }

    if (m_ClientHandle != INVALID_HANDLE && m_HitMode == PViewHitMode::HitTest) {
        return ptr_tmp_cast(this);
    }

    for (Ptr<PServerView> child : p_reverse_ranged(m_ChildrenList))
    {
        Ptr<PServerView> targetRootView = child->FindPointerEventRootView(child->ConvertFromParent(position));
        if (targetRootView != nullptr) {
            return targetRootView;
        }
    }
    return nullptr;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

bool PServerView::SendPointerEvent(const PPointerEvent& event, PPointerCaptureID captureID)
{
    if (m_ClientHandle == INVALID_HANDLE) {
        return false;
    }

    if (!m_OwnerApplication->SendEvent<ASHandlePointerEvent>(m_ClientHandle, event, captureID))
    {
        p_system_log<PLogSeverity::ERROR>(LogCategoryAppServer, "ServerView::SendPointerEvent() failed to send message: {}", strerror(get_last_error()));
        return false;
    }
    return true;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

bool PServerView::SendKeyboardEvent(const PKeyEvent& event, const PString& text)
{
    if (m_ClientHandle == INVALID_HANDLE) {
        return false;
    }

    if (!m_OwnerApplication->SendEvent<ASHandleKeyboardEvent>(m_ClientHandle, event, text))
    {
        p_system_log<PLogSeverity::ERROR>(LogCategoryAppServer, "ServerView::SendKeyboardEvent() failed to send message: {}", strerror(get_last_error()));
        return false;
    }
    return true;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

bool PServerView::SendPointerRootViewUpdate(const PPointerEvent& event, PPointerRootViewUpdateType updateType)
{
    if (m_ClientHandle == INVALID_HANDLE) {
        return false;
    }

    if (!m_OwnerApplication->SendEvent<ASUpdatePointerRootView>(m_ClientHandle, event, updateType))
    {
        p_system_log<PLogSeverity::ERROR>(LogCategoryAppServer, "ServerView::SendPointerRootViewUpdate() failed to send message: {}", strerror(get_last_error()));
        return false;
    }
    return true;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PServerView::AddChild(Ptr<PServerView> child, size_t index)
{
    if (index != INVALID_INDEX && index > m_ChildrenList.size()) index = m_ChildrenList.size();
    LinkChild(child, index);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PServerView::RemoveChild(Ptr<PServerView> child)
{
    UnlinkChild(child);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PServerView::RemoveThis()
{
    const Ptr<PServerView> parent = m_Parent.Lock();
    if (parent != nullptr) {
        parent->RemoveChild(ptr_tmp_cast(this));
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

bool PServerView::IsVisible() const
{
    return m_HideCount == 0;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PServerView::SetFrame(const PRect& rect, bool fromManager)
{
    const PIRect    intFrame(rect);
    const PIRect    prevIFrame = GetIFrame();

    CaptureBackgrounds(BackgroundCaptureMode::FrameChange);

    m_Frame = rect;
    AdvanceBackgroundGeneration();

    const Ptr<PServerView>  parent          = m_Parent.Lock();
    const PPoint            parentOrigin    = (parent != nullptr) ? parent->m_ScreenPos + parent->m_ScrollOffset : PPoint();

    UpdateScreenPos(parentOrigin);
    InvalidateResizedBackground(prevIFrame.Size(), intFrame.Size());

    if (intFrame == prevIFrame) {
        return;
    }
    if (m_HideCount == 0)
    {
        m_DeltaMove += PIPoint(intFrame.left, intFrame.top ) - PIPoint(prevIFrame.left, prevIFrame.top);
        m_DeltaSize += PIPoint(intFrame.Width(), intFrame.Height() ) - PIPoint(prevIFrame.Width(), prevIFrame.Height());

        if (parent != nullptr)
        {
            for (Ptr<PServerView> i = parent; i != nullptr; i = i->GetParent())
            {
                if (!i->m_Flags.Has(PViewFlag::Transparent))
                {
                    i->SetDirtyRegFlags();
                    break;
                }                    
            }
            auto i = parent->GetChildRIterator(ptr_tmp_cast(this));

            if (i != parent->m_ChildrenList.rend())
            {
                for (++i; i != parent->m_ChildrenList.rend(); ++i)
                {
                    const Ptr<PServerView> sibling = *i;
                    PIRect siblingIFrame = sibling->GetIFrame();
                    if (siblingIFrame.DoIntersect(prevIFrame) || siblingIFrame.DoIntersect(intFrame))
                    {
                        sibling->MarkModified(prevIFrame - siblingIFrame.TopLeft());
                        sibling->MarkModified(intFrame - siblingIFrame.TopLeft());
                    }
                }                
            }
        }            
    }
    
    if (fromManager)
    {
        if (!m_OwnerApplication->SendEvent<ASViewFrameChanged>(m_ClientHandle, m_Frame)) {
            p_system_log<PLogSeverity::ERROR>(LogCategoryAppServer, "ServerView::SetFrame() failed to send message: {}", strerror(get_last_error()));
        }
    }
    else if (m_ManagerHandle != INVALID_HANDLE)
    {
        m_RenderTarget.GetServer().NotifyWindowFrameChanged(m_ManagerHandle, m_Frame);
    }
    
    if (parent == nullptr) {
        Invalidate();
    }

    if (IsOnScreen()) {
        m_RenderTarget.GetServer().InvalidatePointerRoutes();
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PServerView::SetDrawRegion(Ptr<PRegion> region)
{
    m_DrawConstrainReg = std::move(region);
    // Drawing clips change neither visibility nor pending damage.
    m_DrawReg = nullptr;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PServerView::SetShapeRegion(Ptr<PRegion> region)
{
    m_ShapeConstrainReg = std::move(region);
    SetDirtyRegFlags();

    if (IsVisible())
    {
        PIRect modifiedFrame = GetIFrame();
        for (Ptr<PServerView> parent = GetParent(); parent != nullptr; parent = parent->GetParent())
        {
            modifiedFrame += PIPoint(parent->GetScrollOffset());
            if (!parent->HasFlags(PViewFlag::Transparent))
            {
                parent->MarkModified(modifiedFrame);
                // Coverage changes can repaint beneath unchanged transparent layers.
                parent->InvalidateSubtree(modifiedFrame);
                break;
            }
            modifiedFrame += parent->GetITopLeft();
        }
    }
    if (IsOnScreen()) {
        m_RenderTarget.GetServer().InvalidatePointerRoutes();
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PServerView::Invalidate(const PIRect& rect)
{
    if (m_HideCount == 0)
    {
        if (m_DamageReg == nullptr) {
            m_DamageReg = ptr_new<PRegion>(rect);
        } else {
            m_DamageReg->Include(rect);
        }
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PServerView::Invalidate(bool reqursive)
{
    if (m_HideCount == 0)
    {
        const PIRect bounds(GetNormalizedBounds());

        if (bounds.IsValid()) {
            m_DamageReg = ptr_new<PRegion>(bounds);
        }
        if (reqursive)
        {
            for (const Ptr<PServerView>& child : m_ChildrenList) {
                child->Invalidate(true);
            }
        }
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PServerView::InvalidateNewAreas()
{
    if (m_HideCount > 0) {
        return;
    }
    /*
    if (m_pcWindow != nullptr && (m_pcWindow->GetDesktopMask() & (1 << get_active_desktop())) == 0 ) {
        return;
    }*/
  
    if (m_HasInvalidRegs)
    {
        if ((m_Flags.Has(PViewFlag::FullUpdateOnResizeH) && m_DeltaSize.x != 0) || (m_Flags.Has(PViewFlag::FullUpdateOnResizeV) && m_DeltaSize.y != 0))
        {
            Invalidate(false);
        }
        else if (m_VisibleReg != nullptr)
        {
            try {
                InvalidateExposedAreas();
            }
            catch (const std::bad_alloc&) {}
        }
        m_PrevVisibleReg = nullptr;

        m_DeltaSize = PIPoint(0, 0);
        m_DeltaMove = PIPoint(0, 0);
    }
    for (const Ptr<PServerView>& child : m_ChildrenList) {
        child->InvalidateNewAreas();
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

struct BlitSortCompare
{
    BlitSortCompare(const PIPoint& deltaMove) : m_DeltaMove(deltaMove) {}
        
    bool operator()(PIRect* lhs, PIRect* rhs) const
    {
        if (lhs->right <= rhs->left || lhs->left >= rhs->right)
        {
            if (m_DeltaMove.x < 0) {
                return lhs->left < rhs->left;
            } else {
                return rhs->left < lhs->left;
            }
        }
        else
        {
            if (m_DeltaMove.y < 0) {
                return lhs->top < rhs->top;
            } else {
                return rhs->top < lhs->top;
            }
        }
    }
    PIPoint m_DeltaMove;
};

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PServerView::MoveChilds(PServerView* movementRoot)
{
    if ( m_HideCount > 0  /*|| nullptr == m_pcBitmap */) {
        return;
    }
/*    if (m_pcWindow != nullptr && (m_pcWindow->GetDesktopMask() & (1 << get_active_desktop())) == 0) {
        return;
    }*/
  
    if (m_HasInvalidRegs)
    {
        const PIRect bounds(GetNormalizedBounds());

        for (Ptr<PServerView> child : m_ChildrenList)
        {
            if (child->m_DeltaMove.x == 0 && child->m_DeltaMove.y == 0) {
                continue;
            }
            if (child->m_FullReg == nullptr || child->m_PrevFullReg == nullptr) {
                continue;
            }

            const Ptr<PRegion> region = ptr_new<PRegion>(*child->m_PrevFullReg);
            region->Intersect(*child->m_FullReg);

            const PIPoint cChildOffset = PIPoint(child->m_ScreenPos);
            const PIPoint cChildMove(child->m_DeltaMove);
            for (PIRect& clip : region->m_Rects)
            {
                // Transform into screen coordinates.
                clip += cChildOffset;
                assert(clip.IsValid());
            }

            child->ExcludeChangedBackgrounds(*region, cChildMove);
            // Descendants can only reuse pixels that were transported with this view.
            PRegion omitted(*child->m_PrevFullReg);
            omitted.Exclude(*region, -cChildOffset);
            if (!omitted.IsEmpty()) {
                child->ExcludeFromPreviousRegions(omitted, PIPoint(0));
            }
            if (region->IsEmpty()) {
                continue;
            }

            std::vector<PIRect*> clipList;
            clipList.reserve(region->m_Rects.size());

            for (PIRect& clip : region->m_Rects) {
                clipList.push_back(&clip);
            }
            std::sort(clipList.begin(), clipList.end(), BlitSortCompare(cChildMove));
            m_Bitmap->m_Driver->ClearBrush();

            for (const PIRect* clip : clipList) {
                m_Bitmap->m_Driver->CopyRect(m_Bitmap, m_Bitmap, PColor(), m_RenderFgColor, *clip - cChildMove, clip->TopLeft(), PDrawingMode::Copy);
            }
            // Earlier siblings have moved; later siblings still use their old source positions.
            bool alreadyMoved = true;
            for (const Ptr<PServerView>& sibling : m_ChildrenList)
            {
                if (sibling == child)
                {
                    alreadyMoved = false;
                }
                else
                {
                    const PIPoint sourcePosition = PIPoint(sibling->m_ScreenPos) - (alreadyMoved ? PIPoint(0) : sibling->m_DeltaMove);
                    sibling->ExcludeFromPreviousRegions(*region, -sourcePosition);
                }
            }
            // Ancestor siblings have moved, but later branches have not processed their descendants yet.
            for (Ptr<PServerView> branch = ptr_tmp_cast(this); branch != movementRoot;)
            {
                const Ptr<PServerView>   parent  = branch->GetParent();
                auto                    sibling = parent->GetChildIterator(branch);
                for (++sibling; sibling != parent->m_ChildrenList.end(); ++sibling) {
                    (*sibling)->ExcludeFromPreviousRegions(*region, -PIPoint((*sibling)->m_ScreenPos));
                }
                branch = parent;
            }
        }

        // Since the parent window is shrinked before the children is moved
        // we may need to redraw the right and bottom edges.

        Ptr<PServerView> parent = m_Parent.Lock();
        if ( parent != nullptr && (m_DeltaMove.x != 0 || m_DeltaMove.y != 0) )
        {
            if (parent->m_DeltaSize.x < 0)
            {
                PIRect rect = bounds;
                const PIRect parentIFrame = parent->GetIFrame();

                rect.left = rect.right + int(parent->m_DeltaSize.x + parentIFrame.right - parentIFrame.left - GetIFrame().right);

                if (rect.IsValid()) {
                    Invalidate(rect);
                }
            }
            if (parent->m_DeltaSize.y < 0)
            {
                PIRect rect = bounds;
                const PIRect parentIFrame = parent->GetIFrame();

                rect.top = rect.bottom + int(parent->m_DeltaSize.y + parentIFrame.bottom - parentIFrame.top - GetIFrame().bottom);

                if (rect.IsValid()) {
                    Invalidate(rect);
                }
            }
        }
        m_PrevFullReg = nullptr;
    }
    for (Ptr<PServerView> child : m_ChildrenList) {
        child->MoveChilds(movementRoot);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PServerView::RebuildRegion()
{
    if (m_HideCount > 0)
    {
        if (m_VisibleReg != nullptr) {
            DeleteRegions();
        }
        return;
    }
    // A failed rebuild can leave new regions in a partially updated subtree.
    m_SubtreeMayHavePixels = true;

    if (m_HasInvalidRegs)
    {
        m_DrawReg = nullptr;

        assert(m_PrevVisibleReg == nullptr);
        assert(m_PrevFullReg == nullptr);

        m_PrevVisibleReg = m_VisibleReg;
        m_PrevFullReg = m_FullReg;

        const Ptr<PServerView> parent = m_Parent.Lock();

        if (parent == nullptr)
        {
            m_FullReg = ptr_new<PRegion>(GetIFrame());
        }
        else
        {
            const PIRect intFrame = GetIFrame();
            assert(parent->m_FullReg != nullptr);
            if (parent->m_FullReg == nullptr) {
                m_FullReg = ptr_new<PRegion>(intFrame.Bounds());
            } else {
                m_FullReg = ptr_new<PRegion>(*parent->m_FullReg, intFrame + PIPoint(parent->m_ScrollOffset), true);
            }
            if (m_ShapeConstrainReg != nullptr) {
                m_FullReg->Intersect(*m_ShapeConstrainReg);
            }
            const PIPoint   topLeft(intFrame.TopLeft());
            auto            sibling = parent->GetChildIterator(ptr_tmp_cast(this));

            if (sibling != parent->m_ChildrenList.end())
            {
                for (++sibling; sibling != parent->m_ChildrenList.end(); ++sibling) // Loop over all siblings above us.
                {
                    if (sibling->m_HideCount == 0 && sibling->GetIFrame().DoIntersect(intFrame)) {
                        sibling->ExcludeFromRegion(*m_FullReg, -topLeft);
                    }
                }
            }
            m_FullReg->Optimize();
        }
        if (m_ChildrenList.empty() || m_Flags.Has(PViewFlag::DrawOnChildren) || m_FullReg->IsEmpty())
        {
            m_VisibleReg = m_FullReg;
        }
        else
        {
            m_VisibleReg = ptr_new<PRegion>(*m_FullReg);

            const PIPoint   scrollOffset(m_ScrollOffset);
            bool            regModified = false;

            for (const Ptr<PServerView>& child : m_ChildrenList)
            {
                if (child->ExcludeFromRegion(*m_VisibleReg, scrollOffset)) {
                    regModified = true;
                }
            }
            if (regModified) {
                m_VisibleReg->Optimize();
            }
        }
    }
    bool subtreeMayHavePixels = m_FullReg != nullptr && !m_FullReg->IsEmpty();

    for (const Ptr<PServerView>& child : m_ChildrenList)
    {
        child->RebuildRegion();
        subtreeMayHavePixels |= child->m_SubtreeMayHavePixels;
    }
    m_SubtreeMayHavePixels = subtreeMayHavePixels;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

bool PServerView::ExcludeFromRegion(PRegion& region, const PIPoint& offset)
{
    if (m_HideCount == 0)
    {
        if (!m_Flags.Has(PViewFlag::Transparent))
        {
            if (m_ShapeConstrainReg == nullptr) {
                region.Exclude(GetIFrame() + offset);
            } else {
                region.Exclude(*m_ShapeConstrainReg, GetITopLeft() + offset);
            }
            return true;
        }
        else
        {
            bool wasModified = false;
            const PIPoint framePos = GetITopLeft();
            const PIPoint scrollOffset(m_ScrollOffset);
            if (m_ShapeConstrainReg != nullptr)
            {
                PRegion shapedCoverage(region);
                shapedCoverage.Intersect(*m_ShapeConstrainReg, framePos + offset);

                PRegion remaining(shapedCoverage);

                for (const Ptr<PServerView>& child : m_ChildrenList)
                {
                    if (child->ExcludeFromRegion(remaining, offset + framePos + scrollOffset)) {
                        wasModified = true;
                    }
                }
                if (wasModified)
                {
                    // Only opaque descendant coverage inside this shape occludes underlying views.
                    shapedCoverage.Exclude(remaining);
                    region.Exclude(shapedCoverage);
                }
            }
            else
            {
                for (const Ptr<PServerView>& child : m_ChildrenList)
                {
                    if (child->ExcludeFromRegion(region, offset + framePos + scrollOffset)) {
                        wasModified = true;
                    }
                }
            }
            return wasModified;
        }
    }
    return false;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PServerView::ClearDirtyRegFlags()
{
    m_HasInvalidRegs = false;
    m_SubtreeRegsDirty = false;

    for (const Ptr<PServerView>& child : m_ChildrenList) {
        child->ClearDirtyRegFlags();
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PServerView::HandleDisplayDriverReset()
{
    // A flush can interrupt MoveChilds(). Old pixels and pending pixel moves are invalid after a device reset.
    m_PrevVisibleReg = nullptr;
    m_PrevFullReg = nullptr;
    m_DrawReg = nullptr;
    m_DeltaMove = PIPoint(0);
    m_DeltaSize = PIPoint(0);
    m_HasInvalidRegs = true;
    m_SubtreeRegsDirty = true;

    for (const Ptr<PServerView>& child : m_ChildrenList) {
        child->HandleDisplayDriverReset();
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

bool PServerView::UpdateRegions(bool requestPaint)
{
    // Leave disconnected subtrees dirty. Attachment schedules a new update.
    if (!IsConnectedToRenderTarget()) {
        return false;
    }
    // Ancestors outside a partial rebuild will not collect the new subtree state.
    if (!m_SubtreeMayHavePixels) {
        MarkAncestorSubtreesWithPixels(GetParent());
    }
    RebuildRegion();
    MoveChilds(this);
    InvalidateNewAreas();

    if (requestPaint) {
        FlushPendingDamage();
    }
    if (m_SubtreeRegsDirty) {
        ClearAncestorSubtreeFlags(GetParent());
    }
    ClearDirtyRegFlags();
    ClearBackgroundSnapshots();

    return true;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PServerView::FlushPendingDamage()
{
    // Structural roots have no paint recipient. Only the screen owns a
    // background to erase when children expose part of their parent.
    if (m_DamageReg != nullptr && m_RenderTarget.GetRootView() == this)
    {
        if (IsOnScreen()) {
            EraseDamage(*m_DamageReg);
        }
        m_DamageReg = nullptr;
    }
    RequestPaintIfNeeded();
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PServerView::DeleteRegions()
{
    assert(m_PrevVisibleReg == nullptr);
    assert(m_PrevFullReg == nullptr);

    m_VisibleReg      = nullptr;
    m_FullReg         = nullptr;
    m_DrawReg         = nullptr;
    m_DamageReg       = nullptr;
    m_ActiveDamageReg = nullptr;
    
    for (Ptr<PServerView> child : m_ChildrenList) {
        child->DeleteRegions();
    }
    m_SubtreeMayHavePixels = false;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

Ptr<PRegion> PServerView::GetRegion()
{
    if ( m_HideCount > 0 ) {
        return nullptr;
    }
    if (m_VisibleReg == nullptr || (m_IsUpdating && m_ActiveDamageReg == nullptr)) {
        return nullptr;
    }

    if ( !m_IsUpdating )
    {
        if ( m_DrawConstrainReg == nullptr )
        {
            return m_VisibleReg;
        }
        else
        {
            if ( m_DrawReg == nullptr )
            {
                m_DrawReg = ptr_new<PRegion>(*m_VisibleReg);
                m_DrawReg->Intersect( *m_DrawConstrainReg );
            }
        }
    }
    else if (m_DrawReg == nullptr && m_VisibleReg != nullptr)
    {
        m_DrawReg = ptr_new<PRegion>(*m_VisibleReg);

        assert(m_ActiveDamageReg != nullptr);
        m_DrawReg->Intersect(*m_ActiveDamageReg);
        if (m_DrawConstrainReg != nullptr) {
            m_DrawReg->Intersect( *m_DrawConstrainReg );
        }
        m_DrawReg->Optimize();
    }
    assert(m_DrawReg != nullptr);
    return m_DrawReg;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PServerView::ToggleDepth()
{
    const Ptr<PServerView> self = ptr_tmp_cast(this);
    const Ptr<PServerView> parent = GetParent();
    if (parent != nullptr)
    {
        if (parent->m_ChildrenList.GetLast() == self)
        {
            parent->RemoveChild(self);
            parent->AddChild(self, 0);
        }
        else
        {
            parent->RemoveChild(self);
            parent->AddChild(self, INVALID_INDEX);
        }

        const Ptr<PServerView> opacParent = GetOpacParent(parent, nullptr);
        assert(opacParent != nullptr);
        opacParent->SetDirtyRegFlags();
    
        const PIRect intFrame = GetIFrame();
        for (Ptr<PServerView> sibling : *parent)
        {
            const PIRect siblingIFrame = sibling->GetIFrame();
            if (siblingIFrame.DoIntersect(intFrame)) {
                sibling->MarkModified(intFrame - siblingIFrame.TopLeft());
            }
        }
        opacParent->UpdateRegions();
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PServerView::BeginUpdate()
{
    if (m_VisibleReg != nullptr && !m_IsUpdating)
    {
        m_IsUpdating = true;
        if (m_Flags.Has(PViewFlag::ClearBackground) && m_ActiveDamageReg != nullptr) {
            EraseDamage(*m_ActiveDamageReg);
        }
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PServerView::EndUpdate( void )
{
    m_ActiveDamageReg = nullptr;
    m_DrawReg         = nullptr;
    
    m_IsUpdating = false;
    
    if (m_DamageReg != nullptr) {
        RequestPaintIfNeeded();
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PServerView::Paint(const PIRect& updateRect)
{
    if ( m_HideCount > 0 || m_IsUpdating == true || m_ClientHandle == INVALID_HANDLE) {
        return;
    }
    if (!m_OwnerApplication->SendEvent<ASPaintView>(m_ClientHandle, updateRect - PIPoint(m_ScrollOffset))) {
        p_system_log<PLogSeverity::ERROR>(LogCategoryAppServer, "ServerView::Paint() failed to send message: {}", strerror(get_last_error()));
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PServerView::RequestPaintIfNeeded()
{
    if ( m_HideCount > 0) {
        return;
    }
    //    if ( m_pcWindow != nullptr && ((m_pcWindow->GetDesktopMask() & (1 << get_active_desktop())) == 0 ||
    //                              m_pcWindow->HasPendingSizeEvents( this )) ) {
    //      return;
    //    }
    
    if (m_DamageReg != nullptr && m_ActiveDamageReg == nullptr && !m_IsUpdating)
    {
        // Transparent views must follow pending repaints through the first opaque ancestor.
        // Already queued ancestor requests have the required order; only unsent damage blocks this request.
        bool hasPendingParentPaint = false;
        if (HasFlags(PViewFlag::Transparent))
        {
            for (Ptr<PServerView> parent = GetParent(); parent != nullptr; parent = parent->GetParent())
            {
                if (parent->m_DamageReg != nullptr)
                {
                    hasPendingParentPaint = true;
                    break;
                }
                if (!parent->HasFlags(PViewFlag::Transparent)) {
                    break;
                }
            }
        }
        if (!hasPendingParentPaint)
        {
            m_ActiveDamageReg = m_DamageReg;
            m_DamageReg = nullptr;
            m_ActiveDamageReg->Optimize();
            Paint(static_cast<PRect>(m_ActiveDamageReg->GetBounds()));
        }
    }
    for (const Ptr<PServerView>& child : m_ChildrenList) {
        child->RequestPaintIfNeeded();
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PServerView::MarkModified(const PIRect& rect)
{
    if (!m_SubtreeRegsDirty && GetNormalizedBounds().DoIntersect(rect))
    {
        m_HasInvalidRegs = true;

        const PIPoint scrollOffset(m_ScrollOffset);

        for (const Ptr<PServerView>& child : m_ChildrenList) {
            child->MarkModified(rect - child->GetITopLeft() - scrollOffset);
        }
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PServerView::SetDirtyRegFlags()
{
    if (!m_SubtreeRegsDirty)
    {
        m_HasInvalidRegs = true;
        m_SubtreeRegsDirty = true;

        for (const Ptr<PServerView>& child : m_ChildrenList) {
            child->SetDirtyRegFlags();
        }
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PServerView::Show(bool doShow)
{
    const bool wasVisible = IsVisible();

    if (doShow)
    {
        assert(m_HideCount > 0);
        m_HideCount--;
    }
    else
    {
        m_HideCount++;
    }

    const bool isVisible = IsVisible();
    if (isVisible != wasVisible)
    {

        const Ptr<PServerView> parent = m_Parent.Lock();
        if (parent != nullptr)
        {
            for (Ptr<PServerView> i = parent; i != nullptr; i = i->GetParent())
            {
                if (!i->m_Flags.Has(PViewFlag::Transparent))
                {
                    i->SetDirtyRegFlags();
                    break;
                }
            }
            const PIRect intFrame = GetIFrame();
            for (Ptr<PServerView> sibling : parent->m_ChildrenList)
            {
                const PIRect siblingIFrame = sibling->GetIFrame();
                if (siblingIFrame.DoIntersect(intFrame)) {
                    sibling->MarkModified(intFrame - siblingIFrame.TopLeft());
                }
            }
        }
        for (auto child = m_ChildrenList.rbegin(); child != m_ChildrenList.rend(); ++child) {
            (*child)->Show(isVisible);
        }
        Invalidate(true);
        if (IsOnScreen()) {
            m_RenderTarget.GetServer().InvalidatePointerRoutes();
        }
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PServerView::SetFocusKeyboardMode(PFocusKeyboardMode mode)
{
    if (mode != m_FocusKeyboardMode)
    {
        m_FocusKeyboardMode = mode;

        m_RenderTarget.GetServer().UpdateViewFocusMode(this);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PServerView::SetHitMode(PViewHitMode mode)
{
    if (m_HitMode != mode)
    {
        m_HitMode = mode;
        if (IsOnScreen()) {
            m_RenderTarget.GetServer().InvalidatePointerRoutes();
        }
    }
}

///////////////////////////////////////////////////////////////////////////////
/// Preserve movement snapshots when resetting geometry-generation stamps.
/// 
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PServerView::InvalidateBrushCaches()
{
    m_BackgroundCacheGeneration = 0;
    m_DrawingCacheGeneration = 0;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PServerView::SetBrush(const PServerBrush& brush)
{
    if (m_DrawingBrush.Brush != brush)
    {
        m_DrawingBrush.Brush = brush;
        m_DrawingCacheGeneration = 0;
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PServerView::SetBackgroundBrush(const PServerBrush& brush)
{
    if (m_BackgroundBrush.Brush != brush)
    {
        m_BackgroundBrush.Brush = brush;
        BackgroundBrushChanged();
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PServerView::SetBrushOrigin(const PPoint& origin)
{
    validate_brush_origin(origin);

    if (m_DrawingBrush.Origin != origin)
    {
        m_DrawingBrush.Origin = origin;
        m_DrawingCacheGeneration = 0;
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PServerView::SetBackgroundBrushOrigin(const PPoint& origin)
{
    validate_brush_origin(origin);

    if (m_BackgroundBrush.Origin != origin)
    {
        m_BackgroundBrush.Origin = origin;
        if (m_BackgroundBrush.Brush.GetData().Style == PBrushStyle::TexturePattern) {
            BackgroundBrushChanged();
        }
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PServerView::SetColorTransform(const PColorTransform& transform)
{
    if (UpdateColorTransform(&ColorTransforms::Foreground, transform))
    {
        m_HasColorTransform = !transform.IsIdentity();
        m_RenderFgColor = TransformDrawingColor(m_FgColor);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PServerView::SetDrawingBrushColorTransform(const PColorTransform& transform)
{
    if (UpdateColorTransform(&ColorTransforms::DrawingBrush, transform)) {
        m_DrawingCacheGeneration = 0;
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PServerView::SetBackgroundColorTransform(const PColorTransform& transform)
{
    if (UpdateColorTransform(&ColorTransforms::Background, transform))
    {
        if (m_BackgroundBrush.Brush.GetData().Style != PBrushStyle::None) {
            BackgroundBrushChanged();
        }
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PServerView::SetFont(Ptr<PServerFontInstance> font)
{
    m_Font = std::move(font);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PServerView::DrawLineTo(const PPoint& toPoint)
{
    DrawLine(m_PenPosition, toPoint);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PServerView::DrawLine(const PPoint& fromPnt, const PPoint& toPnt)
{
    DrawPolyline(std::vector<PPoint>{ fromPnt, toPnt });
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PServerView::DrawThinLine(const PPoint& fromPnt, const PPoint& toPnt )
{
    Ptr<const PRegion> region = GetRegion();
    if (region != nullptr)
    {
        const PIPoint screenPos(m_ScreenPos);
        PIPoint fromPntScr(fromPnt + m_ScrollOffset);
        PIPoint toPntScr(toPnt + m_ScrollOffset);

        PIRect boundingBox;
        if (fromPntScr.x > toPntScr.x) {
            std::swap(toPntScr, fromPntScr);
        }
        boundingBox.left  = fromPntScr.x;
        boundingBox.right = toPntScr.x + 1;
        
        if (fromPntScr.y < toPntScr.y) {
            boundingBox.top    = fromPntScr.y;
            boundingBox.bottom = toPntScr.y + 1;
        } else {
            boundingBox.top  = toPntScr.y;
            boundingBox.bottom = fromPntScr.y + 1;
        }

        fromPntScr += screenPos;
        toPntScr   += screenPos;
        
        const PIRect targetFrame(PIPoint(0), m_Bitmap->m_Size);

        if (PRegion::ClipLine(targetFrame, &fromPntScr, &toPntScr))
        {
            for (const PIRect& clip : region->m_Rects)
            {
                if (clip.DoIntersect(boundingBox))
                {
                    m_Bitmap->m_Driver->DrawLine(m_Bitmap, clip + screenPos, fromPntScr, toPntScr, m_RenderFgColor, m_DrawingMode);
                }
            }
        }
    }
    m_PenPosition = toPnt;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PServerView::DrawRect(const PRect& rect)
{
    const PIRect bounds(rect + m_ScrollOffset);
    if (!bounds.IsValid()) {
        return;
    }
    if (HasDrawingBrush()) {
        FillResolvedRect(rect, GetDrawingBrushState());
    }
    if (HasPen()) {
        DrawRectOutline(bounds);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PServerView::DrawEllipse(const PRect& rect)
{
    if (!rect.IsValid()) {
        return;
    }

    const float radiusX = rect.Width() * 0.5f;
    const float radiusY = rect.Height() * 0.5f;
    const PPoint center((rect.left + rect.right) * 0.5f, (rect.top + rect.bottom) * 0.5f);
    const float penWidth = GetRasterPenWidth();
    const PColor fillColor = GetDrawingBrushColor();
    const bool shouldFill = fillColor.GetAlpha() != 0;
    const bool shouldDrawOutline = HasPen();

    if (!shouldFill && !shouldDrawOutline) {
        return;
    }

    const float segmentRadiusX = radiusX + (shouldDrawOutline ? penWidth : 0.0f);
    const float segmentRadiusY = radiusY + (shouldDrawOutline ? penWidth : 0.0f);
    const int segmentCount = GetEllipseSegmentCount(segmentRadiusX, segmentRadiusY, FULL_CIRCLE_RADIANS);
    if (segmentCount == 0) {
        return;
    }

    if (shouldFill)
    {
        std::vector<PPoint> fillPoints;
        fillPoints.reserve(size_t(segmentCount) + 1);
        AppendEllipseArcPoints(fillPoints, center, radiusX, radiusY, 0.0f, FULL_CIRCLE_RADIANS, segmentCount);

        FillPolygon(fillPoints, fillColor);
    }

    if (shouldDrawOutline)
    {
        const float outlineRadiusX = radiusX + penWidth;
        const float outlineRadiusY = radiusY + penWidth;
        std::vector<PPoint> outlinePoints;
        outlinePoints.reserve((size_t(segmentCount) + 1) * 2);

        AppendEllipseArcPoints(outlinePoints, center, outlineRadiusX, outlineRadiusY, 0.0f, FULL_CIRCLE_RADIANS, segmentCount);
        AppendEllipseArcPoints(outlinePoints, center, radiusX, radiusY, FULL_CIRCLE_RADIANS, -FULL_CIRCLE_RADIANS, segmentCount);
        FillPolygon(outlinePoints, m_RenderFgColor);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PServerView::DrawPie(const PRect& rect, float startAngle, float spanAngle)
{
    if (!rect.IsValid() || std::abs(spanAngle) < MIN_ELLIPSE_SPAN) {
        return;
    }

    if (std::abs(spanAngle) >= FULL_CIRCLE_RADIANS - MIN_ELLIPSE_SPAN)
    {
        DrawEllipse(rect);
        return;
    }

    const float radiusX = rect.Width() * 0.5f;
    const float radiusY = rect.Height() * 0.5f;
    const PPoint center((rect.left + rect.right) * 0.5f, (rect.top + rect.bottom) * 0.5f);
    const float penWidth = GetRasterPenWidth();
    const PColor fillColor = GetDrawingBrushColor();
    const bool shouldFill = fillColor.GetAlpha() != 0;
    const bool shouldDrawOutline = HasPen();

    if (!shouldFill && !shouldDrawOutline) {
        return;
    }

    const float segmentRadiusX = radiusX + (shouldDrawOutline ? penWidth : 0.0f);
    const float segmentRadiusY = radiusY + (shouldDrawOutline ? penWidth : 0.0f);
    const int segmentCount = GetEllipseSegmentCount(segmentRadiusX, segmentRadiusY, spanAngle);
    if (segmentCount == 0) {
        return;
    }

    std::vector<PPoint> innerArcPoints;
    innerArcPoints.reserve(size_t(segmentCount) + 1);
    AppendEllipseArcPoints(innerArcPoints, center, radiusX, radiusY, startAngle, spanAngle, segmentCount);

    if (shouldFill)
    {
        std::vector<PPoint> fillPoints;
        fillPoints.reserve(size_t(segmentCount) + 2);
        fillPoints.push_back(center);
        fillPoints.insert(fillPoints.end(), innerArcPoints.begin(), innerArcPoints.end());

        FillPolygon(fillPoints, fillColor);
    }

    if (shouldDrawOutline)
    {
        const float outlineRadiusX = radiusX + penWidth;
        const float outlineRadiusY = radiusY + penWidth;
        std::vector<PPoint> outerArcPoints;
        outerArcPoints.reserve(size_t(segmentCount) + 1);
        AppendEllipseArcPoints(outerArcPoints, center, outlineRadiusX, outlineRadiusY, startAngle, spanAngle, segmentCount);

        const PPoint& startPoint = innerArcPoints.front();
        const PPoint& endPoint = innerArcPoints.back();
        const PPoint& outerStartPoint = outerArcPoints.front();
        const PPoint& outerEndPoint = outerArcPoints.back();
        const PPoint startDirection = GetNormalizedPoint(startPoint - center);
        const PPoint endDirection = GetNormalizedPoint(endPoint - center);
        const PPoint startArcDirection = GetNormalizedPoint(outerStartPoint - startPoint);
        const PPoint endArcDirection = GetNormalizedPoint(outerEndPoint - endPoint);

        if (startDirection.LengthSqr() >= MIN_POINT_LENGTH_SQUARED
            && endDirection.LengthSqr() >= MIN_POINT_LENGTH_SQUARED
            && startArcDirection.LengthSqr() >= MIN_POINT_LENGTH_SQUARED
            && endArcDirection.LengthSqr() >= MIN_POINT_LENGTH_SQUARED)
        {
            PPoint startOutsideNormal;
            PPoint endOutsideNormal;
            if (spanAngle > 0.0f)
            {
                startOutsideNormal = PPoint(startDirection.y, -startDirection.x);
                endOutsideNormal = PPoint(-endDirection.y, endDirection.x);
            }
            else
            {
                startOutsideNormal = PPoint(-startDirection.y, startDirection.x);
                endOutsideNormal = PPoint(endDirection.y, -endDirection.x);
            }

            const bool isReflexSpan = std::abs(spanAngle) > float(M_PI);
            const bool clockwiseCorner = spanAngle > 0.0f;
            const PPoint startOffsetPoint = startPoint + startOutsideNormal * penWidth;
            const PPoint endOffsetPoint = endPoint + endOutsideNormal * penWidth;
            const PPoint centerStartOffsetPoint = center + startOutsideNormal * penWidth;
            const PPoint centerEndOffsetPoint = center + endOutsideNormal * penWidth;

            PPoint centerMiterDirection = GetNormalizedPoint(startOutsideNormal + endOutsideNormal);
            PPoint centerOuterStartPoint = centerStartOffsetPoint;
            PPoint centerOuterEndPoint = centerEndOffsetPoint;

            PPoint centerMiterPoint;
            const bool hasCenterMiterPoint = GetLineIntersectionPoint(centerStartOffsetPoint, startDirection, centerEndOffsetPoint, endDirection, centerMiterPoint);
            if (hasCenterMiterPoint)
            {
                const PPoint candidateMiterDirection = GetNormalizedPoint(centerMiterPoint - center);
                if (candidateMiterDirection.LengthSqr() >= MIN_POINT_LENGTH_SQUARED) {
                    centerMiterDirection = candidateMiterDirection;
                }
            }

            bool useFullOuterEllipseJoin = isReflexSpan && !hasCenterMiterPoint;
            if (isReflexSpan && hasCenterMiterPoint)
            {
                const float centerJoinTolerance = 1.0e-4f;
                const float startMiterDistance = GetDotProduct(centerMiterPoint - center, startDirection);
                const float endMiterDistance = GetDotProduct(centerMiterPoint - center, endDirection);
                const float startRadiusLengthSquared = (startPoint - center).LengthSqr();
                const float endRadiusLengthSquared = (endPoint - center).LengthSqr();
                const float startMiterDistanceWithoutTolerance = startMiterDistance - centerJoinTolerance;
                const float endMiterDistanceWithoutTolerance = endMiterDistance - centerJoinTolerance;
                useFullOuterEllipseJoin =
                    (startMiterDistanceWithoutTolerance > 0.0f && PMath::square(startMiterDistanceWithoutTolerance) > startRadiusLengthSquared)
                    || (endMiterDistanceWithoutTolerance > 0.0f && PMath::square(endMiterDistanceWithoutTolerance) > endRadiusLengthSquared);
            }

            if (useFullOuterEllipseJoin)
            {
                const int fullSegmentCount = GetEllipseSegmentCount(outlineRadiusX, outlineRadiusY, FULL_CIRCLE_RADIANS);
                std::vector<PPoint> outlinePoints;
                outlinePoints.reserve(size_t(fullSegmentCount) + innerArcPoints.size() + 3);

                const float outerSeamAngle = GetEllipseAngleForDirection(startDirection, outlineRadiusX, outlineRadiusY);
                AppendEllipseArcPoints(outlinePoints, center, outlineRadiusX, outlineRadiusY, outerSeamAngle, FULL_CIRCLE_RADIANS, fullSegmentCount);
                outlinePoints.push_back(center);
                for (auto pointIterator = innerArcPoints.rbegin(); pointIterator != innerArcPoints.rend(); ++pointIterator)
                {
                    outlinePoints.push_back(*pointIterator);
                }
                outlinePoints.push_back(center);
                FillPolygon(outlinePoints, m_RenderFgColor);
                return;
            }

            if (isReflexSpan && hasCenterMiterPoint)
            {
                centerOuterStartPoint = centerMiterPoint;
                centerOuterEndPoint = centerMiterPoint;
            }
            else if (centerMiterDirection.LengthSqr() >= MIN_POINT_LENGTH_SQUARED)
            {
                const PPoint centerChamferPoint = center + centerMiterDirection * penWidth;
                const PPoint centerChamferDirection(-centerMiterDirection.y, centerMiterDirection.x);
                PPoint centerChamferStartPoint;
                PPoint centerChamferEndPoint;
                if (GetLineIntersectionPoint(centerStartOffsetPoint, startDirection, centerChamferPoint, centerChamferDirection, centerChamferStartPoint)
                    && GetLineIntersectionPoint(centerEndOffsetPoint, endDirection, centerChamferPoint, centerChamferDirection, centerChamferEndPoint))
                {
                    centerOuterStartPoint = centerChamferStartPoint;
                    centerOuterEndPoint = centerChamferEndPoint;
                }
            }

            std::vector<PPoint> outlinePoints;
            outlinePoints.reserve(innerArcPoints.size() + outerArcPoints.size() + 36);
            outlinePoints.push_back(center);
            outlinePoints.insert(outlinePoints.end(), innerArcPoints.begin(), innerArcPoints.end());
            outlinePoints.push_back(center);
            outlinePoints.push_back(centerOuterEndPoint);
            outlinePoints.push_back(endOffsetPoint);

            const size_t endCornerFirstIndex = outlinePoints.size();
            AppendCircularArcPoints(outlinePoints, endPoint, penWidth, endOutsideNormal, endArcDirection, clockwiseCorner);
            if (outlinePoints.size() > endCornerFirstIndex) {
                outlinePoints.back() = outerEndPoint;
            } else {
                outlinePoints.push_back(outerEndPoint);
            }

            for (size_t pointIndex = outerArcPoints.size() - 1; pointIndex > 0; --pointIndex)
            {
                outlinePoints.push_back(outerArcPoints[pointIndex - 1]);
            }

            const size_t startCornerFirstIndex = outlinePoints.size();
            AppendCircularArcPoints(outlinePoints, startPoint, penWidth, startArcDirection, startOutsideNormal, clockwiseCorner);
            if (outlinePoints.size() > startCornerFirstIndex) {
                outlinePoints.back() = startOffsetPoint;
            } else {
                outlinePoints.push_back(startOffsetPoint);
            }

            outlinePoints.push_back(centerOuterStartPoint);
            if (!isReflexSpan) {
                outlinePoints.push_back(centerOuterEndPoint);
            }
            FillPolygon(outlinePoints, m_RenderFgColor);
        }
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PServerView::FillRect(const PRect& rect, PColor color)
{
    FillColorRect(rect, TransformDrawingColor(color));
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PServerView::FillRect(const PRect& rect, const PServerBrush& brush)
{
    if (brush.GetData().Style != PBrushStyle::None) {
        FillResolvedRect(rect, GetDrawingBrushState(brush));
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PServerView::FillRect(const PRect& rect, const PServerBrush& brush, const PRect& brushFrame)
{
    if (brush.GetData().Style != PBrushStyle::TexturePattern)
    {
        FillRect(rect, brush);
        return;
    }

    // Rasterize the layout before clipping so every fill uses the same mapping.
    const PIRect rasterFrame(brushFrame + m_ScrollOffset);
    if (!rasterFrame.IsValid()) {
        return;
    }
    const PIRect screenFrame = rasterFrame + PIPoint(m_ScreenPos);

    // Reuse layer storage without allowing this call's mapping to satisfy the
    // persistent drawing-brush cache on a subsequent ordinary draw.
    m_DrawingCacheGeneration = 0;
    const PServerBrushBinding binding{brush, {}};
    const PServerBrushState* base = brush.IsOpaque() ? nullptr : &GetBackgroundBrushState();
    ResolveBrushState(m_DrawingBrushState, binding, base, GetDrawingBrushColorTransform(), &screenFrame);
    FillResolvedRect(rect, m_DrawingBrushState);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PServerView::EraseRect(const PRect& rect)
{
    FillResolvedRect(rect, GetBackgroundBrushState());
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PServerView::FillPolygon(std::span<const PPoint> points, PColor fillColor)
{
    if (points.size() < 3) {
        return;
    }
    const Ptr<const PRegion> region = GetRegion();
    if (region == nullptr || region->m_Rects.empty()) {
        return;
    }
    const PIPoint screenPos(m_ScreenPos);
    const PPoint screenOffset = PPoint(screenPos) + m_ScrollOffset;
    PDisplayDriver* driver = m_Bitmap->m_Driver;
    driver->SetFgColor(fillColor);
    PDisplayPolygonBuffer payload = driver->AllocPolygon(m_Bitmap, region->m_Rects.size(), points.size(), m_DrawingMode);
    for (size_t index = 0; index < region->m_Rects.size(); ++index) {
        std::construct_at(payload.ClipRects.data() + index, region->m_Rects[index] + screenPos);
    }
    for (size_t index = 0; index < points.size(); ++index) {
        std::construct_at(payload.Points.data() + index, points[index] + screenOffset);
    }
}

void PServerView::FillCircle(const PPoint& position, float radius)
{
    const Ptr<const PRegion> region = GetRegion();
    if (region != nullptr)
    {
        const PIPoint screenPos(m_ScreenPos);
        PIPoint positionScr(position + m_ScrollOffset);
        const int    radiusRounded = int(radius + 0.5f);
        
        positionScr += screenPos;
        
        const PIRect boundingBox(positionScr.x - radiusRounded - 2, positionScr.y - radiusRounded - 2, positionScr.x + radiusRounded + 2, positionScr.y + radiusRounded + 2);
        for (const PIRect& clip : region->m_Rects)
        {
            const PIRect clipRect = clip + screenPos;
            if (!boundingBox.DoIntersect(clipRect)) {
                continue;
            }
            m_Bitmap->m_Driver->FillCircle(m_Bitmap, clipRect, positionScr, int32_t(roundf(radius)), m_RenderFgColor, m_DrawingMode);
        }
    }    
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PServerView::FillTriangle(const PPoint& pos1, const PPoint& pos2, const PPoint& pos3)
{
    const Ptr<const PRegion> region = GetRegion();
    if (region == nullptr) {
        return;
    }

    const PIPoint screenPos(m_ScreenPos);
    const PPoint screenOffset = PPoint(screenPos) + m_ScrollOffset;
    const PPoint screenPoint1 = pos1 + screenOffset;
    const PPoint screenPoint2 = pos2 + screenOffset;
    const PPoint screenPoint3 = pos3 + screenOffset;
    const PIRect targetFrame(PIPoint(0), m_Bitmap->m_Size);

    const float minX = std::min({ screenPoint1.x, screenPoint2.x, screenPoint3.x });
    const float minY = std::min({ screenPoint1.y, screenPoint2.y, screenPoint3.y });
    const float maxX = std::max({ screenPoint1.x, screenPoint2.x, screenPoint3.x });
    const float maxY = std::max({ screenPoint1.y, screenPoint2.y, screenPoint3.y });
    const PIRect boundingBox(PRect(std::floor(minX), std::floor(minY), std::ceil(maxX) + 1.0f, std::ceil(maxY) + 1.0f));

    if (!targetFrame.DoIntersect(boundingBox)) {
        return;
    }

    std::array<PPoint, 8> clippedPoints =
        {
            screenPoint1,
            screenPoint2,
            screenPoint3
        };

    const size_t clippedPointCount = ClipTrianglePolygon(clippedPoints, 3, targetFrame);

    if (clippedPointCount < 3) {
        return;
    }

    std::array<PIPoint, 8> integerPoints;
    PIRect clippedBoundingBox;
    for (size_t pointIndex = 0; pointIndex < clippedPointCount; ++pointIndex)
    {
        integerPoints[pointIndex] = RoundAndClampTrianglePoint(clippedPoints[pointIndex], targetFrame);
        clippedBoundingBox |= integerPoints[pointIndex];
    }
    ++clippedBoundingBox.right;
    ++clippedBoundingBox.bottom;

    m_Bitmap->m_Driver->SetFgColor(m_RenderFgColor);

    for (const PIRect& clip : region->m_Rects)
    {
        const PIRect clipRect = clip + screenPos;
        if (clipRect.DoIntersect(clippedBoundingBox))
        {
            for (size_t pointIndex = 1; pointIndex < clippedPointCount - 1; ++pointIndex)
            {
                m_Bitmap->m_Driver->FillTriangle(
                    m_Bitmap,
                    clipRect,
                    integerPoints[0],
                    integerPoints[pointIndex],
                    integerPoints[pointIndex + 1],
                    m_DrawingMode);
            }
        }
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PServerView::FillTriangleFan(std::span<const PPoint> points)
{
    if (points.size() < 3) {
        return;
    }
    const Ptr<const PRegion> region = GetRegion();
    if (region == nullptr || region->m_Rects.empty()) {
        return;
    }
    const PIPoint screenPos(m_ScreenPos);
    const PPoint screenOffset = PPoint(screenPos) + m_ScrollOffset;
    PDisplayDriver* driver = m_Bitmap->m_Driver;
    driver->SetFgColor(m_RenderFgColor);
    PDisplayPolygonBuffer payload = driver->AllocTriangleFan(m_Bitmap, region->m_Rects.size(), points.size(), m_DrawingMode);
    for (size_t index = 0; index < region->m_Rects.size(); ++index) {
        std::construct_at(payload.ClipRects.data() + index, region->m_Rects[index] + screenPos);
    }
    for (size_t index = 0; index < points.size(); ++index) {
        std::construct_at(payload.Points.data() + index, points[index] + screenOffset);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PServerView::FillTriangleStrip(std::span<const PPoint> points)
{
    if (points.size() < 3) {
        return;
    }
    const Ptr<const PRegion> region = GetRegion();
    if (region == nullptr || region->m_Rects.empty()) {
        return;
    }
    const PIPoint screenPos(m_ScreenPos);
    const PPoint screenOffset = PPoint(screenPos) + m_ScrollOffset;
    PDisplayDriver* driver = m_Bitmap->m_Driver;
    driver->SetFgColor(m_RenderFgColor);
    PDisplayPolygonBuffer payload = driver->AllocTriangleStrip(m_Bitmap, region->m_Rects.size(), points.size(), m_DrawingMode);
    for (size_t index = 0; index < region->m_Rects.size(); ++index) {
        std::construct_at(payload.ClipRects.data() + index, region->m_Rects[index] + screenPos);
    }
    for (size_t index = 0; index < points.size(); ++index) {
        std::construct_at(payload.Points.data() + index, points[index] + screenOffset);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PServerView::BeginTriangles(PTriangleMode mode, size_t countHint)
{
    m_TriangleMode = mode;
    m_TrianglePoints.clear();
    m_TrianglePoints.reserve(countHint);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PServerView::AddTriangle(const PPoint& position)
{
    m_TrianglePoints.push_back(position);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PServerView::EndTriangles()
{
    switch (m_TriangleMode)
    {
        case PTriangleMode::Fan:
            FillTriangleFan(m_TrianglePoints);
            break;
        case PTriangleMode::Strip:
            FillTriangleStrip(m_TrianglePoints);
            break;
    }
    m_TrianglePoints.clear();
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PServerView::DrawPolyline(std::span<const PPoint> points)
{
    if (points.size() < 2) {
        return;
    }
    if (m_PenWidth > 1.0f)
    {
        if (m_DashPattern.empty()) {
            RenderSolidPolyline(points);
        } else {
            RenderDashedPolyline(points);
        }
    }
    else
    {
        if (m_DashPattern.empty()) {
            for (size_t pointIndex = 1; pointIndex < points.size(); ++pointIndex) {
                DrawThinLine(points[pointIndex - 1], points[pointIndex]);
            }
        } else {
            RenderDashedThinPolyline(points);
        }
    }
    m_PenPosition = points.back();
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PServerView::BeginPolyline()
{
    m_PolylinePoints.clear();
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PServerView::AddPolylinePoint(const PPoint& point)
{
    m_PolylinePoints.push_back(point);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PServerView::EndPolyline()
{
    if (m_PolylinePoints.size() < 2)
    {
        m_PolylinePoints.clear();
        return;
    }
    DrawPolyline(m_PolylinePoints);
    m_PolylinePoints.clear();
}

///////////////////////////////////////////////////////////////////////////////
/// The fill's raster bounds are also the outline's inner boundary. Common
/// solid miter borders use four nonoverlapping hardware fills. Other borders
/// reuse the polyline polygon clipping and corner rendering.
///
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PServerView::DrawRectOutline(const PIRect& bounds)
{
    const float penWidth = GetRasterPenWidth();
    const PRect rect = PRect(bounds) - m_ScrollOffset;
    const bool solidPixelBorder = m_DashPattern.empty() && m_DrawingMode == PDrawingMode::Copy && penWidth == std::floor(penWidth);
    if (solidPixelBorder)
    {
        const bool miterCorners = m_JointStyle == PJointStyle::Miter && m_MiterLimit >= std::sqrt(2.0f);
        const PRect outer = rect.GetResized(-penWidth, -penWidth, penWidth, penWidth);
        const float left = miterCorners ? outer.left : rect.left;
        const float right = miterCorners ? outer.right : rect.right;
        // Bias coordinates inside their integer bins, as for text backgrounds.
        const PPoint rasterBias(0.5f, 0.5f);
        FillColorRect(PRect(left, outer.top, right, rect.top) + rasterBias, m_RenderFgColor);
        FillColorRect(PRect(left, rect.bottom, right, outer.bottom) + rasterBias, m_RenderFgColor);
        FillColorRect(PRect(outer.left, rect.top, rect.left, rect.bottom) + rasterBias, m_RenderFgColor);
        FillColorRect(PRect(rect.right, rect.top, outer.right, rect.bottom) + rasterBias, m_RenderFgColor);
        if (miterCorners) {
            return;
        }
    }
    std::array<PolylineSegData, RECTANGLE_OUTLINE_SEGMENT_COUNT> segments;
    std::array<PolylineJointData, RECTANGLE_OUTLINE_SEGMENT_COUNT> joints;
    BuildRectOutlineGeometry(rect, segments, joints);
    const float totalLength = segments.back().cumLen + segments.back().segLen;
    if (solidPixelBorder)
    {
        for (size_t index = 1; index < joints.size(); ++index) {
            RenderClippedPolylineJoint(segments, joints[index], index, penWidth, 0.0f, totalLength);
        }
    }
    else if (m_DashPattern.empty())
    {
        RenderClippedPolylineElement(segments, joints, penWidth, 0.0f, totalLength, totalLength, false);
    }
    else
    {
        RenderDashedRectOutline(segments, joints, totalLength);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// Build an outward stroke directly from the rectangle's inner boundary.
/// Starting midway along the top edge puts the closed seam on a straight
/// segment, so all four corners use ordinary polyline joins without end caps.
///
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PServerView::BuildRectOutlineGeometry(
    const PRect& rect,
    std::array<PolylineSegData, RECTANGLE_OUTLINE_SEGMENT_COUNT>& segments,
    std::array<PolylineJointData, RECTANGLE_OUTLINE_SEGMENT_COUNT>& joints) const
{
    const float penWidth = GetRasterPenWidth();
    const PPoint start(rect.left + rect.Width() * 0.5f, rect.top);
    const std::array<PPoint, RECTANGLE_OUTLINE_SEGMENT_COUNT + 1> points =
    {
        start, rect.TopRight(), rect.BottomRight(), rect.BottomLeft(), rect.TopLeft(), start
    };
    const std::array<PPoint, RECTANGLE_OUTLINE_SEGMENT_COUNT> directions =
    {
        PPoint(1.0f, 0.0f), PPoint(0.0f, 1.0f), PPoint(-1.0f, 0.0f), PPoint(0.0f, -1.0f), PPoint(1.0f, 0.0f)
    };
    float perimeter = 0.0f;
    for (size_t index = 0; index < segments.size(); ++index)
    {
        PolylineSegData& segment = segments[index];
        segment.dir = directions[index];
        segment.norm = PPoint(-segment.dir.y, segment.dir.x);
        const PPoint delta = points[index + 1] - points[index];
        segment.segLen = std::abs(delta.x) + std::abs(delta.y);
        segment.cumLen = perimeter;
        segment.srcStart = points[index];
        segment.startL = points[index] - segment.norm * penWidth;
        segment.startR = points[index];
        segment.endL = points[index + 1] - segment.norm * penWidth;
        segment.endR = points[index + 1];
        perimeter += segment.segLen;
        if (index != 0)
        {
            PolylineJointData& joint = joints[index];
            joint.vertex = points[index];
            joint.innerPoint = joint.vertex;
            joint.outerPrev = segments[index - 1].endL;
            joint.outerNext = segment.startL;
            joint.prevDir = segments[index - 1].dir;
            joint.dir = segment.dir;
            joint.crossZ = 1.0f;
            joint.sign = -1.0f;
        }
    }
}

///////////////////////////////////////////////////////////////////////////////
/// Continue dash phase around the entire closed outline. Spaces stay unwritten:
/// the drawing brush belongs to the rectangle's interior, not its outer border.
/// Dash clipping and corner geometry are shared with ordinary polylines.
///
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PServerView::RenderDashedRectOutline(
    std::span<const PolylineSegData> segments,
    std::span<const PolylineJointData> joints,
    float totalLength)
{
    const float penWidth = GetRasterPenWidth();
    float patternLength = 0.0f;
    for (const float length : m_DashPattern) {
        patternLength += length;
    }
    if (patternLength < 1e-6f) {
        return;
    }
    size_t patternIndex = 0;
    float patternPosition = std::fmod(m_DashOffset, patternLength);
    if (patternPosition < 0.0f) {
        patternPosition += patternLength;
    }
    while (patternPosition >= m_DashPattern[patternIndex])
    {
        patternPosition -= m_DashPattern[patternIndex];
        patternIndex = (patternIndex + 1) % m_DashPattern.size();
    }
    float remaining = (m_DashPattern[patternIndex] - patternPosition) * penWidth;
    float position = 0.0f;
    while (position < totalLength)
    {
        const float end = std::min(position + remaining, totalLength);
        if ((patternIndex % 2) == 0 && end > position) {
            RenderClippedPolylineElement(segments, joints, penWidth, position, end, totalLength, false);
        }
        position = end;
        patternIndex = (patternIndex + 1) % m_DashPattern.size();
        remaining = m_DashPattern[patternIndex] * penWidth;
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PServerView::RenderSolidPolyline(std::span<const PPoint> points)
{
    std::vector<PolylineSegData>   segs;
    std::vector<PolylineJointData> joints;

    const float halfWidth = m_PenWidth * 0.5f;

    BuildPolylineGeometry(points, halfWidth, segs, joints);
    if (segs.empty()) {
        return;
    }
    std::vector<PPoint> strip;
    BuildPolylineElement(segs, joints, halfWidth,
                         0, 0.0f, segs.size() - 1, 1.0f,
                         true, true,
                         strip);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PServerView::RenderDashedPolyline(std::span<const PPoint> points)
{
    const size_t patternSize = m_DashPattern.size();
    if (patternSize == 0) {
        return;
    }
    const float halfWidth = m_PenWidth * 0.5f;

    std::vector<PolylineSegData>   segs;
    std::vector<PolylineJointData> joints;
    BuildPolylineGeometry(points, halfWidth, segs, joints);
    if (segs.empty()) {
        return;
    }

    const float totalLen = segs.back().cumLen + segs.back().segLen;
    const float capExtension = (m_CapStyle == PCapStyle::Flat) ? 0.0f : halfWidth;
    const float renderStart = -capExtension;
    const float renderEnd = totalLen + capExtension;
    float patternLength = 0.0f;
    for (const float elementLength : m_DashPattern) {
        patternLength += elementLength;
    }
    if (patternLength < 1e-6f) {
        return;
    }

    size_t patternIndex = 0;
    float patternPosition = m_DashOffset;
    patternPosition = std::fmod(patternPosition, patternLength);
    if (patternPosition < 0.0f) {
        patternPosition += patternLength;
    }
    while (patternPosition >= m_DashPattern[patternIndex])
    {
        patternPosition -= m_DashPattern[patternIndex];
        patternIndex = (patternIndex + 1) % patternSize;
    }
    float dashPos = patternPosition / m_DashPattern[patternIndex];

    // Clip the solid geometry to each dash/space interval so adjacent colors
    // partition the same footprint as the undashed polyline.
    float arcPos = renderStart;

    while (arcPos < renderEnd - 1e-6f)
    {
        const float elementLen  = m_DashPattern[patternIndex] * m_PenWidth;
        const float remainInEl  = elementLen * (1.0f - dashPos);
        const float step        = std::min(remainInEl, renderEnd - arcPos);
        const bool  isSolid     = (patternIndex % 2) == 0;
        const float arcStart    = arcPos;
        const float arcEnd      = arcPos + step;

        if (isSolid)
        {
            RenderClippedPolylineElement(segs, joints, halfWidth,
                                         arcStart, arcEnd, totalLen);
        }
        else if (m_DrawingMode == PDrawingMode::Copy && HasDrawingBrush())
        {
            const PColor savedFgColor = m_RenderFgColor;
            m_RenderFgColor = GetDrawingBrushColor();
            RenderClippedPolylineElement(segs, joints, halfWidth,
                                         arcStart, arcEnd, totalLen);
            m_RenderFgColor = savedFgColor;
        }

        arcPos  += step;
        dashPos += step / elementLen;
        if (dashPos >= 1.0f - 1e-6f)
        {
            dashPos      = 0.0f;
            patternIndex = (patternIndex + 1) % patternSize;
        }
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PServerView::RenderDashedThinPolyline(std::span<const PPoint> points)
{
    const size_t patternSize = m_DashPattern.size();
    if (patternSize == 0) {
        return;
    }

    float patternLength = 0.0f;
    for (const float elementLength : m_DashPattern) {
        patternLength += elementLength;
    }
    if (patternLength < 1e-6f) {
        return;
    }

    size_t patternIndex = 0;
    float patternPosition = std::fmod(m_DashOffset, patternLength);
    if (patternPosition < 0.0f) {
        patternPosition += patternLength;
    }
    while (patternPosition >= m_DashPattern[patternIndex])
    {
        patternPosition -= m_DashPattern[patternIndex];
        patternIndex = (patternIndex + 1) % patternSize;
    }
    float dashPosition = patternPosition / m_DashPattern[patternIndex];
    const float patternScale = std::max(m_PenWidth, 1.0f);

    for (size_t pointIndex = 1; pointIndex < points.size(); ++pointIndex)
    {
        const PPoint segmentStart = points[pointIndex - 1];
        const PPoint segmentDelta = points[pointIndex] - segmentStart;
        const float segmentLengthSquared = segmentDelta.LengthSqr();
        if (segmentLengthSquared < PMath::square(1e-6f)) {
            continue;
        }
        const float segmentLength = std::sqrtf(segmentLengthSquared);

        const PPoint segmentDirection = segmentDelta / segmentLength;
        float segmentPosition = 0.0f;
        while (segmentPosition < segmentLength - 1e-6f)
        {
            const float elementLength = m_DashPattern[patternIndex] * patternScale;
            const float remainingLength = elementLength * (1.0f - dashPosition);
            const float stepLength = std::min(remainingLength, segmentLength - segmentPosition);
            const PPoint dashStart = segmentStart + segmentDirection * segmentPosition;
            const PPoint dashEnd = dashStart + segmentDirection * stepLength;
            const bool isSolid = (patternIndex % 2) == 0;

            if (isSolid)
            {
                DrawThinLine(dashStart, dashEnd);
            }
            else if (m_DrawingMode == PDrawingMode::Copy && HasDrawingBrush())
            {
                const PColor savedFgColor = m_RenderFgColor;
                m_RenderFgColor = GetDrawingBrushColor();
                DrawThinLine(dashStart, dashEnd);
                m_RenderFgColor = savedFgColor;
            }

            segmentPosition += stepLength;
            dashPosition += stepLength / elementLength;
            if (dashPosition >= 1.0f - 1e-6f)
            {
                dashPosition = 0.0f;
                patternIndex = (patternIndex + 1) % patternSize;
            }
        }
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PServerView::BuildPolylineGeometry(std::span<const PPoint> points, float halfWidth,
                                        std::vector<PolylineSegData>&   outSegs,
                                        std::vector<PolylineJointData>& outJoints)
{
    outSegs.clear();
    outJoints.clear();

    // First pass: collect non-degenerate segments.
    struct RawSeg
    {
        PPoint srcStart;
        PPoint dir;
        PPoint norm;
        float  length;
    };
    std::vector<RawSeg> rawSegs;
    rawSegs.reserve(points.size());

    for (size_t i = 0; i + 1 < points.size(); ++i)
    {
        const PPoint delta = points[i + 1] - points[i];
        const float  segmentLengthSquared = delta.LengthSqr();
        if (segmentLengthSquared < PMath::square(1e-6f)) {
            continue;
        }
        const float segmentLength = std::sqrtf(segmentLengthSquared);
        const PPoint dir = delta / segmentLength;
        rawSegs.push_back({ points[i], dir, PPoint(-dir.y, dir.x), segmentLength });
    }

    if (rawSegs.empty()) {
        return;
    }

    const size_t segCount = rawSegs.size();
    outSegs.resize(segCount);
    outJoints.resize(segCount); // outJoints[i] = joint between seg i-1 and seg i

    // Second pass: compute joint data at each interior vertex.
    for (size_t i = 1; i < segCount; ++i)
    {
        const PPoint& prevDir  = rawSegs[i - 1].dir;
        const PPoint& prevNorm = rawSegs[i - 1].norm;
        const PPoint& dir      = rawSegs[i].dir;
        const PPoint& norm     = rawSegs[i].norm;
        const PPoint& vertex   = rawSegs[i].srcStart;

        PolylineJointData& joint = outJoints[i];
        joint.vertex  = vertex;
        joint.prevDir = prevDir;
        joint.dir     = dir;

        const float crossZ  = prevDir.x * dir.y - prevDir.y * dir.x;
        const float dotProd = prevDir.x * dir.x + prevDir.y * dir.y;
        joint.crossZ = crossZ;

        if (std::abs(crossZ) < 1e-4f)
        {
            if (dotProd >= 0.0f)
            {
                joint.isCollinear = true;
                joint.innerPoint  = vertex;
                joint.outerPrev   = vertex;
                joint.outerNext   = vertex;
            }
            else
            {
                joint.isHairpin  = true;
                joint.innerPoint = vertex;
                joint.sign = (crossZ >= 0.0f) ? -1.0f : 1.0f;
                joint.outerPrev = vertex + prevNorm * joint.sign * halfWidth;
                joint.outerNext = vertex + norm     * joint.sign * halfWidth;
            }
        }
        else
        {
            joint.sign = (crossZ < 0.0f) ? 1.0f : -1.0f;

            const PPoint outerPrev     = vertex + prevNorm * joint.sign * halfWidth;
            const PPoint outerNext     = vertex + norm     * joint.sign * halfWidth;
            const PPoint innerEdgePrev = vertex - prevNorm * joint.sign * halfWidth;
            const PPoint innerEdgeNext = vertex - norm     * joint.sign * halfWidth;
            const PPoint innerDelta    = innerEdgeNext - innerEdgePrev;
            const float  t             = (innerDelta.x * dir.y - innerDelta.y * dir.x) / crossZ;
            const PPoint candidateInner = innerEdgePrev + prevDir * t;
            const PPoint nextInnerOffset = candidateInner - innerEdgeNext;
            const float nextT = nextInnerOffset.x * dir.x + nextInnerOffset.y * dir.y;
            const bool extendsBeforePreviousSegment = t < -rawSegs[i - 1].length;
            const bool extendsPastNextSegment = nextT > rawSegs[i].length;

            if (extendsBeforePreviousSegment || extendsPastNextSegment)
            {
                joint.isHairpin  = true;
                joint.innerPoint = vertex;
                joint.outerPrev  = outerPrev;
                joint.outerNext  = outerNext;
            }
            else
            {
                if ((candidateInner - vertex).LengthSqr() > PMath::square(halfWidth * 10.0f + 100.0f))
                {
                    joint.isHairpin  = true;
                    joint.innerPoint = vertex;
                }
                else
                {
                    joint.innerPoint = candidateInner;
                }
                joint.outerPrev = outerPrev;
                joint.outerNext = outerNext;
            }
        }
    }

    // Third pass: assign segment corner points using the joint data.
    float cumLen = 0.0f;
    for (size_t i = 0; i < segCount; ++i)
    {
        PolylineSegData& seg = outSegs[i];
        seg.dir      = rawSegs[i].dir;
        seg.norm     = rawSegs[i].norm;
        seg.segLen   = rawSegs[i].length;
        seg.cumLen   = cumLen;
        seg.srcStart = rawSegs[i].srcStart;
        cumLen      += seg.segLen;

        // Start corners.
        if (i == 0)
        {
            seg.startL = seg.srcStart - seg.norm * halfWidth;
            seg.startR = seg.srcStart + seg.norm * halfWidth;
        }
        else
        {
            const PolylineJointData& joint = outJoints[i];
            if (joint.isCollinear || joint.isHairpin)
            {
                seg.startL = joint.vertex - seg.norm * halfWidth;
                seg.startR = joint.vertex + seg.norm * halfWidth;
            }
            else if (joint.sign > 0.0f)
            {
                seg.startL = joint.innerPoint;
                seg.startR = joint.outerNext;
            }
            else
            {
                seg.startL = joint.outerNext;
                seg.startR = joint.innerPoint;
            }
        }

        // End corners.
        if (i + 1 == segCount)
        {
            const PPoint srcEnd = seg.srcStart + seg.dir * seg.segLen;
            seg.endL = srcEnd - seg.norm * halfWidth;
            seg.endR = srcEnd + seg.norm * halfWidth;
        }
        else
        {
            const PolylineJointData& nextJoint = outJoints[i + 1];
            if (nextJoint.isCollinear || nextJoint.isHairpin)
            {
                seg.endL = nextJoint.vertex - seg.norm * halfWidth;
                seg.endR = nextJoint.vertex + seg.norm * halfWidth;
            }
            else if (nextJoint.sign > 0.0f)
            {
                seg.endL = nextJoint.innerPoint;
                seg.endR = nextJoint.outerPrev;
            }
            else
            {
                seg.endL = nextJoint.outerPrev;
                seg.endR = nextJoint.innerPoint;
            }
        }
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PServerView::EmitJointToStrip(std::vector<PPoint>& strip,
                                   std::vector<PPoint>& additionalTrianglePoints,
                                   const PolylineJointData& joint,
                                   float halfWidth)
{
    // sign > 0 (right turn, outer on R/+norm side):
    //   On entry strip ends with (innerPoint=L, outerPrev=R).
    //   The cap geometry falls naturally from the strip: the odd slot (n+1) holds
    //   outerPrev, so the bevel/miter/arc triangle is geometrically correct.
    //   On exit strip ends with (innerPoint=L, outerNext=R).
    //
    // sign < 0 (left turn, outer on L/−norm side):
    //   On entry strip ends with (outerPrev=L, innerPoint=R).
    //   The odd slot holds innerPoint, not outerPrev, so building the cap from the
    //   strip would draw the wrong triangle. Render cap geometry via separate
    //   FillTriangle / fan calls instead, then bridge the strip.
    //   Strip bridge: +vertex, +innerPoint, +outerNext, +innerPoint
    //     → triangle n (even): incoming wedge (outerPrev, innerPoint, vertex)
    //     → triangle n+1 (odd): degenerate
    //     → triangle n+2 (even): outgoing wedge (vertex, innerPoint, outerNext)
    //     → triangle n+3 (odd): degenerate
    //   On exit strip ends with (outerNext=L, innerPoint=R).

    const PPoint& vertex     = joint.vertex;
    const PPoint& innerPoint = joint.innerPoint;
    const PPoint& outerPrev  = joint.outerPrev;
    const PPoint& outerNext  = joint.outerNext;

    if (m_JointStyle == PJointStyle::Round)
    {
        AppendPolylineRoundJointTriangles(additionalTrianglePoints,
                                           vertex, innerPoint, outerPrev, outerNext,
                                           joint.crossZ, halfWidth);

        // Restart the stem strip at the next segment without drawing the joint
        // body. The complete rounded joint was submitted as one fan above.
        strip.push_back(strip.back());
        if (joint.sign > 0.0f)
        {
            strip.push_back(innerPoint);
            strip.push_back(innerPoint);
            strip.push_back(outerNext);
        }
        else
        {
            strip.push_back(outerNext);
            strip.push_back(outerNext);
            strip.push_back(innerPoint);
        }
        return;
    }

    if (joint.sign > 0.0f)
    {
        // Outer is on the R (+norm) side. Strip ends (innerPoint=L, outerPrev=R).
        switch (m_JointStyle)
        {
            case PJointStyle::Bevel:
                strip.push_back(vertex);
                strip.push_back(outerNext);
                strip.push_back(innerPoint);
                strip.push_back(outerNext);
                break;

            case PJointStyle::Miter:
            {
                const float denom    = joint.prevDir.x * joint.dir.y - joint.prevDir.y * joint.dir.x;
                bool        useBevel = (std::abs(denom) < 1e-6f);
                PPoint      miterPoint;

                if (!useBevel)
                {
                    const PPoint delta = outerNext - outerPrev;
                    const float  mt    = (delta.x * joint.dir.y - delta.y * joint.dir.x) / denom;
                    miterPoint = outerPrev + joint.prevDir * mt;
                    useBevel   = ((miterPoint - vertex).LengthSqr() > PMath::square(m_MiterLimit * m_PenWidth));
                }

                if (useBevel)
                {
                    strip.push_back(vertex);
                    strip.push_back(outerNext);
                    strip.push_back(innerPoint);
                    strip.push_back(outerNext);
                }
                else
                {
                    strip.push_back(vertex);
                    strip.push_back(miterPoint);
                    strip.push_back(vertex);
                    strip.push_back(outerNext);
                    strip.push_back(innerPoint);
                    strip.push_back(outerNext);
                }
                break;
            }
            case PJointStyle::Round:
                break;
        }
    }
    else
    {
        // Outer is on the L (−norm) side. Strip ends (outerPrev=L, innerPoint=R).
        // Render the cap as separate triangle(s) so innerPoint is never used as a
        // cap vertex (avoids spikes when innerPoint is far from vertex).
        switch (m_JointStyle)
        {
            case PJointStyle::Bevel:
            {
                AppendPolylineBevelJointTriangle(additionalTrianglePoints,
                                                  vertex, outerPrev, outerNext);
                break;
            }
            case PJointStyle::Miter:
            {
                const float denom    = joint.prevDir.x * joint.dir.y - joint.prevDir.y * joint.dir.x;
                bool        useBevel = (std::abs(denom) < 1e-6f);
                PPoint      miterPoint;

                if (!useBevel)
                {
                    const PPoint delta = outerNext - outerPrev;
                    const float  mt    = (delta.x * joint.dir.y - delta.y * joint.dir.x) / denom;
                    miterPoint = outerPrev + joint.prevDir * mt;
                    useBevel   = ((miterPoint - vertex).LengthSqr() > PMath::square(m_MiterLimit * m_PenWidth));
                }

                if (useBevel)
                {
                    AppendPolylineBevelJointTriangle(additionalTrianglePoints,
                                                      vertex, outerPrev, outerNext);
                }
                else
                {
                    additionalTrianglePoints.push_back(vertex);
                    additionalTrianglePoints.push_back(outerPrev);
                    additionalTrianglePoints.push_back(miterPoint);
                    additionalTrianglePoints.push_back(vertex);
                    additionalTrianglePoints.push_back(miterPoint);
                    additionalTrianglePoints.push_back(outerNext);
                }
                break;
            }
            case PJointStyle::Round:
            {
                break;
            }
        }
        // Bridge strip to (outerNext=L, innerPoint=R).
        strip.push_back(vertex);
        strip.push_back(innerPoint);
        strip.push_back(outerNext);
        strip.push_back(innerPoint);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PServerView::FillClippedPolylineTriangle(const PPoint& point1, float point1Arc,
                                              const PPoint& point2, float point2Arc,
                                              const PPoint& point3, float point3Arc,
                                              float arcStart, float arcEnd)
{
    std::array<PolylineClipVertex, 8> clippedPoints =
        {{
            { point1, point1Arc },
            { point2, point2Arc },
            { point3, point3Arc }
        }};
    std::array<PolylineClipVertex, 8> outputPoints;
    size_t clippedPointCount = 3;

    clippedPointCount = ClipPolylineTriangleBoundary(
        clippedPoints, clippedPointCount, outputPoints, arcStart, true);
    clippedPoints = outputPoints;
    clippedPointCount = ClipPolylineTriangleBoundary(
        clippedPoints, clippedPointCount, outputPoints, arcEnd, false);
    clippedPoints = outputPoints;

    if (clippedPointCount < 3) {
        return;
    }

    std::array<PPoint, 8> polygonPoints;
    for (size_t pointIndex = 0; pointIndex < clippedPointCount; ++pointIndex) {
        polygonPoints[pointIndex] = clippedPoints[pointIndex].Point;
    }
    FillPolygon(std::span<const PPoint>(polygonPoints.data(), clippedPointCount), m_RenderFgColor);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PServerView::FillClippedPolylinePolygon(std::span<const PPoint> points,
                                             std::span<const float> arcPositions,
                                             float arcStart,
                                             float arcEnd)
{
    if (points.size() != arcPositions.size() || points.size() < 3 || points.size() > 6) {
        return;
    }

    std::array<PolylineClipVertex, 8> clippedPoints;
    std::array<PolylineClipVertex, 8> outputPoints;
    size_t clippedPointCount = points.size();

    for (size_t pointIndex = 0; pointIndex < points.size(); ++pointIndex)
    {
        clippedPoints[pointIndex] = { points[pointIndex], arcPositions[pointIndex] };
    }

    clippedPointCount = ClipPolylineTriangleBoundary(
        clippedPoints, clippedPointCount, outputPoints, arcStart, true);
    clippedPoints = outputPoints;
    clippedPointCount = ClipPolylineTriangleBoundary(
        clippedPoints, clippedPointCount, outputPoints, arcEnd, false);
    clippedPoints = outputPoints;

    if (clippedPointCount < 3) {
        return;
    }

    std::array<PPoint, 8> polygonPoints;
    for (size_t pointIndex = 0; pointIndex < clippedPointCount; ++pointIndex) {
        polygonPoints[pointIndex] = clippedPoints[pointIndex].Point;
    }
    FillPolygon(std::span<const PPoint>(polygonPoints.data(), clippedPointCount), m_RenderFgColor);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PServerView::RenderClippedPolylineJoint(std::span<const PolylineSegData> segs,
                                             const PolylineJointData& joint,
                                             size_t jointIndex,
                                             float halfWidth,
                                             float arcStart,
                                             float arcEnd)
{
    if (joint.isCollinear) {
        return;
    }

    const PolylineSegData& previousSegment = segs[jointIndex - 1];
    const PolylineSegData& nextSegment = segs[jointIndex];
    const float vertexArc = nextSegment.cumLen;
    const auto previousArc = [&previousSegment](const PPoint& point)
        {
            const PPoint offset = point - previousSegment.srcStart;
            return previousSegment.cumLen + offset.x * previousSegment.dir.x + offset.y * previousSegment.dir.y;
        };
    const auto nextArc = [&nextSegment](const PPoint& point)
        {
            const PPoint offset = point - nextSegment.srcStart;
            return nextSegment.cumLen + offset.x * nextSegment.dir.x + offset.y * nextSegment.dir.y;
        };
    const float outerPreviousArc = previousArc(joint.outerPrev);
    const float outerNextArc = nextArc(joint.outerNext);

    FillClippedPolylineTriangle(joint.innerPoint, previousArc(joint.innerPoint),
                                joint.outerPrev, outerPreviousArc,
                                joint.vertex, vertexArc,
                                arcStart, arcEnd);
    FillClippedPolylineTriangle(joint.vertex, vertexArc,
                                joint.outerNext, outerNextArc,
                                joint.innerPoint, nextArc(joint.innerPoint),
                                arcStart, arcEnd);

    if (m_JointStyle == PJointStyle::Bevel || joint.isHairpin)
    {
        FillClippedPolylineTriangle(joint.vertex, vertexArc,
                                    joint.outerPrev, outerPreviousArc,
                                    joint.outerNext, outerNextArc,
                                    arcStart, arcEnd);
        return;
    }

    if (m_JointStyle == PJointStyle::Miter)
    {
        const float denominator = joint.prevDir.x * joint.dir.y - joint.prevDir.y * joint.dir.x;
        bool useBevel = (std::abs(denominator) < 1e-6f);
        PPoint miterPoint;

        if (!useBevel)
        {
            const PPoint delta = joint.outerNext - joint.outerPrev;
            const float multiplier = (delta.x * joint.dir.y - delta.y * joint.dir.x) / denominator;
            miterPoint = joint.outerPrev + joint.prevDir * multiplier;
            useBevel = ((miterPoint - joint.vertex).LengthSqr() > PMath::square(m_MiterLimit * GetRasterPenWidth()));
        }

        if (useBevel)
        {
            FillClippedPolylineTriangle(joint.vertex, vertexArc,
                                        joint.outerPrev, outerPreviousArc,
                                        joint.outerNext, outerNextArc,
                                        arcStart, arcEnd);
        }
        else
        {
            const float miterArc = (outerPreviousArc + outerNextArc) * 0.5f;
            FillClippedPolylineTriangle(joint.vertex, vertexArc,
                                        joint.outerPrev, outerPreviousArc,
                                        miterPoint, miterArc,
                                        arcStart, arcEnd);
            FillClippedPolylineTriangle(joint.vertex, vertexArc,
                                        miterPoint, miterArc,
                                        joint.outerNext, outerNextArc,
                                        arcStart, arcEnd);
        }
        return;
    }

    static constexpr int ARC_STEPS = 8;
    const float startAngle = std::atan2f(joint.outerPrev.y - joint.vertex.y, joint.outerPrev.x - joint.vertex.x);
    const float endAngle = std::atan2f(joint.outerNext.y - joint.vertex.y, joint.outerNext.x - joint.vertex.x);
    float angleSpan = endAngle - startAngle;

    if (joint.crossZ > 0.0f)
    {
        if (angleSpan < 0.0f) {
            angleSpan += 2.0f * float(M_PI);
        }
    }
    else if (angleSpan > 0.0f)
    {
        angleSpan -= 2.0f * float(M_PI);
    }

    PPoint previousPoint = joint.outerPrev;
    float previousPointArc = outerPreviousArc;
    for (int step = 1; step <= ARC_STEPS; ++step)
    {
        const PPoint nextPoint = (step == ARC_STEPS)
            ? joint.outerNext
            : joint.vertex + PPoint(std::cosf(startAngle + angleSpan * float(step) / float(ARC_STEPS)),
                                    std::sinf(startAngle + angleSpan * float(step) / float(ARC_STEPS))) * halfWidth;
        const float nextPointArc = (step == ARC_STEPS)
            ? outerNextArc
            : outerPreviousArc + (outerNextArc - outerPreviousArc) * float(step) / float(ARC_STEPS);
        FillClippedPolylineTriangle(joint.vertex, vertexArc,
                                    previousPoint, previousPointArc,
                                    nextPoint, nextPointArc,
                                    arcStart, arcEnd);
        previousPoint = nextPoint;
        previousPointArc = nextPointArc;
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PServerView::RenderClippedPolylineCap(const PPoint& endpoint,
                                           const PPoint& lineDirection,
                                           float halfWidth,
                                           bool isStart,
                                           float endpointArc,
                                           float arcStart,
                                           float arcEnd)
{
    if (m_CapStyle == PCapStyle::Flat) {
        return;
    }

    const PPoint normal(-lineDirection.y, lineDirection.x);
    const auto pointArc = [&endpoint, &lineDirection, endpointArc](const PPoint& point)
        {
            const PPoint offset = point - endpoint;
            return endpointArc + offset.x * lineDirection.x + offset.y * lineDirection.y;
        };
    const PPoint endLeft = endpoint - normal * halfWidth;
    const PPoint endRight = endpoint + normal * halfWidth;

    if (m_CapStyle == PCapStyle::Square)
    {
        const PPoint extension = endpoint + lineDirection * (isStart ? -halfWidth : halfWidth);
        const PPoint extensionLeft = extension - normal * halfWidth;
        const PPoint extensionRight = extension + normal * halfWidth;
        const std::array<PPoint, 4> capPoints = {
            endLeft, endRight, extensionRight, extensionLeft
        };
        const std::array<float, 4> capArcs = {
            pointArc(endLeft), pointArc(endRight),
            pointArc(extensionRight), pointArc(extensionLeft)
        };
        FillClippedPolylinePolygon(capPoints, capArcs, arcStart, arcEnd);
        return;
    }

    static constexpr int ARC_STEPS = 8;
    const float startAngle = isStart
        ? std::atan2f(-normal.y, -normal.x)
        : std::atan2f(normal.y, normal.x);
    PPoint previousPoint = isStart ? endLeft : endRight;
    float previousPointArc = pointArc(previousPoint);
    for (int step = 1; step <= ARC_STEPS; ++step)
    {
        const PPoint nextPoint = (step == ARC_STEPS)
            ? (isStart ? endRight : endLeft)
            : endpoint + PPoint(std::cosf(startAngle - float(step) * float(M_PI) / float(ARC_STEPS)),
                                std::sinf(startAngle - float(step) * float(M_PI) / float(ARC_STEPS))) * halfWidth;
        const float nextPointArc = pointArc(nextPoint);
        FillClippedPolylineTriangle(endpoint, endpointArc,
                                    previousPoint, previousPointArc,
                                    nextPoint, nextPointArc,
                                    arcStart, arcEnd);
        previousPoint = nextPoint;
        previousPointArc = nextPointArc;
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PServerView::RenderClippedPolylineElement(std::span<const PolylineSegData> segs,
                                               std::span<const PolylineJointData> joints,
                                               float halfWidth,
                                               float arcStart,
                                               float arcEnd,
                                               float totalLength,
                                               bool addCaps)
{
    for (const PolylineSegData& segment : segs)
    {
        const auto pointArc = [&segment](const PPoint& point)
            {
                const PPoint offset = point - segment.srcStart;
                return segment.cumLen + offset.x * segment.dir.x + offset.y * segment.dir.y;
            };
        const std::array<PPoint, 4> segmentPoints = {
            segment.startL, segment.startR, segment.endR, segment.endL
        };
        const std::array<float, 4> segmentArcs = {
            pointArc(segment.startL), pointArc(segment.startR),
            pointArc(segment.endR), pointArc(segment.endL)
        };
        FillClippedPolylinePolygon(segmentPoints, segmentArcs, arcStart, arcEnd);
    }

    for (size_t jointIndex = 1; jointIndex < joints.size(); ++jointIndex) {
        RenderClippedPolylineJoint(segs, joints[jointIndex], jointIndex,
                                   halfWidth, arcStart, arcEnd);
    }

    if (addCaps)
    {
        const PolylineSegData& firstSegment = segs.front();
        RenderClippedPolylineCap(firstSegment.srcStart, firstSegment.dir,
                                 halfWidth, true, 0.0f, arcStart, arcEnd);

        const PolylineSegData& finalSegment = segs.back();
        const PPoint finalPoint = finalSegment.srcStart + finalSegment.dir * finalSegment.segLen;
        RenderClippedPolylineCap(finalPoint, finalSegment.dir,
                                 halfWidth, false, totalLength, arcStart, arcEnd);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PServerView::BuildPolylineElement(const std::vector<PolylineSegData>&   segs,
                                       const std::vector<PolylineJointData>& joints,
                                       float halfWidth,
                                       size_t firstSeg, float firstT,
                                       size_t lastSeg,  float lastT,
                                       bool addStartCap, bool addEndCap,
                                       std::vector<PPoint>& strip)
{
    strip.clear();
    std::vector<PPoint> additionalTrianglePoints;

    if (firstSeg > lastSeg) {
        return;
    }
    if (firstSeg == lastSeg && firstT >= lastT - 1e-6f) {
        return;
    }

    const PolylineSegData& startSeg = segs[firstSeg];
    const PolylineSegData& endSeg   = segs[lastSeg];

    // When the element starts exactly at a joint vertex (and the joint is not collinear),
    // this element owns that joint's geometry. The strip begins from the previous segment's
    // end corners (slanted toward the joint) so that EmitJointToStrip receives the correct
    // entry geometry, and the adjacent element ending at this joint tiles perfectly.
    const bool startsAtJoint = (firstT < 1e-6f)
                            && (firstSeg > 0)
                            && !joints[firstSeg].isCollinear;

    PPoint startPt = startSeg.srcStart + startSeg.dir * (firstT * startSeg.segLen);

    if (startsAtJoint)
    {
        const PolylineJointData& joint   = joints[firstSeg];
        const PolylineSegData&   prevSeg = segs[firstSeg - 1];

        // Start from the previous segment's end corners so that EmitJointToStrip
        // receives the correct entry geometry for this joint.
        strip.push_back(prevSeg.endL);
        strip.push_back(prevSeg.endR);

        if (joint.isHairpin)
        {
            switch (m_JointStyle)
            {
                case PJointStyle::Bevel:
                case PJointStyle::Miter:
                    AppendPolylineBevelJointTriangle(additionalTrianglePoints,
                                                      joint.vertex, joint.outerPrev, joint.outerNext);
                    break;
                case PJointStyle::Round:
                    AppendPolylineRoundJointTriangles(additionalTrianglePoints,
                                                       joint.vertex, joint.vertex,
                                                       joint.outerPrev, joint.outerNext,
                                                       joint.crossZ, halfWidth);
                    break;
            }
            strip.push_back(strip.back());
            strip.push_back(segs[firstSeg].startL);
            strip.push_back(segs[firstSeg].startR);
        }
        else
        {
            EmitJointToStrip(strip, additionalTrianglePoints, joint, halfWidth);
        }
    }
    else
    {
        const PPoint startL = startPt - startSeg.norm * halfWidth;
        const PPoint startR = startPt + startSeg.norm * halfWidth;

        if (addStartCap && m_CapStyle == PCapStyle::Square)
        {
            const PPoint ext = startPt - startSeg.dir * halfWidth;
            strip.push_back(ext - startSeg.norm * halfWidth);
            strip.push_back(ext + startSeg.norm * halfWidth);
        }

        strip.push_back(startL);
        strip.push_back(startR);
    }

    for (size_t i = firstSeg; i <= lastSeg; ++i)
    {
        const float endT_i = (i == lastSeg) ? lastT : 1.0f;

        if (i > firstSeg)
        {
            const PolylineJointData& joint = joints[i];
            if (joint.isHairpin)
            {
                // Hairpin: render outer cap separately, then bridge to next segment
                // using degenerate triangles.
                switch (m_JointStyle)
                {
                    case PJointStyle::Bevel:
                    case PJointStyle::Miter:
                        AppendPolylineBevelJointTriangle(additionalTrianglePoints,
                                                          joint.vertex, joint.outerPrev, joint.outerNext);
                        break;
                    case PJointStyle::Round:
                        AppendPolylineRoundJointTriangles(additionalTrianglePoints,
                                                           joint.vertex, joint.vertex,
                                                           joint.outerPrev, joint.outerNext,
                                                           joint.crossZ, halfWidth);
                        break;
                }
                // Degenerate bridge: repeat last point then add next segment's start corners.
                strip.push_back(strip.back());
                strip.push_back(segs[i].startL);
                strip.push_back(segs[i].startR);
            }
            else if (!joint.isCollinear)
            {
                EmitJointToStrip(strip, additionalTrianglePoints, joint, halfWidth);
            }
            // Collinear: prev endL/endR == this seg's startL/startR, just continue.
        }

        PPoint endL;
        PPoint endR;
        if (endT_i >= 1.0f - 1e-6f)
        {
            endL = segs[i].endL;
            endR = segs[i].endR;
        }
        else
        {
            const PPoint endPt = segs[i].srcStart + segs[i].dir * (endT_i * segs[i].segLen);
            endL = endPt - segs[i].norm * halfWidth;
            endR = endPt + segs[i].norm * halfWidth;
        }
        strip.push_back(endL);
        strip.push_back(endR);
    }

    if (addEndCap && m_CapStyle == PCapStyle::Square)
    {
        const PPoint endPt = endSeg.srcStart + endSeg.dir * (lastT * endSeg.segLen);
        const PPoint ext   = endPt + endSeg.dir * halfWidth;
        strip.push_back(ext - endSeg.norm * halfWidth);
        strip.push_back(ext + endSeg.norm * halfWidth);
    }

    if (addStartCap && m_CapStyle == PCapStyle::Round) {
        AppendPolylineCapTriangles(additionalTrianglePoints,
                                    startPt, startSeg.dir, halfWidth, true);
    }
    if (addEndCap && m_CapStyle == PCapStyle::Round)
    {
        const PPoint endPt = endSeg.srcStart + endSeg.dir * (lastT * endSeg.segLen);
        AppendPolylineCapTriangles(additionalTrianglePoints,
                                    endPt, endSeg.dir, halfWidth, false);
    }

    for (size_t pointIndex = 0;
         pointIndex + 2 < additionalTrianglePoints.size();
         pointIndex += 3)
    {
        AppendDisconnectedTriangleToStrip(strip,
                                          additionalTrianglePoints[pointIndex],
                                          additionalTrianglePoints[pointIndex + 1],
                                          additionalTrianglePoints[pointIndex + 2]);
    }

    FillTriangleStrip(strip);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PServerView::AppendDisconnectedTriangleToStrip(std::vector<PPoint>& strip,
                                                    const PPoint& point1,
                                                    const PPoint& point2,
                                                    const PPoint& point3)
{
    if (strip.empty())
    {
        strip.push_back(point1);
        strip.push_back(point2);
        strip.push_back(point3);
        return;
    }

    strip.push_back(strip.back());
    strip.push_back(point1);
    strip.push_back(point1);
    strip.push_back(point2);
    strip.push_back(point3);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PServerView::AppendPolylineCapTriangles(std::vector<PPoint>& trianglePoints,
                                             const PPoint& endpoint,
                                             const PPoint& lineDir,
                                             float halfWidth,
                                             bool isStart)
{
    const PPoint norm(-lineDir.y, lineDir.x);

    if (m_CapStyle == PCapStyle::Square)
    {
        const PPoint ext  = endpoint + lineDir * (isStart ? -halfWidth : halfWidth);
        const PPoint endL = endpoint - norm * halfWidth;
        const PPoint endR = endpoint + norm * halfWidth;
        const PPoint extL = ext - norm * halfWidth;
        const PPoint extR = ext + norm * halfWidth;
        trianglePoints.push_back(endL);
        trianglePoints.push_back(endR);
        trianglePoints.push_back(extL);
        trianglePoints.push_back(endR);
        trianglePoints.push_back(extR);
        trianglePoints.push_back(extL);
    }
    else // Round
    {
        // Half-circle fan. For start cap sweep CW from -norm through -lineDir to +norm.
        // For end cap sweep CW from +norm through +lineDir to -norm.
        const float startA = isStart
            ? std::atan2f(-norm.y, -norm.x)
            : std::atan2f(norm.y, norm.x);

        // Use exact corner points for the first and last arc vertices to avoid
        // sub-pixel seam gaps caused by atan2→cos/sin floating-point round-trip.
        const PPoint firstArc = isStart ? (endpoint - norm * halfWidth) : (endpoint + norm * halfWidth);
        const PPoint lastArc  = isStart ? (endpoint + norm * halfWidth) : (endpoint - norm * halfWidth);
        static constexpr int ARC_STEPS = 8;
        PPoint previousPoint = firstArc;
        for (int step = 1; step < ARC_STEPS; ++step)
        {
            const float angle = startA - float(step) * float(M_PI) / float(ARC_STEPS);
            const PPoint nextPoint = endpoint + PPoint(std::cosf(angle), std::sinf(angle)) * halfWidth;
            trianglePoints.push_back(endpoint);
            trianglePoints.push_back(previousPoint);
            trianglePoints.push_back(nextPoint);
            previousPoint = nextPoint;
        }
        trianglePoints.push_back(endpoint);
        trianglePoints.push_back(previousPoint);
        trianglePoints.push_back(lastArc);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PServerView::AppendPolylineBevelJointTriangle(std::vector<PPoint>& trianglePoints,
                                                   const PPoint& vertex,
                                                   const PPoint& outerPrev,
                                                   const PPoint& outerNext)
{
    trianglePoints.push_back(vertex);
    trianglePoints.push_back(outerPrev);
    trianglePoints.push_back(outerNext);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PServerView::RenderPolylineMiterJoint(const PPoint& vertex,
                                           const PPoint& outerPrev,
                                           const PPoint& outerNext,
                                           const PPoint& dirPrev,
                                           const PPoint& dirNext)
{
    const float denom = dirPrev.x * dirNext.y - dirPrev.y * dirNext.x;
    if (std::abs(denom) < 1e-6f)
    {
        FillTriangle(vertex, outerPrev, outerNext);
        return;
    }

    const PPoint delta = outerNext - outerPrev;
    const float  t     = (delta.x * dirNext.y - delta.y * dirNext.x) / denom;
    const PPoint miterPoint = outerPrev + dirPrev * t;

    if ((miterPoint - vertex).LengthSqr() > PMath::square(m_MiterLimit * m_PenWidth))
    {
        FillTriangle(vertex, outerPrev, outerNext);
        return;
    }

    FillTriangle(vertex, outerPrev, miterPoint);
    FillTriangle(vertex, miterPoint, outerNext);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PServerView::AppendPolylineRoundJointTriangles(std::vector<PPoint>& trianglePoints,
                                                    const PPoint& vertex,
                                                    const PPoint& innerPoint,
                                                    const PPoint& outerPrev,
                                                    const PPoint& outerNext,
                                                    float crossZ,
                                                    float halfWidth)
{
    float startA = std::atan2f(outerPrev.y - vertex.y, outerPrev.x - vertex.x);
    const float endA = std::atan2f(outerNext.y - vertex.y, outerNext.x - vertex.x);
    float spanA = endA - startA;

    if (crossZ > 0.0f) {
        if (spanA < 0.0f) { spanA += 2.0f * float(M_PI); }
    } else {
        if (spanA > 0.0f) { spanA -= 2.0f * float(M_PI); }
    }

    // Use exact corner points for the first and last arc vertices to avoid
    // sub-pixel seam gaps caused by atan2→cos/sin floating-point round-trip.
    static constexpr int ARC_STEPS = 8;
    PPoint previousPoint = outerPrev;
    for (int step = 1; step < ARC_STEPS; ++step)
    {
        const float angle = startA + spanA * float(step) / float(ARC_STEPS);
        const PPoint nextPoint = vertex + PPoint(std::cosf(angle), std::sinf(angle)) * halfWidth;
        trianglePoints.push_back(innerPoint);
        trianglePoints.push_back(previousPoint);
        trianglePoints.push_back(nextPoint);
        previousPoint = nextPoint;
    }
    trianglePoints.push_back(innerPoint);
    trianglePoints.push_back(previousPoint);
    trianglePoints.push_back(outerNext);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PServerView::DrawString(const PServerBrush& backgroundBrush, const PString& string, float width, bool allowPartialCharacter)
{
    if (m_Font == nullptr) {
        PERROR_THROW_CODE(PErrorCode::INVAL);
    }
    const Ptr<const PRegion> region = GetRegion();
    if (region != nullptr)
    {
        const PIPoint screenPosition(m_ScreenPos);
        const PIPoint baseline = PIPoint(m_PenPosition + m_ScrollOffset) + screenPosition;
        m_TextClipRects.clear();
        m_TextClipRects.reserve(region->m_Rects.size());
        for (const PIRect& clip : region->m_Rects) {
            m_TextClipRects.push_back(clip + screenPosition);
        }
        const PServerBrushState& background = GetDrawingBrushState(backgroundBrush);
        m_Bitmap->m_Driver->SetBrush(background.Layers);
        const PFontTextMetrics metrics = m_Bitmap->m_Driver->DrawString(
            m_Bitmap,
            baseline,
            std::string_view(string.data(), string.size()),
            *m_Font,
            m_TextClipRects,
            background.Color,
            m_RenderFgColor,
            m_DrawingMode,
            width,
            allowPartialCharacter);
        m_PenPosition += metrics.Advance;
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PServerView::CopyRect(const PRect& srcRect, const PPoint& dstPos)
{
    if ( m_VisibleReg == nullptr ) {
        return;
    }

    PIRect  intSrcRect(srcRect);
    const PIPoint delta   = PIPoint(dstPos) - intSrcRect.TopLeft();

    if (delta.x == 0 && delta.y == 0) {
        return;
    }

    intSrcRect += PIPoint(m_ScrollOffset);
    const PIRect  dstRect = intSrcRect + delta;

    std::vector<PIRect> bltList;
    PRegion             damage(*m_VisibleReg, intSrcRect, false);

    for (const PIRect& srcClip : m_VisibleReg->m_Rects)
    {
        // Clip to source rectangle
        PIRect sRect(intSrcRect & srcClip);

        if (!sRect.IsValid()) {
            continue;
        }
        // Transform into destination space
        sRect += delta;

        for(const PIRect& dstClip : m_VisibleReg->m_Rects)
        {
            const PIRect dRect = sRect & dstClip;

            if (!dRect.IsValid()) {
                continue;
            }
            damage.Exclude(dRect);
            bltList.push_back(dRect);
        }
    }

    
    if (bltList.empty())
    {
        Invalidate(dstRect);
        RequestPaintIfNeeded();
        return;
    }

    std::vector<PIRect*> clipList;
    clipList.reserve(bltList.size());
    
    for (PIRect& clip : bltList) {
        clipList.push_back(&clip);
    }
    std::sort(clipList.begin(), clipList.end(), BlitSortCompare(delta));
    m_Bitmap->m_Driver->ClearBrush();

    const PIPoint screenPos(m_ScreenPos);
    for (PIRect* clip : clipList)
    {
        *clip += screenPos; // Convert into screen space
        m_Bitmap->m_Driver->CopyRect(m_Bitmap, m_Bitmap, PColor(), m_RenderFgColor, *clip - delta, clip->TopLeft(), m_DrawingMode);
    }
    if (m_DamageReg != nullptr)
    {
        const PRegion region(*m_DamageReg, intSrcRect, false);
        for (const PIRect& dmgClip : region.m_Rects)
        {
            m_DamageReg->Include((dmgClip + delta)  & dstRect);
            if (m_ActiveDamageReg != nullptr) {
                m_ActiveDamageReg->Exclude((dmgClip + delta)  & dstRect);
            }
        }
    }
    if (m_ActiveDamageReg != nullptr)
    {
        const PRegion region(*m_ActiveDamageReg, intSrcRect, false);
        if (!region.IsEmpty())
        {
            if ( m_DamageReg == nullptr ) {
                m_DamageReg = ptr_new<PRegion>();
            }
            for (const PIRect& dmgClip : region.m_Rects)
            {
                m_ActiveDamageReg->Exclude((dmgClip + delta) & dstRect);
                m_DamageReg->Include((dmgClip + delta) & dstRect);
            }
        }
    }
    for (const PIRect& dstClip : damage.m_Rects) {
        Invalidate(dstClip);
    }
    if ( m_DamageReg != nullptr ) {
        m_DamageReg->Optimize();
    }
    if (m_ActiveDamageReg != nullptr) {
        m_ActiveDamageReg->Optimize();
    }
    RequestPaintIfNeeded();
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PServerView::DrawBitmap(Ptr<PSrvBitmap> bitmap, const PRect& srcRect, const PPoint& dstPos)
{
    if (bitmap == nullptr || m_VisibleReg == nullptr) {
        return;
    }
    Ptr<const PRegion> region = GetRegion();

    if (region == nullptr) {
        return;
    }

    const PServerBrushState& background = GetDrawingBrushState();
    m_Bitmap->m_Driver->SetBrush(background.Layers);
    const PIPoint screenPos(m_ScreenPos);

    const PIRect  intSrcRect(srcRect);
    PIPoint intDstPos(dstPos + m_ScrollOffset);

    const PIRect clippedSrcRect = intSrcRect & PIRect(PIPoint(0, 0), bitmap->m_Size);
    intDstPos += clippedSrcRect.TopLeft() - intSrcRect.TopLeft();

    const PIRect  dstRect = clippedSrcRect.Bounds() + intDstPos;
    const PIPoint srcPos(clippedSrcRect.TopLeft());

    for (const PIRect& clipRect : region->m_Rects)
    {
        const PIRect rect = dstRect & clipRect;

        if (rect.IsValid())
        {
            const PIPoint cDst = rect.TopLeft() + screenPos;
            const PIRect  cSrc = rect - intDstPos + srcPos;

            if (m_HasColorTransform)
            {
                m_Bitmap->m_Driver->CopyRect(
                    m_Bitmap,
                    ptr_raw_pointer_cast(bitmap),
                    background.Color,
                    m_FgColor,
                    cSrc,
                    cDst,
                    m_DrawingMode,
                    m_ColorTransforms->Foreground);
            }
            else
            {
                m_Bitmap->m_Driver->CopyRect(m_Bitmap, ptr_raw_pointer_cast(bitmap), background.Color, m_FgColor, cSrc, cDst, m_DrawingMode);
            }
        }
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PServerView::DrawScaledBitmap(Ptr<PSrvBitmap> bitmap, const PRect& srcRect, const PRect& inDstRect)
{
    if (bitmap == nullptr || m_VisibleReg == nullptr) {
        return;
    }
    Ptr<const PRegion> region = GetRegion();

    if (region == nullptr) {
        return;
    }
    const PServerBrushState& background = GetDrawingBrushState();
    m_Bitmap->m_Driver->SetBrush(background.Layers);
    const PIPoint screenPos(m_ScreenPos);
    const PIRect snappedSrcRect(srcRect.GetFloored());
    const PIRect snappedDstRect((inDstRect + m_ScrollOffset).GetFloored());
    const PIRect clippedSrcRect = snappedSrcRect & PIRect(PIPoint(0, 0), bitmap->m_Size);

    if (!clippedSrcRect.IsValid() || !snappedDstRect.IsValid()) {
        return;
    }

    // Keep the original transform. Clip integer destination samples whose source lies outside the bitmap.
    // Only partially clipped axes use this division; a one-pixel axis is either wholly inside or wholly outside.
    const bool brushSampling = !background.IsSolid();
    auto mapSourceBoundary = [brushSampling](int32_t offset, int32_t sourceSize, int32_t destinationSize)
    {
        if (brushSampling) {
            return PBrushUtils::MapBitmapSourceBoundary(offset, sourceSize, destinationSize);
        }
        return int32_t(std::ceil(double(offset) * destinationSize / (sourceSize - 1)));
    };
    PIRect clippedDstRect = snappedDstRect;
    if (clippedSrcRect.left != snappedSrcRect.left)
    {
        clippedDstRect.left = snappedDstRect.left + mapSourceBoundary(
            clippedSrcRect.left - snappedSrcRect.left,
            snappedSrcRect.Width(),
            snappedDstRect.Width());
    }
    if (clippedSrcRect.top != snappedSrcRect.top)
    {
        clippedDstRect.top = snappedDstRect.top + mapSourceBoundary(
            clippedSrcRect.top - snappedSrcRect.top,
            snappedSrcRect.Height(),
            snappedDstRect.Height());
    }
    if (clippedSrcRect.right != snappedSrcRect.right)
    {
        clippedDstRect.right = snappedDstRect.left + mapSourceBoundary(
            clippedSrcRect.right - snappedSrcRect.left,
            snappedSrcRect.Width(),
            snappedDstRect.Width());
    }
    if (clippedSrcRect.bottom != snappedSrcRect.bottom)
    {
        clippedDstRect.bottom = snappedDstRect.top + mapSourceBoundary(
            clippedSrcRect.bottom - snappedSrcRect.top,
            snappedSrcRect.Height(),
            snappedDstRect.Height());
    }
    clippedDstRect &= PIRect(PIPoint(0, 0), m_Bitmap->m_Size) - screenPos;

    const float scaleX = float(snappedSrcRect.Width() - 1) / float(snappedDstRect.Width());
    const float scaleY = float(snappedSrcRect.Height() - 1) / float(snappedDstRect.Height());

    for (const PIRect& clipRect : region->m_Rects)
    {
        const PIRect rectDst = clippedDstRect & clipRect;

        if (rectDst.IsValid())
        {
            const PRect rectSrc(
                float(snappedSrcRect.left) + float(rectDst.left - snappedDstRect.left) * scaleX,
                float(snappedSrcRect.top) + float(rectDst.top - snappedDstRect.top) * scaleY,
                float(snappedSrcRect.left) + float(rectDst.right - snappedDstRect.left) * scaleX,
                float(snappedSrcRect.top) + float(rectDst.bottom - snappedDstRect.top) * scaleY);

            if (m_HasColorTransform)
            {
                m_Bitmap->m_Driver->ScaleRect(
                    m_Bitmap,
                    ptr_raw_pointer_cast(bitmap),
                    background.Color,
                    m_FgColor,
                    snappedSrcRect,
                    snappedDstRect + screenPos,
                    rectSrc,
                    rectDst + screenPos,
                    m_DrawingMode,
                    m_ColorTransforms->Foreground);
            }
            else
            {
                m_Bitmap->m_Driver->ScaleRect(
                    m_Bitmap,
                    ptr_raw_pointer_cast(bitmap),
                    background.Color,
                    m_FgColor,
                    snappedSrcRect,
                    snappedDstRect + screenPos,
                    rectSrc,
                    rectDst + screenPos,
                    m_DrawingMode);
            }
        }
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PServerView::DebugDraw(PColor color, uint32_t drawFlags)
{
    const PIPoint screenPos(m_ScreenPos);
    
    if (drawFlags & PViewDebugDrawFlags::ViewFrame)
    {
        DebugDrawRect(GetNormalizedIBounds() + screenPos, color);
    }
    if (drawFlags & PViewDebugDrawFlags::DrawRegion)
    {
        if (m_VisibleReg != nullptr)
        {
            for (const PIRect& clip : m_VisibleReg->m_Rects)
            {
                DebugDrawRect(clip + screenPos, color);
            }
        }
    }        
    if (drawFlags & PViewDebugDrawFlags::FullRegion)
    {
        if (m_FullReg != nullptr)
        {
            for (const PIRect& clip : m_FullReg->m_Rects)
            {
                DebugDrawRect(clip + screenPos, color);
            }
        }
    }
    if (drawFlags & PViewDebugDrawFlags::DamageRegion)
    {
        const Ptr<PRegion> region = GetRegion();
        if (region != nullptr)
        {
            for (const PIRect& clip : region->m_Rects)
            {
                DebugDrawRect(clip + screenPos, color);
            }
        }
    }        
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PServerView::ScrollBy(const PPoint& offset)
{
    const Ptr<PServerView> parent = m_Parent.Lock();
    if ( parent == nullptr ) {
        return;
    }
    const PIPoint screenPos(m_ScreenPos);

    CaptureBackgrounds(BackgroundCaptureMode::Scroll);
    m_IsScrolling = true;
    PScopeExit finishScroll([this]
    {
        m_IsScrolling = false;
        ClearBackgroundSnapshots();
    });
    const PIPoint oldOffset(m_ScrollOffset);
    m_ScrollOffset += offset;
    AdvanceBackgroundGeneration();
    const PIPoint newOffset(m_ScrollOffset);
    
    if (newOffset == oldOffset) {
        return;
    }
    UpdateScreenPos(parent->m_ScreenPos + parent->m_ScrollOffset);

    if (IsOnScreen()) {
        m_RenderTarget.GetServer().InvalidatePointerRoutes();
    }
    const PIPoint intOffset(newOffset - oldOffset);

    if (m_DamageReg != nullptr) {
        for (PIRect& dstClip : m_DamageReg->m_Rects) {
            dstClip += intOffset;
        }
    }
    if (m_ActiveDamageReg != nullptr) {
        for (PIRect& dstClip : m_ActiveDamageReg->m_Rects) {
            dstClip += intOffset;
        }
    }
    
    if ( m_HideCount > 0 ) {
        return;
    }

    SetDirtyRegFlags();

    if (!UpdateRegions(false) || m_FullReg == nullptr) {
        return;
    }

    const PIRect        bounds(GetNormalizedBounds());
    std::vector<PIRect> bltList;
    PRegion       damage(*m_VisibleReg);

    for (const PIRect& srcClip : m_FullReg->m_Rects)
    {
        // Clip to source rectangle
        PIRect sRect = bounds & srcClip;

        // Transform into destination space
        if (!sRect.IsValid()) {
            continue;
        }
        sRect += intOffset;

        for(const PIRect& dstClip : m_FullReg->m_Rects)
        {
            const PIRect dRect = sRect & dstClip;
            if (dRect.IsValid())
            {
                damage.Exclude(dRect);
                bltList.push_back(dRect);
            }                
        }
    }
  
    if (m_HasBackgroundBrushes)
    {
        PRegion reusable;
        for (const PIRect& clip : bltList) {
            reusable.Include(clip + screenPos);
        }
        ExcludeChangedBackgrounds(reusable, intOffset);
        bltList.clear();
        for (const PIRect& clip : reusable.m_Rects) {
            bltList.push_back(clip - screenPos);
        }
    }
    if (bltList.empty())
    {
        Invalidate(bounds);
        RequestPaintIfNeeded();
        return;
    }

    std::vector<PIRect*> clipList;
    clipList.reserve(bltList.size());

    for (PIRect& clip : bltList) {
        clipList.push_back(&clip);
    }
    std::sort(clipList.begin(), clipList.end(), BlitSortCompare(intOffset));
    m_Bitmap->m_Driver->ClearBrush();

    for (size_t i = 0 ; i < clipList.size() ; ++i)
    {
        PIRect* const clip = clipList[i];

        *clip += screenPos; // Convert into screen space

        m_Bitmap->m_Driver->CopyRect(m_Bitmap, m_Bitmap, PColor(), m_RenderFgColor, *clip - intOffset, clip->TopLeft(), PDrawingMode::Copy);
    }

    for (const PIRect& dstClip : damage.m_Rects) {
        Invalidate(dstClip);
    }
    FlushPendingDamage();
}

///////////////////////////////////////////////////////////////////////////////
/// The application server serializes hierarchy changes, so the parent
/// pointers remain valid throughout this traversal.
///////////////////////////////////////////////////////////////////////////////

bool PServerView::IsConnectedToRenderTarget() const
{
    const Ptr<PServerView>& root = m_RenderTarget.GetRootView();

    for (const PServerView* view = this; view != nullptr; view = ptr_raw_pointer_cast(view->m_Parent))
    {
        if (view == root) {
            return true;
        }
    }
    return false;
}

///////////////////////////////////////////////////////////////////////////////
/// Attaching or clearing a subtree can leave clean descendants under a
/// dirty ancestor. Only the guarantee covering all descendants is lost.
///
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PServerView::ClearAncestorSubtreeFlags(Ptr<PServerView> ancestor)
{
    while (ancestor != nullptr && ancestor->m_SubtreeRegsDirty)
    {
        ancestor->m_SubtreeRegsDirty = false;
        ancestor = ancestor->GetParent();
    }
}

///////////////////////////////////////////////////////////////////////////////
/// An already marked ancestor also covers the rest of the path to the root.
///
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PServerView::MarkAncestorSubtreesWithPixels(Ptr<PServerView> ancestor)
{
    while (ancestor != nullptr && !ancestor->m_SubtreeMayHavePixels)
    {
        ancestor->m_SubtreeMayHavePixels = true;
        ancestor = ancestor->GetParent();
    }
}

///////////////////////////////////////////////////////////////////////////////
/// Retain the storage when a transform returns to identity. Renderers can
/// temporarily change and restore transforms several times during a paint.
///////////////////////////////////////////////////////////////////////////////

bool PServerView::UpdateColorTransform(PColorTransform ColorTransforms::* member, const PColorTransform& transform)
{
    if (m_ColorTransforms == nullptr)
    {
        if (transform.IsIdentity()) {
            return false;
        }
        m_ColorTransforms = std::make_unique<ColorTransforms>();
    }
    else if ((*m_ColorTransforms).*member == transform)
    {
        return false;
    }
    (*m_ColorTransforms).*member = transform;

    return true;
}

///////////////////////////////////////////////////////////////////////////////
/// Clear cache stamps before reusing a geometry generation. Keep movement
/// snapshots so pending copies can still compare their original mappings.
///
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PServerView::AdvanceBackgroundGeneration()
{
    if (++s_BackgroundGeneration == 0)
    {
        m_RenderTarget.GetServer().InvalidateAllBrushCaches();
        s_BackgroundGeneration = 1;
    }
}

///////////////////////////////////////////////////////////////////////////////
/// Descendant sources remain at their old positions until their own moves run.
///
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PServerView::ExcludeFromPreviousRegions(const PRegion& region, const PIPoint& offset)
{
    const PIRect previousBounds(PIPoint(0), GetIFrame().Size() - m_DeltaSize);
    if (!previousBounds.DoIntersect(region.GetBounds() + offset)) {
        return;
    }
    if (m_PrevFullReg != nullptr)
    {
        if (m_Flags.Has(PViewFlag::Transparent))
        {
            const Ptr<PServerView>   opaqueParent    = GetOpacParent(ptr_tmp_cast(this));
            const PIPoint           screenOffset    = PIPoint(m_ScreenPos) - PIPoint(opaqueParent->m_ScreenPos);
            for (const PIRect& previous : m_PrevVisibleReg->m_Rects)
            {
                for (const PIRect& excluded : region.m_Rects)
                {
                    const PIRect lost = previous & (excluded + offset);
                    if (!lost.IsValid()) {
                        continue;
                    }
                    for (const PIRect& visible : m_VisibleReg->m_Rects)
                    {
                        const PIRect damage = lost & visible;
                        if (damage.IsValid()) {
                            opaqueParent->InvalidateVisibleSubtree(damage + screenOffset);
                        }
                    }
                }
            }
        }
        m_PrevFullReg->Exclude(region, offset);

        // The previous regions can share storage even when the current regions differ.
        if (m_PrevVisibleReg != m_PrevFullReg) {
            m_PrevVisibleReg->Exclude(region, offset);
        }
    }
    const PIPoint scrollOffset(m_ScrollOffset);
    for (const Ptr<PServerView>& child : m_ChildrenList) {
        child->ExcludeFromPreviousRegions(region, offset - scrollOffset - child->GetITopLeft() + child->m_DeltaMove);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PServerView::InvalidateExposedAreas()
{
    if (m_VisibleReg->IsEmpty()) {
        return;
    }
    Ptr<PRegion> difference;

    if (m_PrevVisibleReg != nullptr && !m_PrevVisibleReg->IsEmpty())
    {
        difference = ptr_new<PRegion>(*m_VisibleReg);
        difference->Exclude(*m_PrevVisibleReg);

        if (difference->IsEmpty()) {
            return;
        }
    }
    if (m_DamageReg == nullptr)
    {
        // Scrolling and pixel copies can modify pending damage independently of visibility.
        m_DamageReg = (difference != nullptr) ? std::move(difference) : ptr_new<PRegion>(*m_VisibleReg);
    }
    else
    {
        const PRegion& exposed = (difference != nullptr) ? *difference : *m_VisibleReg;

        for (const PIRect& clip : exposed.m_Rects) {
            m_DamageReg->Include(clip);
        }
    }
}

///////////////////////////////////////////////////////////////////////////////
/// Visible regions must be rebuilt before using this damage propagation.
///
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PServerView::InvalidateVisibleSubtree(const PIRect& rect)
{
    const PIRect clippedRect = rect & GetNormalizedIBounds();
    if (IsVisible() && clippedRect.IsValid())
    {
        for (const PIRect& visible : m_VisibleReg->m_Rects)
        {
            const PIRect damaged = visible & clippedRect;
            if (damaged.IsValid()) {
                Invalidate(damaged);
            }
        }
        const PIPoint scrollOffset(m_ScrollOffset);
        for (const Ptr<PServerView>& child : m_ChildrenList) {
            child->InvalidateVisibleSubtree(clippedRect - scrollOffset - child->GetITopLeft());
        }
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PServerView::InvalidateSubtree(const PIRect& rect)
{
    const PIRect clippedRect = rect & GetNormalizedIBounds();
    if (IsVisible() && clippedRect.IsValid())
    {
        Invalidate(clippedRect);
        const PIPoint scrollOffset(m_ScrollOffset);
        for (Ptr<PServerView> child : m_ChildrenList) {
            child->InvalidateSubtree(clippedRect - scrollOffset - child->GetITopLeft());
        }
    }
}

///////////////////////////////////////////////////////////////////////////////
/// Automatic erasure follows visible damage independently of client drawing
/// clips. Intersect rectangles directly to avoid allocating a temporary region.
///
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PServerView::EraseDamage(const PRegion& damage)
{
    if (m_VisibleReg == nullptr || damage.IsEmpty()) {
        return;
    }
    const PServerBrushState& background = GetBackgroundBrushState();
    const bool solidBackground = background.IsSolid();
    if (solidBackground) {
        m_Bitmap->m_Driver->SetFgColor(background.Color);
    } else {
        m_Bitmap->m_Driver->SetBrush(background.Layers);
    }
    const PIPoint screenPosition(m_ScreenPos);
    for (const PIRect& damaged : damage.m_Rects)
    {
        for (const PIRect& visible : m_VisibleReg->m_Rects)
        {
            const PIRect clipped = damaged & visible;
            if (clipped.IsValid())
            {
                if (solidBackground) {
                    m_Bitmap->m_Driver->FillRect(m_Bitmap, clipped + screenPosition);
                } else {
                    m_Bitmap->m_Driver->FillBrushRect(m_Bitmap, clipped + screenPosition);
                }
            }
        }
    }
}

///////////////////////////////////////////////////////////////////////////////
/// Solid compositions retain the hardware fill path. Patterned compositions use
/// the same prepared sampling state as text, without changing brush bindings.
///
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PServerView::FillResolvedRect(const PRect& rect, const PServerBrushState& state)
{
    if (state.IsSolid())
    {
        FillColorRect(rect, state.Color);
        return;
    }
    const Ptr<const PRegion> region = GetRegion();
    if (region != nullptr)
    {
        m_Bitmap->m_Driver->SetBrush(state.Layers);
        const PIPoint screenPosition(m_ScreenPos);
        const PIRect scrolled(rect + m_ScrollOffset);
        for (const PIRect& clip : region->m_Rects)
        {
            const PIRect clipped = scrolled & clip;
            if (clipped.IsValid()) {
                m_Bitmap->m_Driver->FillBrushRect(m_Bitmap, clipped + screenPosition);
            }
        }
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PServerView::FillColorRect(const PRect& rect, PColor color)
{
    const Ptr<const PRegion> region = GetRegion();
    if (region != nullptr)
    {
        const PIPoint screenPos(m_ScreenPos);
        const PIRect  rectScr(rect + m_ScrollOffset);

        m_Bitmap->m_Driver->SetFgColor(color);

        for (const PIRect& clip : region->m_Rects)
        {
            PIRect clippedRect(rectScr & clip);
            if (clippedRect.IsValid())
            {
                clippedRect += screenPos;
                m_Bitmap->m_Driver->FillRect(m_Bitmap, clippedRect);
            }
        }
    }
}

///////////////////////////////////////////////////////////////////////////////
/// Resolve only when geometry, ancestry, or a brush binding changes.
/// Opaque solids stop immediately, with no layer allocation or ancestor
/// traversal.
/// 
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

const PServerBrushState& PServerView::GetBackgroundBrushState() const
{
    if (m_BackgroundCacheGeneration != s_BackgroundGeneration)
    {
        const PServerBrushState* base = nullptr;
        if (!BrushCoversView(m_BackgroundBrush))
        {
            const Ptr<const PServerView> parent = GetParent();
            if (parent != nullptr) {
                base = &parent->GetBackgroundBrushState();
            }
        }
        ResolveBrushState(m_BackgroundBrushState, m_BackgroundBrush, base, GetBackgroundColorTransform());
        m_BackgroundCacheGeneration = s_BackgroundGeneration;
    }
    return m_BackgroundBrushState;
}

///////////////////////////////////////////////////////////////////////////////
/// Drawing bindings hold immutable values and do not invalidate views.
/// 
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

const PServerBrushState& PServerView::GetDrawingBrushState() const
{
    return GetDrawingBrushState(m_DrawingBrush.Brush);
}

///////////////////////////////////////////////////////////////////////////////
/// Cache the last brush used for drawing, including explicit FillRect sources.
/// Its origin always comes from the view. Brush equality and background
/// generation keep repeated fills cheap without changing the selected brush.
///
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

const PServerBrushState& PServerView::GetDrawingBrushState(const PServerBrush& brush) const
{
    if (brush.GetData().Style == PBrushStyle::None) {
        return GetBackgroundBrushState();
    }
    if (m_DrawingCacheBrush != brush || m_DrawingCacheGeneration != s_BackgroundGeneration)
    {
        const PServerBrushBinding binding{brush, m_DrawingBrush.Origin};
        const PServerBrushState* base = BrushCoversView(binding) ? nullptr : &GetBackgroundBrushState();
        ResolveBrushState(m_DrawingBrushState, binding, base, GetDrawingBrushColorTransform());
        m_DrawingCacheBrush = brush;
        m_DrawingCacheGeneration = s_BackgroundGeneration;
    }
    return m_DrawingBrushState;
}

///////////////////////////////////////////////////////////////////////////////
/// Color-only primitive fills preserve the selected solid's alpha (including
/// alpha zero, which disables ellipse/pie fills). Text uses resolved backgrounds.
/// 
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

bool PServerView::HasDrawingBrush() const
{
    return m_DrawingBrush.Brush.GetData().Style != PBrushStyle::None;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PColor PServerView::GetDrawingBrushColor() const
{
    if (!HasDrawingBrush()) {
        return PColor(0, 0, 0, 0);
    }
    if (m_DrawingBrush.Brush.GetData().Style == PBrushStyle::SolidPattern)
    {
        const PColor color = m_DrawingBrush.Brush.GetData().Color;

        return (m_ColorTransforms == nullptr || m_ColorTransforms->DrawingBrush.IsIdentity()) ? color : m_ColorTransforms->DrawingBrush.Transform(color);
    }
    const PServerBrushState& state = GetDrawingBrushState();
    if (!state.IsSolid()) {
        PERROR_THROW_CODE(PErrorCode::INVAL);
    }
    return state.Color;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

bool PServerView::BrushCoversView(const PServerBrushBinding& binding) const
{
    return binding.Brush.IsOpaque();
}

///////////////////////////////////////////////////////////////////////////////
/// Collapse constant layers once. Patterned compositions retain immutable
/// brush values alongside their original screen-space sampling rectangles.
/// The view or an explicit drawing frame supplies the reference size;
/// inherited layers keep their owner's mapping through scrolling and clipping.
/// 
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PServerView::ResolveBrushState(
    PServerBrushState& state,
    const PServerBrushBinding& binding,
    const PServerBrushState* base,
    const PColorTransform& colorTransform,
    const PIRect* brushFrame) const
{
    state.Layers.clear();
    state.Color = (base != nullptr) ? base->Color : PColor(255, 255, 255);
    const PBrushData& data = binding.Brush.GetData();
    if (data.Style == PBrushStyle::None)
    {
        if (base != nullptr && !base->IsSolid()) {
            state.Layers = base->Layers;
        }
        return;
    }
    if (data.Style == PBrushStyle::SolidPattern && (base == nullptr || base->IsSolid()))
    {
        const PColor color = colorTransform.IsIdentity() ? data.Color : colorTransform.Transform(data.Color);
        state.Color = PBrushUtils::Composite(color, state.Color);
        return;
    }
    if (base != nullptr)
    {
        if (base->IsSolid()) {
            state.Layers.push_back({PServerBrush(base->Color), {}, {}});
        } else {
            state.Layers = base->Layers;
        }
    }
    else if (!binding.Brush.IsOpaque())
    {
        state.Layers.push_back({PServerBrush(state.Color), {}, {}});
    }
    const PIPoint origin = (brushFrame != nullptr) ? brushFrame->TopLeft() : PIPoint(binding.Origin + m_ScrollOffset + m_ScreenPos);
    const PIPoint layoutSize = (brushFrame != nullptr) ? brushFrame->Size() : GetIFrame().Size();
    const PIPoint referenceSize(std::max<int32_t>(0, layoutSize.x), std::max<int32_t>(0, layoutSize.y));
    const PIPoint size = (data.Style == PBrushStyle::TexturePattern)
        ? PBrushUtils::TileSize(data, binding.Brush.GetImage()->GetDescription(), referenceSize) : PIPoint(0, 0);
    state.Layers.push_back({binding.Brush, PBrushUtils::TileBounds(origin, size), referenceSize, colorTransform});
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PServerView::BackgroundBrushChanged()
{
    AdvanceBackgroundGeneration();

    if (background_needs_tracking(m_BackgroundBrush.Brush)) {
        MarkBackgroundBrushes();
    }
    if (InvalidateBackgroundDependents(!m_IsUpdating, PViewFlag::ClearBackground) && m_OwnerApplication != nullptr)
    {
        // Background changes run after pending geometry updates. Queue repainting
        // directly, including the parent painting required by Transparent views.
        Ptr<PServerView> paintRoot = ptr_tmp_cast(this);
        if (!m_IsUpdating && HasFlags(PViewFlag::ClearBackground) && HasFlags(PViewFlag::Transparent))
        {
            PIRect frame = GetNormalizedIBounds();
            paintRoot = GetOpacParent(paintRoot, &frame);
            if (paintRoot != nullptr) {
                paintRoot->Invalidate(frame);
            }
        }
        if (paintRoot != nullptr) {
            paintRoot->RequestPaintIfNeeded();
        }
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PServerView::MarkBackgroundBrushes()
{
    for (Ptr<PServerView> view = ptr_tmp_cast(this); view != nullptr; view = view->GetParent()) {
        view->m_HasBackgroundBrushes = true;
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PServerView::InvalidateResizedBackground(const PIPoint& previousSize, const PIPoint& newSize)
{
    const PBrushData& data = m_BackgroundBrush.Brush.GetData();
    if (previousSize != newSize && data.Style == PBrushStyle::TexturePattern)
    {
        const PImageDescription& image = m_BackgroundBrush.Brush.GetImage()->GetDescription();
        if (image.LayoutMode == PImageLayoutMode::ViewRelative)
        {
            const PIPoint previousReferenceSize(std::max<int32_t>(0, previousSize.x), std::max<int32_t>(0, previousSize.y));
            const PIPoint newReferenceSize(std::max<int32_t>(0, newSize.x), std::max<int32_t>(0, newSize.y));
            if (PBrushUtils::TileSize(data, image, previousReferenceSize) != PBrushUtils::TileSize(data, image, newReferenceSize)) {
                InvalidateBackgroundDependents(true, PViewFlag::ClearBackground);
            }
        }
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

bool PServerView::InvalidateBackgroundDependents(bool invalidateSelf, PViewFlags requiredFlags)
{
    bool invalidated = invalidateSelf && m_Flags.HasAll(requiredFlags);
    if (invalidated) {
        Invalidate();
    }
    for (Ptr<PServerView> child : m_ChildrenList)
    {
        if (!child->BrushCoversView(child->m_BackgroundBrush)) {
            invalidated |= child->InvalidateBackgroundDependents(true, requiredFlags);
        }
    }
    return invalidated;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PServerView::CaptureBackgrounds(BackgroundCaptureMode mode)
{
    if (m_HasBackgroundBrushes)
    {
        if (mode == BackgroundCaptureMode::FrameChange && !m_SubtreeMayHavePixels) {
            return;
        }
        if (!m_HasBackgroundSnapshot)
        {
            // Before a frame change, the full region describes the pixels available for copying.
            // Newly attached descendants can still have regions from their previous hierarchy.
            if (mode == BackgroundCaptureMode::Scroll || (m_FullReg != nullptr && !m_FullReg->IsEmpty()))
            {
                const PServerBrushState& state = GetBackgroundBrushState();

                m_PreviousBackgroundLayers = state.Layers;
                m_PreviousBackgroundColor = state.Color;
                m_HasBackgroundSnapshot = true;
            }
        }
        for (const Ptr<PServerView>& child : m_ChildrenList) {
            child->CaptureBackgrounds(mode);
        }
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PServerView::ClearBackgroundSnapshots()
{
    if (m_HasBackgroundBrushes && !m_IsScrolling)
    {
        m_HasBackgroundSnapshot = false;
        m_PreviousBackgroundLayers.clear();

        for (const Ptr<PServerView>& child : m_ChildrenList) {
            child->ClearBackgroundSnapshots();
        }
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

bool PServerView::CanReuseBackground(const PIPoint& movement) const
{
    if (!m_HasBackgroundSnapshot) {
        return true;
    }
    const PServerBrushState& state = GetBackgroundBrushState();
    const std::vector<PServerBrushLayer>& layers = state.Layers;
    if (state.IsSolid() || m_PreviousBackgroundLayers.empty()) {
        return state.IsSolid() && m_PreviousBackgroundLayers.empty() && state.Color == m_PreviousBackgroundColor;
    }
    if (layers.size() != m_PreviousBackgroundLayers.size()) {
        return false;
    }
    for (size_t i = 0; i < layers.size(); ++i)
    {
        const PServerBrushLayer& previous = m_PreviousBackgroundLayers[i];
        const PServerBrushLayer& current = layers[i];
        if (!current.CanTranslateFrom(previous, movement)) {
            return false;
        }
    }
    return true;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PServerView::ExcludeStableBackgrounds(PRegion& region, const PIPoint& movement) const
{
    const PServerBrushState& state = GetBackgroundBrushState();
    const std::vector<PServerBrushLayer>& layers = state.Layers;
    const size_t count = std::min(layers.size(), m_PreviousBackgroundLayers.size());
    const PIRect footprint = GetNormalizedIBounds() + PIPoint(m_ScreenPos);
    for (size_t index = 0; index < count && !region.IsEmpty(); ++index)
    {
        const PServerBrushLayer& current = layers[layers.size() - index - 1];
        const PServerBrushLayer& previous = m_PreviousBackgroundLayers[m_PreviousBackgroundLayers.size() - index - 1];
        if (!current.CanTranslateFrom(previous, movement)) {
            break;
        }
        if (current.Brush.IsOpaque())
        {
            region.Exclude(footprint);
        }
        else if (current.Brush.GetData().Style == PBrushStyle::TexturePattern)
        {
            PBrushUtils::VisitOpaqueRegions(
                current.Brush.GetData(),
                current.Brush.GetImage()->GetDescription(),
                current.Bounds,
                footprint,
                [&region](const PIRect& opaque) { region.Exclude(opaque); });
        }
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PServerView::ExcludeChangedBackgrounds(PRegion& region, const PIPoint& movement)
{
    if (!m_HasBackgroundBrushes || m_HideCount != 0) {
        return;
    }
    if (!CanReuseBackground(movement) && m_VisibleReg != nullptr)
    {
        PRegion changed;
        const PIPoint screenPosition(m_ScreenPos);
        for (const PIRect& visible : m_VisibleReg->m_Rects)
        {
            for (const PIRect& copied : region.m_Rects)
            {
                const PIRect overlap = (visible + screenPosition) & copied;
                if (overlap.IsValid()) {
                    changed.Include(overlap);
                }
            }
        }
        ExcludeStableBackgrounds(changed, movement);
        for (const PIRect& bounds : changed.m_Rects)
        {
            region.Exclude(bounds);
            Invalidate(bounds - screenPosition);
        }
    }
    for (Ptr<PServerView> child : m_ChildrenList) {
        child->ExcludeChangedBackgrounds(region, movement);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PServerView::UpdateClientRootState()
{
    if (m_ClientHandle == INVALID_HANDLE || m_OwnerApplication == nullptr)
    {
        m_IsClientRoot = false;
    }
    else
    {
        const Ptr<PServerView> parent = GetParent();
        m_IsClientRoot = parent != nullptr && parent->m_OwnerApplication != m_OwnerApplication;
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PServerView::NotifyScreenPositionChanged()
{
    if (!m_OwnerApplication->SendEvent<ASViewScreenPositionChanged>(m_ClientHandle, m_ScreenPos))
    {
        p_system_log<PLogSeverity::ERROR>(
            LogCategoryAppServer,
            "ServerView::NotifyScreenPositionChanged() failed to send message: {}",
            strerror(get_last_error()));
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PServerView::UpdateScreenPos(const PPoint& parentOrigin)
{
    const PPoint previousScreenPos = m_ScreenPos;

    m_ScreenPos = parentOrigin + m_Frame.TopLeft();

    if (m_IsClientRoot && m_ScreenPos != previousScreenPos) {
        NotifyScreenPositionChanged();
    }
    if (!m_ChildrenList.empty())
    {
        const PPoint childOrigin = m_ScreenPos + m_ScrollOffset;

        for (const Ptr<PServerView>& child : m_ChildrenList) {
            child->UpdateScreenPos(childOrigin);
        }
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PServerView::DebugDrawRect(const PIRect& frame, PColor color)
{
    const PIPoint p1(frame.left, frame.top);
    const PIPoint p2(frame.right - 1, frame.top);
    const PIPoint p3(frame.right - 1, frame.bottom - 1);
    const PIPoint p4(frame.left, frame.bottom - 1);

    m_Bitmap->m_Driver->DrawLine(m_Bitmap, frame, p1, p2, color, PDrawingMode::Copy);
    m_Bitmap->m_Driver->DrawLine(m_Bitmap, frame, p2, p3, color, PDrawingMode::Copy);
    m_Bitmap->m_Driver->DrawLine(m_Bitmap, frame, p4, p3, color, PDrawingMode::Copy);
    m_Bitmap->m_Driver->DrawLine(m_Bitmap, frame, p1, p4, color, PDrawingMode::Copy);
}
