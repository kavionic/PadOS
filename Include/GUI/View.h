// This file is part of PadOS.
//
// Copyright (c) 1999-2026 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////
// Created: 30.01.2014 23:46:08

#pragma once

#include <stdint.h>
#include <span>
#include <vector>

#include "Ptr/Ptr.h"
#include "Ptr/WeakPtr.h"
#include "Threads/EventHandler.h"
#include "Signals/SignalTarget.h"
#include "Signals/VFConnector.h"
#include "Math/Rect.h"
#include "Math/Point.h"
#include "App/Application.h"
#include "GUI/ViewBase.h"
#include <GUI/ViewFullState.h>
#include "GUI/Region.h"
#include "GUI/GUIEvent.h"
#include "GUI/Font.h"
#include "GUI/Color.h"
#include <GUI/ColorTransform.h>
#include <GUI/Brush.h>
#include <GUI/GUIDefines.h>
#include "GUI/LayoutNode.h"
#include "ApplicationServer/Protocol.h"
#include "ViewFactoryContext.h"

namespace pugi
{
class xml_node;
}

#define DEFINE_FLAG_MAP_ENTRY(NAMESPACE, FLAG) {#FLAG, NAMESPACE::FLAG}

enum class PGUIColorID : uint8_t;

class PGUIStyle;
class PScrollBar;
class PButtonGroup;
class PBitmap;


PColor pget_standard_color(PStandardColorID colorID);
void   pset_standard_color(PStandardColorID colorID, PColor color);


class PView : public PEventHandler, public SignalTarget, public PViewBase<PView>
{
public:
    static uint32_t GetInstanceCount();

    // Views are constructed detached. Call AddChild() after construction to attach them.
    PView(const PString& name, PViewFlags flags = PViewFlags::zero);
    PView(PViewFactoryContext& context, const pugi::xml_node& xmlData);
    virtual ~PView();

    // Falls back to the current thread's application when this view and its ancestors have no looper.
    // Screen attachment is tracked separately by PViewFlag::IsAttachedToScreen.
    PApplication* GetApplication() const;
    const PGUIStyle* GetStyle() const;
    // Identifies the queued server attachment until detachment or rejection.
    // The looper's GetHandle() identifies this object across attachments.
    PViewID GetServerHandle() const { return m_ServerHandle; }
    PViewID GetParentServerHandle() const;
    // Hold the application mutex while capturing state. Referenced images may
    // be published to the server before their IDs are included in the snapshot.
    PViewFullState GetFullState() const;

    virtual void OnAttachedToParent(Ptr<PView> parent) {}
    virtual void OnDetachedFromParent(Ptr<PView> parent) {}

    virtual void AttachedToScreen() {}
    virtual void AllAttachedToScreen() {}
    virtual void DetachedFromScreen() {}
    virtual void AllDetachedFromScreen() {}

    Ptr<PLayoutNode> GetLayoutNode() const;
    void            SetLayoutNode(Ptr<PLayoutNode> node);
    
    void            SetBorders(const PRect& border);
    void            SetBorders(float l, float t, float r, float b) { SetBorders(PRect(l, t, r, b)); }
    PRect            GetBorders() const;

    float           GetWheight() const;
    void            SetWheight(float wheight);
    
    void            SetHAlignment(PAlignment alignment);
    void            SetVAlignment(PAlignment alignment);
    PAlignment       GetHAlignment() const;
    PAlignment       GetVAlignment() const;
    
    void            SetWidthOverride(PPrefSizeType sizeType, PSizeOverride when, float size);
    void            SetHeightOverride(PPrefSizeType sizeType, PSizeOverride when, float size);
    
    void            AddToWidthRing(Ptr<PView> ring);
    void            RemoveFromWidthRing();

    void            AddToHeightRing(Ptr<PView> ring);
    void            RemoveFromHeightRing();
        
    void            InvalidateLayout();
    bool            RefreshLayout(int32_t maxIterations = 1, bool recursive = false);

//    virtual void Activated(bool isActive);
    //    virtual void WindowActivated( bool bIsActive );

    virtual void OnPaint(const PRect& updateRect) { EraseRect(updateRect); }

