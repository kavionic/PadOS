// This file is part of PadOS.
//
// Copyright (c) 2020-2025 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////
// Created: 29.08.2020 00:30

#include <algorithm>
#include <cmath>

#include <GUI/Style/GUIStyle.h>
#include <GUI/ViewFactory.h>
#include <GUI/Widgets/ScrollBar.h>
#include <GUI/Widgets/ScrollView.h>
#include <GUI/Widgets/ScrollableView.h>
#include <System/ExceptionHandling.h>

class PXMLScrollContentView : public PScrollableView
{
public:
    PXMLScrollContentView()
    {
        OnStyleChanged();
    }

    virtual void OnStyleChanged() override
    {
        PScrollableView::OnStyleChanged();
        SetBackgroundBrush(PGUIColorID::Background);
    }
};

static constexpr float SCROLL_VIEW_WHEEL_SCROLL_STEP = 32.0f;


///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PScrollView::PScrollView(const PString& name, PViewFlags flags) : PView(name, flags | PViewFlag::WillDraw)
{
    EnableEventPhase(PEventPhase::Capture, true);
    EnableEventPhase(PEventPhase::Bubble, true);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PScrollView::PScrollView(PViewFactoryContext& context, const pugi::xml_node& xmlData) : PView(context, xmlData)
{
    MergeFlags(PViewFlag::WillDraw);
    SetScrollBarMode(POrientation::Horizontal, context.GetAttribute(xmlData, "horizontal_scrollbar", PScrollBarMode::None));
    SetScrollBarMode(POrientation::Vertical, context.GetAttribute(xmlData, "vertical_scrollbar", PScrollBarMode::None));
    EnableEventPhase(PEventPhase::Capture, true);
    EnableEventPhase(PEventPhase::Bubble, true);

    for (pugi::xml_node childNode = xmlData.first_child(); childNode; childNode = childNode.next_sibling())
    {
        if (strcmp(childNode.name(), "_ScrollContent") == 0)
        {
            Ptr<PView> contentView;
            if (childNode.first_child())
            {
                contentView = PViewFactory::Get().CreateView(context, nullptr, childNode);
                if (contentView != nullptr)
                {
                    Ptr<PScrollableView> scrollableView = ptr_new<PXMLScrollContentView>();

                    scrollableView->SetHAlignment(PAlignment::Stretch);
                    scrollableView->SetVAlignment(PAlignment::Stretch);

                    if (contentView->GetLayoutNode() == nullptr) {
                        contentView->SetLayoutNode(ptr_new<PLayoutNode>());
                    }
                    scrollableView->MergeFlags(PViewFlag::WillDraw);
                    contentView->MergeFlags(PViewFlag::WillDraw);

                    scrollableView->SetContentView(contentView);
                    SetScrolledView(scrollableView);
                    break;
                }
            }
        }
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PScrollView::SetScrollBarMode(POrientation orientation, PScrollBarMode mode)
{
    ScrollBarState& state = m_ScrollBars[std::to_underlying(orientation)];
    if (state.Mode != mode)
    {
        state.Mode = mode;
        if (mode != PScrollBarMode::Auto) {
            SetScrollBarPresent(orientation, mode != PScrollBarMode::None);
        }
        InvalidateLayout();
        PreferredSizeChanged();
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PScrollView::SetScrollBarSteps(const PPoint& steps)
{
    if (m_ScrollBarSteps != steps)
    {
        m_ScrollBarSteps = steps;
        for (POrientation orientation : {POrientation::Horizontal, POrientation::Vertical})
        {
            const ScrollBarState& state = m_ScrollBars[std::to_underlying(orientation)];
            if (state.ScrollBar != nullptr)
            {
                float   smallStep;
                float   bigStep;
                state.ScrollBar->GetSteps(&smallStep, &bigStep);
                state.ScrollBar->SetSteps((orientation == POrientation::Horizontal) ? steps.x : steps.y, bigStep);
            }
        }
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PScrollView::SetScrollBarsEnabled(bool enabled)
{
    m_ScrollBarsEnabled = enabled;
    for (const ScrollBarState& state : m_ScrollBars)
    {
        if (state.ScrollBar != nullptr) {
            state.ScrollBar->SetEnable(enabled);
        }
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PScrollView::OnLayoutChanged()
{
    // Child attachment can synchronously re-enter layout.
    if (m_IsUpdatingLayout) {
        return;
    }
    m_IsUpdatingLayout = true;
    PScopeExit finish([this] { m_IsUpdatingLayout = false; });

    Ptr<PView>      clientView  = GetScrolledView();
    const PPoint    contentSize = (clientView != nullptr) ? clientView->GetContentSize() : PPoint();
    const PRect     borders     = (clientView != nullptr) ? clientView->GetBorders() : PRect();
    PRect           clientFrame = LayoutScrollBars(contentSize, borders);
    clientFrame.Resize(borders.left, borders.top, -borders.right, -borders.bottom);
    clientFrame.right = std::max(clientFrame.left, clientFrame.right);
    clientFrame.bottom = std::max(clientFrame.top, clientFrame.bottom);
    if (clientView != nullptr && clientView->GetFrame() != clientFrame) {
        clientView->SetFrame(clientFrame);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PScrollView::OnPointerDown(PPointerID pointerID, const PPoint& position, const PPointerEvent& event, PEventPhase phase)
{
    if (phase == PEventPhase::Capture)
    {
        BeginPointerScrollTracking(pointerID, position);
        return;
    }
    if (phase != PEventPhase::Target) {
        return;
    }
    if (!BeginPointerScrollTracking(pointerID, position)) {
        return;
    }
    if (!SetPointerCapture(pointerID))
    {
        EndPointerScrollTracking(pointerID);
        return;
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PScrollView::OnPointerUp(PPointerID pointerID, const PPoint& position, const PPointerEvent& event, PEventPhase phase)
{
    if (phase != PEventPhase::Target && phase != PEventPhase::Capture) {
        return;
    }
    EndPointerScrollTracking(pointerID);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PScrollView::OnPointerMove(PPointerID pointerID, const PPoint& position, const PPointerEvent& event, PEventPhase phase)
{
    if (phase == PEventPhase::Capture)
    {
        if (pointerID == m_HitPointerID && !HasPointerCapture(pointerID) && ShouldCaptureScroll(position)) {
            SetPointerCapture(pointerID);
        }
        return;
    }
    if (phase != PEventPhase::Target) {
        return;
    }
    if (pointerID != m_HitPointerID) {
        return;
    }
    SwipeMove(position);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PPoint PScrollView::OnPointerWheel(PPointerID pointerID, const PPoint& position, const PPointerEvent& event, PEventPhase phase)
{
    if (phase == PEventPhase::Capture) {
        return event.WheelDelta;
    }

    PPoint scrollDelta;
    if (event.WheelDelta.x == 0.0f && event.WheelDelta.y != 0.0f && !CanScrollVertically())
    {
        scrollDelta.x = event.WheelDelta.y * SCROLL_VIEW_WHEEL_SCROLL_STEP;
    }
    else
    {
        if (CanScrollHorizontally()) {
            scrollDelta.x = event.WheelDelta.x * SCROLL_VIEW_WHEEL_SCROLL_STEP;
        }
        if (CanScrollVertically()) {
            scrollDelta.y = event.WheelDelta.y * SCROLL_VIEW_WHEEL_SCROLL_STEP;
        }
    }
    if (scrollDelta.x == 0.0f && scrollDelta.y == 0.0f) {
        return event.WheelDelta;
    }

    const PPoint consumedScrollDelta = ScrollScrolledViewBy(scrollDelta);
    PPoint remainingWheelDelta = event.WheelDelta;
    if (scrollDelta.x != 0.0f) {
        remainingWheelDelta.x -= consumedScrollDelta.x / SCROLL_VIEW_WHEEL_SCROLL_STEP;
    }
    if (scrollDelta.y != 0.0f) {
        remainingWheelDelta.y -= consumedScrollDelta.y / SCROLL_VIEW_WHEEL_SCROLL_STEP;
    }
    return remainingWheelDelta;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PScrollView::OnPointerCancel(PPointerID pointerID, const PPoint& position, const PPointerEvent& event, PEventPhase phase)
{
    if (phase == PEventPhase::Target || phase == PEventPhase::Capture) {
        EndPointerScrollTracking(pointerID);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PScrollView::OnPointerCaptureLost(PPointerID pointerID, PPointerCaptureLostReason reason)
{
    // PointerUp and PointerCancel stop tracking before capture is released.
    // A remaining match is an interrupted gesture that cannot receive more input.
    EndPointerScrollTracking(pointerID);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PScrollView::CalculatePreferredSize(PPoint* minSize, PPoint* maxSize, bool includeWidth, bool includeHeight)
{
    Ptr<PView> clientView = GetScrolledView();
    if (clientView != nullptr)
    {
        *minSize = clientView->GetPreferredSize(PPrefSizeType::Smallest);
        *maxSize = clientView->GetPreferredSize(PPrefSizeType::Greatest);
        const PRect  clientBorders = clientView->GetBorders();
        const PPoint borderSize(clientBorders.left + clientBorders.right, clientBorders.top + clientBorders.bottom);

        *minSize += borderSize;
        *maxSize += borderSize;
    }
    else
    {
        PView::CalculatePreferredSize(minSize, maxSize, includeWidth, includeHeight);
    }
    PPoint reservedSize;
    for (POrientation orientation : {POrientation::Horizontal, POrientation::Vertical})
    {
        const ScrollBarState& state = m_ScrollBars[std::to_underlying(orientation)];
        if (state.ScrollBar != nullptr && (state.Mode == PScrollBarMode::AutoReserve || state.Mode == PScrollBarMode::Always))
        {
            if (orientation == POrientation::Horizontal) {
                reservedSize.y = GetScrollBarThickness(orientation);
            } else {
                reservedSize.x = GetScrollBarThickness(orientation);
            }
        }
    }
    *minSize += reservedSize;
    *maxSize += reservedSize;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

Ptr<PView> PScrollView::SetScrolledView(Ptr<PView> view)
{
    Ptr<PView> prevClient = GetScrolledView();
    if (prevClient == view) {
        return prevClient;
    }
    if (prevClient != nullptr) {
        prevClient->SignalContentSizeChanged.Disconnect(this, &PScrollView::SlotContentSizeChanged);
    }
    for (const ScrollBarState& state : m_ScrollBars)
    {
        if (state.ScrollBar != nullptr) {
            state.ScrollBar->SetScrollTarget(nullptr);
        }
    }
    PViewScroller::SetScrolledView(view);
    if (view != nullptr)
    {
        view->SignalContentSizeChanged.Connect(this, &PScrollView::SlotContentSizeChanged);
        for (const ScrollBarState& state : m_ScrollBars)
        {
            if (state.ScrollBar != nullptr) {
                state.ScrollBar->SetScrollTarget(view);
            }
        }
        AddChild(view);
    }
    InvalidateLayout();
    PreferredSizeChanged();
    return prevClient;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PRect PScrollView::LayoutScrollBars(const PPoint& contentSize, const PRect& borders)
{
    const PRect             bounds              = GetBounds();
    const PScrollBarMode    horizontalMode      = GetScrollBarMode(POrientation::Horizontal);
    const PScrollBarMode    verticalMode        = GetScrollBarMode(POrientation::Vertical);
    bool                    horizontal          = horizontalMode == PScrollBarMode::AutoReserve || horizontalMode == PScrollBarMode::Always;
    bool                    vertical            = verticalMode == PScrollBarMode::AutoReserve || verticalMode == PScrollBarMode::Always;
    float                   horizontalHeight    = 0.0f;
    float                   verticalWidth       = 0.0f;
    if (horizontal)
    {
        SetScrollBarPresent(POrientation::Horizontal, true);
        horizontalHeight = GetScrollBarThickness(POrientation::Horizontal);
    }
    if (vertical)
    {
        SetScrollBarPresent(POrientation::Vertical, true);
        verticalWidth = GetScrollBarThickness(POrientation::Vertical);
    }
    const PPoint availableSize(bounds.Width() - borders.left - borders.right, bounds.Height() - borders.top - borders.bottom);
    // Adding either scrollbar can make the other axis overflow.
    for (size_t pass = 0; pass < 2; ++pass)
    {
        if (!horizontal && horizontalMode == PScrollBarMode::Auto && contentSize.x > std::max(0.0f, availableSize.x - verticalWidth))
        {
            horizontal = true;
            SetScrollBarPresent(POrientation::Horizontal, true);
            horizontalHeight = GetScrollBarThickness(POrientation::Horizontal);
        }
        if (!vertical && verticalMode == PScrollBarMode::Auto && contentSize.y > std::max(0.0f, availableSize.y - horizontalHeight))
        {
            vertical = true;
            SetScrollBarPresent(POrientation::Vertical, true);
            verticalWidth = GetScrollBarThickness(POrientation::Vertical);
        }
    }
    if (!horizontal) {
        SetScrollBarPresent(POrientation::Horizontal, false);
    }
    if (!vertical) {
        SetScrollBarPresent(POrientation::Vertical, false);
    }
    const PRect viewport(bounds.left, bounds.top, std::max(bounds.left, bounds.right - verticalWidth), std::max(bounds.top, bounds.bottom - horizontalHeight));
    LayoutScrollBar(
        POrientation::Horizontal,
        PRect(bounds.left, viewport.bottom, viewport.right, bounds.bottom),
        contentSize.x,
        std::max(0.0f, viewport.Width() - borders.left - borders.right));
    LayoutScrollBar(
        POrientation::Vertical,
        PRect(viewport.right, bounds.top, bounds.right, viewport.bottom),
        contentSize.y,
        std::max(0.0f, viewport.Height() - borders.top - borders.bottom));
    return viewport;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PScrollView::SetScrollBarPresent(POrientation orientation, bool present)
{
    ScrollBarState& state = m_ScrollBars[std::to_underlying(orientation)];
    if (present && state.ScrollBar == nullptr)
    {
        const PString name = (orientation == POrientation::Horizontal) ? "horizontal_scroll" : "vertical_scroll";
        state.ScrollBar = ptr_new<PScrollBar>(name, 0.0f, 0.0f, orientation);
        state.Visible = true;
        state.ScrollBar->SetEnable(m_ScrollBarsEnabled);
        state.ScrollBar->SetScrollTarget(GetScrolledView());
        AddChild(state.ScrollBar);
        PreferredSizeChanged();
        InvalidateLayout();
    }
    else if (!present && state.ScrollBar != nullptr)
    {
        state.ScrollBar->SetScrollTarget(nullptr);
        RemoveChild(state.ScrollBar);
        state.ScrollBar = nullptr;
        PreferredSizeChanged();
        InvalidateLayout();
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

float PScrollView::GetScrollBarThickness(POrientation orientation) const
{
    const PPoint size = m_ScrollBars[std::to_underlying(orientation)].ScrollBar->GetPreferredSize(PPrefSizeType::Smallest);
    return (orientation == POrientation::Horizontal) ? size.y : size.x;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PScrollView::LayoutScrollBar(POrientation orientation, const PRect& frame, float contentSize, float viewportSize)
{
    ScrollBarState& state = m_ScrollBars[std::to_underlying(orientation)];
    if (state.ScrollBar != nullptr)
    {
        const bool visible = state.Mode == PScrollBarMode::Always || contentSize > viewportSize;
        if (state.Visible != visible)
        {
            state.Visible = visible;
            state.ScrollBar->Show(visible);
        }
        if (state.ScrollBar->GetFrame() != frame) {
            state.ScrollBar->SetFrame(frame);
        }
        state.ScrollBar->SetMinMax(0.0f, std::max(0.0f, contentSize - viewportSize));
        state.ScrollBar->SetProportion((contentSize > 0.0f) ? std::min(1.0f, viewportSize / contentSize) : 1.0f);
        state.ScrollBar->SetSteps((orientation == POrientation::Horizontal) ? m_ScrollBarSteps.x : m_ScrollBarSteps.y, viewportSize * 0.9f);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PScrollView::SlotContentSizeChanged()
{
    InvalidateLayout();
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

bool PScrollView::CanScrollHorizontally() const
{
    Ptr<PView> clientView = GetScrolledView();
    if (clientView == nullptr) {
        return false;
    }
    return clientView->GetContentSize().x > clientView->GetBounds().Width();
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

bool PScrollView::CanScrollVertically() const
{
    Ptr<PView> clientView = GetScrolledView();
    if (clientView == nullptr) {
        return false;
    }
    return clientView->GetContentSize().y > clientView->GetBounds().Height();
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

bool PScrollView::ShouldCaptureScroll(const PPoint& position) const
{
    const bool canScrollHorizontally = CanScrollHorizontally();
    const bool canScrollVertically = CanScrollVertically();
    if (!canScrollHorizontally && !canScrollVertically) {
        return false;
    }

    const PPoint delta = position - m_HitPos;
    const float absoluteX = std::abs(delta.x);
    const float absoluteY = std::abs(delta.y);
    const float threshold = GetStartScrollThreshold();

    const bool horizontalIntent = canScrollHorizontally && absoluteX >= threshold && (!canScrollVertically || absoluteX >= absoluteY);
    const bool verticalIntent = canScrollVertically && absoluteY >= threshold && (!canScrollHorizontally || absoluteY > absoluteX);

    return horizontalIntent || verticalIntent;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

bool PScrollView::BeginPointerScrollTracking(PPointerID pointerID, const PPoint& position)
{
    Ptr<PView> clientView = GetScrolledView();
    if (clientView == nullptr || !clientView->GetFrame().DoIntersect(position)) {
        return false;
    }
    if (m_HitPointerID != PInvalidPointerID) {
        return pointerID == m_HitPointerID;
    }
    if (!CanScrollHorizontally() && !CanScrollVertically()) {
        return false;
    }
    m_HitPointerID = pointerID;
    m_HitPos = position;

    BeginSwipe(position);
    return true;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PScrollView::EndPointerScrollTracking(PPointerID pointerID)
{
    if (pointerID == m_HitPointerID)
    {
        m_HitPointerID = PInvalidPointerID;
        EndSwipe();
    }
}