    virtual void    OnPointerDown(PPointerID pointerID, const PPoint& position, const PPointerEvent& pointerEvent, PEventPhase phase);
    virtual void    OnPointerUp(PPointerID pointerID, const PPoint& position, const PPointerEvent& pointerEvent, PEventPhase phase);
    virtual void    OnPointerMove(PPointerID pointerID, const PPoint& position, const PPointerEvent& pointerEvent, PEventPhase phase);
    virtual PPoint  OnPointerWheel(PPointerID pointerID, const PPoint& position, const PPointerEvent& pointerEvent, PEventPhase phase);
    virtual void    OnPointerCancel(PPointerID pointerID, const PPoint& position, const PPointerEvent& pointerEvent, PEventPhase phase);
    virtual void    OnPointerLongPress(PPointerID pointerID, const PPoint& position, const PPointerEvent& pointerEvent, PEventPhase phase);
    virtual void    OnPointerTap(PPointerID pointerID, const PPoint& position, const PPointerEvent& pointerEvent, PEventPhase phase);
    virtual void    OnPointerEnter(PPointerID pointerID, const PPoint& position, const PPointerEvent& pointerEvent, PEventPhase phase);
    virtual void    OnPointerLeave(PPointerID pointerID, const PPoint& position, const PPointerEvent& pointerEvent, PEventPhase phase);
    virtual void    OnPointerOver(PPointerID pointerID, const PPoint& position, const PPointerEvent& pointerEvent, PEventPhase phase);
    virtual void    OnPointerOut(PPointerID pointerID, const PPoint& position, const PPointerEvent& pointerEvent, PEventPhase phase);
    virtual void    OnPointerCaptureGained(PPointerID pointerID);
    virtual void    OnPointerCaptureLost(PPointerID pointerID, PPointerCaptureLostReason reason);

    virtual void    OnKeyDown(PKeyCodes keyCode, const PString& text, const PKeyEvent& keyEvent);
    virtual void    OnKeyUp(PKeyCodes keyCode, const PString& text, const PKeyEvent& keyEvent);

    virtual void    OnLayoutChanged();
    virtual void    OnLayoutUpdated() {}
    virtual void    OnFrameMoved(const PPoint& delta);
    virtual void    OnFrameSized(const PPoint& delta);
    virtual void    OnScreenFrameMoved(const PPoint& delta);
    virtual void    OnViewScrolled(const PPoint& delta);
    virtual void    OnFontChanged(Ptr<const PFont> newFont);
    virtual void    OnStyleChanged();
    virtual void    OnVisibilityChanged(bool visible);
    
    virtual void    CalculatePreferredSize(PPoint* minSize, PPoint* maxSize, bool includeWidth, bool includeHeight);
    virtual PPoint  CalculateContentSize() const;

    PPoint GetPreferredSize(PPrefSizeType sizeType) const;
    PPoint GetContentSize() const;

    void PreferredSizeChanged();
    void ContentSizeChanged();

    void        AddChild(Ptr<PView> child);
    void        InsertChild(Ptr<PView> child, size_t index);
    void        RemoveChild(Ptr<PView> child);
    bool        RemoveThis();
    
    Ptr<PView>   GetChildAt(const PPoint& pos);
    template<typename T> Ptr<T> GetChildAt(const PPoint& pos) { return ptr_dynamic_cast<T>(GetChildAt(pos)); }

    Ptr<PView>   GetChildAt(size_t index);
    template<typename T> Ptr<T> GetChildAt(size_t index) { return ptr_dynamic_cast<T>(GetChildAt(index)); }

    Ptr<PScrollBar> GetVScrollBar() const;
    Ptr<PScrollBar> GetHScrollBar() const;

    void            Show(bool visible = true);
    void            Hide() { Show(false); }
    bool            IsVisible() const;
    bool            IsVisibleToPointer() const { return IsVisible() && !m_ServerCreationFailed && m_HitMode == PViewHitMode::HitTest; }
    void            SetHitMode(PViewHitMode mode);
    PViewHitMode    GetHitMode() const { return m_HitMode; }
    virtual bool    HitTest(const PPoint& position) const;
    void            InvalidatePointerHitTest();
    void            EnableEventPhase(PEventPhase phase, bool enable);
    bool            IsEventPhaseEnabled(PEventPhase phase) const;
    bool            SetPointerCapture(PPointerID pointerID, PPointerCaptureMode mode = PPointerCaptureMode::Locked);
    void            ReleasePointerCapture(PPointerID pointerID);
    virtual bool    HasPointerCapture(PPointerID pointerID) const;

    void            SetKeyboardFocus(bool focus = true);
    bool            HasKeyboardFocus() const;
    virtual void    OnKeyboardFocusChanged(bool hasFocus) {}


    float  Width() const    { return m_Frame.Width(); }
    float  Height() const   { return m_Frame.Height(); }

    virtual void    SetFrame(const PRect& frame);
    void            MoveBy(const PPoint& delta)      { SetFrame(m_Frame + delta); }
    void            MoveBy(float x, float y)        { MoveBy(PPoint(x, y)); }
    void            MoveTo(const PPoint& position)   { SetFrame(m_Frame.Bounds() + position); }
    void            MoveTo(float x, float y)        { MoveTo(PPoint(x, y)); }

    virtual void    ResizeBy(const PPoint& delta);
    virtual void    ResizeBy(float deltaW, float deltaH);
    virtual void    ResizeTo(const PPoint& size);
    virtual void    ResizeTo(float w, float h);

    // Drawing regions use normalized view coordinates, independent of scrolling.
    // A null region adds no constraint; an empty region clips all drawing.
    void            SetDrawingRegion(const PRegion& region);
    // A shared region must remain unchanged while bound to a view.
    void                SetDrawingRegion(Ptr<const PRegion> region);
    void                ClearDrawingRegion();
    Ptr<const PRegion>  GetDrawingRegion() const noexcept { return m_DrawingRegion; }

    // Shape regions use normalized view coordinates and constrain pointer hits and the whole subtree.
    // Callers must keep shape rectangles within normalized view bounds, including after resizing.
    // Rendering constraints require a server view (WillDraw for child views).
    // A null region adds no constraint; an empty region excludes everything.
    void                SetShapeRegion(const PRegion& region);
    // A shared region must remain unchanged while bound to a view.
    void                SetShapeRegion(Ptr<const PRegion> region);
    void                ClearShapeRegion();
    Ptr<const PRegion>  GetShapeRegion() const noexcept { return m_ShapeRegion; }
    
    virtual void        ToggleDepth() { Post<ASViewToggleDepth>(); }

    void                Invalidate(const PRect& rect);
    void                Invalidate(bool recursive = false);

    void                SetFocusKeyboardMode(PFocusKeyboardMode mode);
    PFocusKeyboardMode  GetFocusKeyboardMode() const { return m_FocusKeyboardMode; }

    void                SetDrawingMode(PDrawingMode mode);
    PDrawingMode        GetDrawingMode() const;
    void                SetFont(Ptr<const PFont> font);
    Ptr<const PFont>    GetFont() const;

    void            HandlePointerEvent(const PPointerEvent& pointerEvent);
    
    void            SetFgColor(uint8_t red, uint8_t green, uint8_t blue, uint8_t alpha = 255)   { SetFgColor(PColor(red, green, blue, alpha)); }
    void            SetFgColor(PColor color)                                                    { if (color != m_FgColor) { m_FgColor = color; Post<ASViewSetFgColor>(color); } }
    void            SetFgColor(PStandardColorID colorID)                                        { SetFgColor(pget_standard_color(colorID)); }
    void            SetFgColor(PNamedColors colorID)                                            { SetFgColor(PColor(colorID)); }

    // Local transforms compose before ancestor transforms unless the corresponding IgnoreParent flag is set.
    // ColorTransform applies to foreground colors, text, and bitmap sources; DrawingBrushColorTransform applies to drawing brushes.
    // BackgroundColorTransform applies only to this view's background brush.
    // Inherited backgrounds retain their owner's transform. Alpha is preserved, and RGB is transformed before blending.
    const PColorTransform&  GetColorTransform() const noexcept { return ReadTransform(m_LocalColorTransforms, &ColorTransforms::Foreground); }
    const PColorTransform&  GetDrawingBrushColorTransform() const noexcept { return ReadTransform(m_LocalColorTransforms, &ColorTransforms::DrawingBrush); }
    const PColorTransform&  GetBackgroundColorTransform() const noexcept { return ReadTransform(m_LocalColorTransforms, &ColorTransforms::Background); }
    void                    SetColorTransform(const PColorTransform& transform);
    void                    SetDrawingBrushColorTransform(const PColorTransform& transform);
    void                    SetBackgroundColorTransform(const PColorTransform& transform);

    PBrush GetStandardBrush(PStandardColorID color) const;
    PBrush GetStandardBrush(PNamedColors color) const;

    // Views start without brushes. Empty/None backgrounds inherit; empty/None drawing brushes disable fills.
    PBrush GetBackgroundBrush() const noexcept { return m_BackgroundBrush; }
    PBrush GetBrush() const noexcept { return m_DrawingBrush; }
    void SetBackgroundBrush(const PBrush& brush);
    void SetBackgroundBrush(PGUIColorID color);
    void SetBackgroundBrush(PStandardColorID color) { SetBackgroundBrush(GetStandardBrush(color)); }
    void SetBackgroundBrush(PNamedColors color) { SetBackgroundBrush(GetStandardBrush(color)); }
    void SetBrush(const PBrush& brush);
    void SetBrush(PStandardColorID color) { SetBrush(GetStandardBrush(color)); }
    void SetBrush(PNamedColors color) { SetBrush(GetStandardBrush(color)); }

    // Each origin is anchored in this view's content coordinates. Inheriting
    // views sample the owning ancestor's mapping, without applying their origin.
    PPoint  GetBackgroundBrushOrigin() const noexcept { return m_BackgroundBrushOrigin; }
    PPoint  GetDrawingBrushOrigin() const noexcept { return m_DrawingBrushOrigin; }
    void    SetBackgroundBrushOrigin(const PPoint& origin);
    void    SetBrushOrigin(const PPoint& origin);

    // Zero selects a single-pixel pen that does not scale.
    void            SetPenWidth(float width)        { if (width != m_PenWidth) { m_PenWidth = width; Post<ASViewSetPenWidth>(width); } }
    float           GetPenWidth() const noexcept    { return m_PenWidth; }

    void            SetCapStyle(PCapStyle style) { if (style != m_CapStyle) { m_CapStyle = style; Post<ASViewSetCapStyle>(style); }
    }
    void            SetJointStyle(PJointStyle style)    { if (style != m_JointStyle) { m_JointStyle = style; Post<ASViewSetJointStyle>(style); } }
    void            SetMiterLimit(float limit)          { if (limit != m_MiterLimit) { m_MiterLimit = limit; Post<ASViewSetMiterLimit>(limit); } }
    void            SetDashPattern(std::span<const float> pattern)
    {
        m_DashPattern.assign(pattern.begin(), pattern.end());
        Post<ASViewSetDashPattern>(m_DashPattern);
    }
    void            SetDashOffset(float offset)
    {
        if (offset != m_DashOffset) { m_DashOffset = offset; Post<ASViewSetDashOffset>(offset); }
    }
    void            MovePenTo(const PPoint& pos)                            { m_PenPosition = pos; Post<ASViewMovePenTo>(pos); }
    void            MovePenTo(float x, float y)                             { MovePenTo(PPoint(x, y)); }
    void            MovePenBy(const PPoint& pos)                            { MovePenTo(m_PenPosition + pos); }
    void            MovePenBy(float x, float y)                             { MovePenBy(PPoint(x, y)); }
    PPoint          GetPenPosition() const                                  { return m_PenPosition; }
    void            DrawLine(const PPoint& toPos)                           { Post<ASViewDrawLine1>(toPos); }
    void            DrawLine(const PPoint& fromPos, const PPoint& toPos)    { Post<ASViewDrawLine2>(fromPos, toPos); }
    void            DrawLine(float x, float y)                              { DrawLine(PPoint(x, y)); }
    void            DrawLine(float x1, float y1, float x2, float y2)        { DrawLine(PPoint(x1, y1), PPoint(x2, y2)); }
    // The rectangle is the fill area; the pen outline extends outside it.
    // A transparent pen suppresses the outline; a None brush suppresses the fill.
    void            DrawRect(const PRect& rect) { Post<ASViewDrawRect>(rect); }
    // Explicit fills leave the selected brush and pen unchanged. The two-argument
    // overload uses this view's drawing-brush origin and image reference size.
    void            FillRect(const PRect& rect, const PBrush& brush);
    // brushFrame supplies the origin and relative image reference size for this
    // call. Clipping rect does not change the brush layout.
    void            FillRect(const PRect& rect, const PBrush& brush, const PRect& brushFrame);
    void            FillRect(const PRect& rect, PColor color) { Post<ASViewFillRect>(rect, color); }
    void            FillRect(const PRect& rect, PStandardColorID color) { FillRect(rect, pget_standard_color(color)); }
    void            FillRect(const PRect& rect, PNamedColors color) { FillRect(rect, PColor(color)); }
    void            EraseRect(const PRect& rect);

    void            FillCircle(const PPoint& position, float radius) { Post<ASViewFillCircle>(position, radius); }

    void            DrawEllipse(const PRect& rect)                              { Post<ASViewDrawEllipse>(rect); }
    void            DrawEllipse(const PPoint& position, const PPoint& radiuses) { DrawEllipse(PRect::Centered(position, radiuses * 2.0f).GetRounded()); }
    void            DrawEllipse(const PPoint& position, float radius)           { DrawEllipse(position, PPoint(radius, radius)); }

    void            DrawPie(const PRect& rect, float startAngle, float spanAngle)                               { Post<ASViewDrawPie>(rect, startAngle, spanAngle); }
    void            DrawPie(const PPoint& position, const PPoint& radiuses, float startAngle, float spanAngle)  { DrawPie(PRect::Centered(position, radiuses * 2.0f).GetRounded(), startAngle, spanAngle); }
    void            DrawPie(const PPoint& position, float radius, float startAngle, float spanAngle)            { DrawPie(position, PPoint(radius, radius), startAngle, spanAngle); }

    void            FillTriangle(const PPoint& pos1, const PPoint& pos2, const PPoint& pos3) { Post<ASViewFillTriangle>(pos1, pos2, pos3); }
    void            BeginTriangles(PTriangleMode mode, size_t countHint) { Post<ASViewBeginTriangles>(mode, countHint); }
    void            AddTriangle(const PPoint& position) { Post<ASViewAddTriangle>(position); }
    void            AddTriangle(float x, float y) { AddTriangle(PPoint(x, y)); }
    void            EndTriangles() { Post<ASViewEndTriangles>(); }
    void            FillTriangleFan(std::span<const PPoint> points);
    void            FillTriangleStrip(std::span<const PPoint> points);
    void            DrawPolyline(std::span<const PPoint> points);
    // Text positions are baselines. Normal calls use the resolved view background.
    // Explicit brushes use the drawing-brush origin; empty/None uses the view background.
    // Neither variant changes the selected drawing or background brush.
    void DrawString(const PString& string) { DrawString(PBrush::zero, string); }
    void DrawString(const PBrush& backgroundBrush, const PString& string)
    {
        Post<ASViewDrawString>(GetServerBrushData(backgroundBrush), string);
    }
    void DrawString(const PString& string, const PPoint& pos) { MovePenTo(pos); DrawString(string); }
    void DrawString(const PBrush& backgroundBrush, const PString& string, const PPoint& pos)
    {
        MovePenTo(pos);
        DrawString(backgroundBrush, string);
    }
    // Width is measured along the font's baseline. Copy fills the ascender-to-descender band to that width.
    // Clipping applies at the far edge; leading glyph overhangs remain visible. Nonpositive widths draw nothing.
    // The pen advances by the included text, including the full advance of an allowed partial character.
    void DrawString(const PString& string, float width, bool allowPartialCharacter = true)
    {
        DrawString(PBrush::zero, string, width, allowPartialCharacter);
    }
    void DrawString(const PBrush& backgroundBrush, const PString& string, float width, bool allowPartialCharacter = true)
    {
        Post<ASViewDrawStringWidth>(GetServerBrushData(backgroundBrush), string, width, allowPartialCharacter);
    }
    void DrawString(const PString& string, const PPoint& pos, float width, bool allowPartialCharacter = true)
    {
        MovePenTo(pos);
        DrawString(string, width, allowPartialCharacter);
    }
    void DrawString(const PBrush& backgroundBrush, const PString& string, const PPoint& pos, float width, bool allowPartialCharacter = true)
    {
        MovePenTo(pos);
        DrawString(backgroundBrush, string, width, allowPartialCharacter);
    }

    // Paint the background rectangle and draw at the supplied baseline.
    // Upright Copy text fills its own band; only the surrounding padding is cleared separately.
    // Upright Copy text clips at the right edge. Other modes/transforms clear first and draw normally.
    void DrawString(const PString& string, const PPoint& pos, const PRect& background, bool allowPartialCharacter = true);
    void DrawString(const PBrush& backgroundBrush, const PString& string, const PPoint& pos, const PRect& background, bool allowPartialCharacter = true);

    virtual void    ScrollBy(const PPoint& offset);
    virtual void    ScrollBy(float vDeltaX, float vDeltaY) { ScrollBy(PPoint(vDeltaX, vDeltaY)); }
    virtual void    ScrollTo(PPoint topLeft)                { ScrollBy(topLeft - m_ScrollOffset); }
    virtual void    ScrollTo(float x, float y)             { ScrollTo(PPoint(x, y)); }
        
    void            CopyRect(const PRect& srcRect, const PPoint& dstPos);
    void            DebugDraw(PColor color, uint32_t drawFlags)         { Post<ASViewDebugDraw>(color, drawFlags); }
    
    void            DrawBitmap(Ptr<const PBitmap> bitmap, const PRect& srcRect, const PPoint& dstPos);
    void            DrawBitmap(Ptr<const PBitmap> bitmap, const PRect& srcRect, const PRect& dstRect);
    void            DrawFrame(const PRect& rect, uint32_t styleFlags);
    // Frame geometry is independent of repaint damage and the view bounds.
    // Filled uses the drawing brush inside the insets, or the style default when
    // the brush is empty/None. Transparent leaves that content rectangle untouched.
    void            DrawFrame(const PRect& frame, PGUIFrameStyle frameStyle, PGUIFrameMode mode);
    // Insets delimit the content rectangle left untouched by transparent frames.
    PRect           GetFrameInsets(PGUIFrameStyle frameStyle, PGUIFrameMode mode) const;
        
    PFontHeight      GetFontHeight() const;
    float           GetStringWidth(const char* string, size_t length) const;
    float           GetStringWidth(const PString& string) const { return GetStringWidth(string.data(), string.length()); }

    void            Flush();
    void            Sync();

    VFConnector<void (PView* view, const PRect& updateRect)> VFPaint;

    VFConnector<void (PView* view, PPointerID pointerID, const PPoint& position, const PPointerEvent& pointerEvent, PEventPhase phase)> VFPointerDown;
    VFConnector<void (PView* view, PPointerID pointerID, const PPoint& position, const PPointerEvent& pointerEvent, PEventPhase phase)> VFPointerUp;
    VFConnector<void (PView* view, PPointerID pointerID, const PPoint& position, const PPointerEvent& pointerEvent, PEventPhase phase)> VFPointerMove;
    VFConnector<PPoint (PView* view, PPointerID pointerID, const PPoint& position, const PPointerEvent& pointerEvent, PEventPhase phase)> VFPointerWheel;
    VFConnector<void (PView* view, PPointerID pointerID, const PPoint& position, const PPointerEvent& pointerEvent, PEventPhase phase)> VFPointerCancel;
    VFConnector<void (PView* view, PPointerID pointerID, const PPoint& position, const PPointerEvent& pointerEvent, PEventPhase phase)> VFPointerLongPress;
    VFConnector<void (PView* view, PPointerID pointerID, const PPoint& position, const PPointerEvent& pointerEvent, PEventPhase phase)> VFPointerTap;
    VFConnector<void (PView* view, PPointerID pointerID, const PPoint& position, const PPointerEvent& pointerEvent, PEventPhase phase)> VFPointerEnter;
    VFConnector<void (PView* view, PPointerID pointerID, const PPoint& position, const PPointerEvent& pointerEvent, PEventPhase phase)> VFPointerLeave;
    VFConnector<void (PView* view, PPointerID pointerID, const PPoint& position, const PPointerEvent& pointerEvent, PEventPhase phase)> VFPointerOver;
    VFConnector<void (PView* view, PPointerID pointerID, const PPoint& position, const PPointerEvent& pointerEvent, PEventPhase phase)> VFPointerOut;

    VFConnector<void (PView* view, PKeyCodes keyCode, const PString& text, const PKeyEvent& keyEvent)>               VFKeyDown;
    VFConnector<void (PView* view, PKeyCodes keyCode, const PString& text, const PKeyEvent& keyEvent)>               VFKeyUp;

    VFConnector<PPoint (const PView* view)> VFCalculateContentSize;

    Signal<void (Ptr<PView> view)>                         SignalPreferredSizeChanged;
    Signal<void (PView* view)>                             SignalContentSizeChanged;
    Signal<void (const PPoint& deltaSize, Ptr<PView> view)> SignalFrameSized;
    Signal<void (const PPoint& deltaPos,  Ptr<PView> view)> SignalFrameMoved;
    Signal<void (const PPoint& offset,    Ptr<PView> view)> SignalViewScrolled;

private:
    friend class PApplication;
    friend class PViewBase<PView>;
    friend class PScrollBar;

    enum class ColorTransformSource : uint8_t
    {
        Local,
        Inherited,
        Composed
    };

    struct ColorTransforms : PtrTarget
    {
        PColorTransform Foreground;
        PColorTransform DrawingBrush;
        PColorTransform Background;
    };

    using ColorTransformMember = PColorTransform ColorTransforms::*;

    static Ptr<const PFont> GetInitialFont();

    template<typename TDefinition, typename... TArgTypes>
    void Post(TArgTypes&&... args)
    {
        if (m_ServerHandle != INVALID_HANDLE)
        {
            PApplication* app = GetApplication();
            if (app != nullptr)
            {
                assert(!app->IsRunning() || app->GetMutex().IsLocked());
                app->Post<TDefinition>(m_ServerHandle, std::forward<TArgTypes>(args)...);
            }
        }
    }        

    void HandleFlagsChanged(PViewFlags changedFlags);

    static const PColorTransform&   ReadTransform(const Ptr<ColorTransforms>& transforms, ColorTransformMember member) noexcept
    {
        return (transforms != nullptr) ? (*transforms).*member : PColorTransform::identity;
    }
    const Ptr<ColorTransforms>&     GetEffectiveColorTransforms() const noexcept
    {
        if (m_ColorTransformSource == ColorTransformSource::Local && !HasFlags(PViewFlag::Eavesdropper)) {
            return m_LocalColorTransforms;
        } else {
            return m_EffectiveColorTransforms;
        }
    }

    void    SetLocalColorTransform(PViewFlag channel, ColorTransformMember member, const PColorTransform& transform);
    void    BindColorTransforms(const Ptr<ColorTransforms>& parent, PViewFlags affected);
    void    SetColorTransformSource(ColorTransformSource source, Ptr<ColorTransforms> transforms);
    void    BeginComposingColorTransforms();
    void    UpdateComposedColorTransforms(const Ptr<ColorTransforms>& parent, PViewFlags affected, bool sourceChanged);
    void    PropagateColorTransforms(PViewFlags changed, bool sourceChanged);

    void HandleAddedToParent(Ptr<PView> parent, size_t index);
    void HandleRemovedFromParent(Ptr<PView> parent);

    void HandlePreAttachToScreen(PApplication* app);
    void HandleAttachedToScreen(PApplication* app);
    void HandleDetachedFromScreen();
    void NotifyStyleScreenAttachmentChanged(bool attached);

    void HandlePaint(const PRect& updateRect);
    PBrushData GetServerBrushData(const PBrush& brush) const;
    void FillTextBackground(const PRect& rect, const PBrush& backgroundBrush);
    
    void SetServerHandle(PViewID handle) { m_ServerHandle = handle; }
        
    void UpdateRingSize();

    void SetVScrollBar(PScrollBar* scrollBar);
    void SetHScrollBar(PScrollBar* scrollBar);

    void SetFrameInternal(const PRect& frame, bool notifyServer);

    enum class UpdatePositionNotifyServer { Never, Always, IfChanged };
    using PointerEventPath = std::vector<Ptr<PView>>;
    using PointerEventPathSpan = std::span<const Ptr<PView>>;

    void UpdatePosition(UpdatePositionNotifyServer notifyMode);

    Ptr<PView>          FindPointerTarget(const PPoint& position);
    PointerEventPath    BuildPointerEventPath();

    static void DispatchPointerBoundaryEvents(const PPointerEvent& pointerEvent, PointerEventPathSpan previousPath, PointerEventPathSpan targetPath);

    void HandlePointerDown(const PPointerEvent& pointerEvent, Ptr<PView> targetView);

    void    DispatchPointerEvent(const PPointerEvent& pointerEvent);
    void    DispatchPointerEvent(const PPointerEvent& pointerEvent, PointerEventPathSpan path, bool bubbles);

    void DispatchPointerEventPhase(PPointerEvent& pointerEvent, PEventPhase phase);
    void DispatchPointerDown(PPointerID pointerID, const PPointerEvent& pointerEvent, PEventPhase phase);
    void DispatchPointerUp(PPointerID pointerID, const PPointerEvent& pointerEvent, PEventPhase phase);
    void DispatchPointerMove(PPointerID pointerID, const PPointerEvent& pointerEvent, PEventPhase phase);
    void DispatchPointerWheel(PPointerID pointerID, PPointerEvent& pointerEvent, PEventPhase phase);
    void DispatchPointerCancel(PPointerID pointerID, const PPointerEvent& pointerEvent, PEventPhase phase);
    void DispatchPointerLongPress(PPointerID pointerID, const PPointerEvent& pointerEvent, PEventPhase phase);
    void DispatchPointerTap(PPointerID pointerID, const PPointerEvent& pointerEvent, PEventPhase phase);
    void DispatchPointerEnter(PPointerID pointerID, const PPointerEvent& pointerEvent, PEventPhase phase);
    void DispatchPointerLeave(PPointerID pointerID, const PPointerEvent& pointerEvent, PEventPhase phase);
    void DispatchPointerOver(PPointerID pointerID, const PPointerEvent& pointerEvent, PEventPhase phase);
    void DispatchPointerOut(PPointerID pointerID, const PPointerEvent& pointerEvent, PEventPhase phase);
    void HandleKeyboardEvent(const PKeyEvent& keyEvent, const PString& text);
    void DispatchKeyDown(PKeyCodes keyCode, const PString& text, const PKeyEvent& motionEvent);
    void DispatchKeyUp(PKeyCodes keyCode, const PString& text, const PKeyEvent& motionEvent);


    void HandleFrameChanged(const PRect& frame);
    void HandleScreenPositionChanged(const PPoint& screenPosition);

    static uint32_t s_InstanceCount;

    PViewID             m_ServerHandle = INVALID_HANDLE;
    
    Ptr<PLayoutNode>    m_LayoutNode;
    
    PRect               m_Borders = PRect(0.0f, 0.0f, 0.0f, 0.0f);
    float               m_Wheight = 1.0f;
    PDrawingMode        m_DrawingMode = PDrawingMode::Copy;
    PAlignment          m_HAlign = PAlignment::Center;
    PAlignment          m_VAlign = PAlignment::Center;

    ColorTransformSource m_ColorTransformSource = ColorTransformSource::Local;

    PPoint              m_LocalPrefSize[int(PPrefSizeType::Count)];
    PPoint              m_PreferredSizes[int(PPrefSizeType::Count)];

    float               m_WidthOverride[int(PPrefSizeType::Count)]  = {0.0f, 0.0f};
    float               m_HeightOverride[int(PPrefSizeType::Count)] = {0.0f, 0.0f};
    
    PSizeOverride       m_WidthOverrideType[int(PPrefSizeType::Count)]  = {PSizeOverride::None, PSizeOverride::None};
    PSizeOverride       m_HeightOverrideType[int(PPrefSizeType::Count)] = {PSizeOverride::None, PSizeOverride::None};

    PFocusKeyboardMode  m_FocusKeyboardMode = PFocusKeyboardMode::None;
    uint8_t             m_EventPhaseMask = PEventPhaseMask(PEventPhase::Target);
    bool                m_IsPrefSizeValid = false;
    bool                m_IsLayoutValid   = true;
    bool                m_IsLayoutPending = false;
    bool                m_IsBitmapRoot          = false;
    bool                m_ServerCreationFailed  = false;
    bool                m_SyncOnNextPaint   = false;
    
    PView*              m_WidthRing  = nullptr;
    PView*              m_HeightRing = nullptr;
    
    PPoint              m_PositionOffset; // Offset relative to first parent that is not client only.
    int                 m_BeginPainCount = 0;

    PScrollBar*         m_HScrollBar = nullptr;
    PScrollBar*         m_VScrollBar = nullptr;

    Ptr<ColorTransforms>    m_LocalColorTransforms;
    Ptr<ColorTransforms>    m_EffectiveColorTransforms;

    PBrush              m_BackgroundBrush;
    PBrush              m_DrawingBrush;
    Ptr<const PRegion>  m_DrawingRegion;
    Ptr<const PRegion>  m_ShapeRegion;
    PPoint              m_BackgroundBrushOrigin;
    PPoint              m_DrawingBrushOrigin;

    Ptr<const PFont> m_Font = GetInitialFont();
};
