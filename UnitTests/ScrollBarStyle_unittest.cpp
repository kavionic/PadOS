// This file is part of PadOS.
//
// Copyright (c) 2026 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////


#include <vector>

#include <gtest/gtest.h>

#include <GUI/Style/ScrollBarStyleData.h>
#include <GUI/Style/ViewRendererScrollBar.h>
#include <GUI/Style/ViewStyleScrollBar.h>
#include <GUI/Styles/Default/ViewRendererScrollBarDefault.h>
#include <GUI/Styles/DefaultGUIStyle.h>
#include <GUI/Styles/SkinnableGUIStyle.h>
#include <GUI/Widgets/ScrollBar.h>
#include <Storage/Path.h>
#include <Storage/StandardPaths.h>
#include <System/ExceptionHandling.h>

#include "GUITest.h"
#include "ViewRendererTest.h"

TEST(ScrollBarStyle, PreferredSizeUsesTheOrientation)
{
    RunGUITest([](PApplication&)
    {
        const PDefaultGUIStyle style;
        Ptr<PViewRendererTestView> target = ptr_new<PViewRendererTestView>("scrollbar_style_target");
        PScrollBarStyleData& data = target->GetScrollBarStyleData();
        PViewRendererTestBinding<PViewRendererScrollBar> renderer(*target, style, PGUIComponentID::ScrollBar);
        PPoint minimumSize;
        PPoint maximumSize;
        renderer->GetPreferredSize(*target, &minimumSize, &maximumSize, renderer.GetContext());
        EXPECT_EQ(minimumSize, PPoint(16.0f, 0.0f));
        EXPECT_EQ(maximumSize, PPoint(16.0f, COORD_MAX));
        data.Orientation = POrientation::Horizontal;
        renderer->GetPreferredSize(*target, &minimumSize, &maximumSize, renderer.GetContext());
        EXPECT_EQ(minimumSize, PPoint(0.0f, 16.0f));
        EXPECT_EQ(maximumSize, PPoint(COORD_MAX, 16.0f));
    });
}

TEST(ScrollBarStyle, DragMappingMatchesMinimumKnobGeometry)
{
    RunGUITest([](PApplication&)
    {
        const PDefaultGUIStyle style;
        Ptr<PViewRendererTestView> target = ptr_new<PViewRendererTestView>("scrollbar_style_target");
        for (POrientation orientation : {POrientation::Horizontal, POrientation::Vertical})
        {
            const bool isHorizontal = orientation == POrientation::Horizontal;
            target->SetFrame(isHorizontal ? PRect(0.0f, 0.0f, 200.0f, 16.0f) : PRect(0.0f, 0.0f, 16.0f, 200.0f));
            PScrollBarStyleData& data = target->GetScrollBarStyleData();
            PViewRendererTestBinding<PViewRendererScrollBar> renderer(*target, style, PGUIComponentID::ScrollBar);
            data.Orientation = orientation;
            data.Proportion = 0.001f;
            for (float value : {0.0f, 0.25f, 0.5f, 0.75f, 1.0f})
            {
                data.Value = value;
                const PPoint position = renderer->GetValuePosition(*target, value, renderer.GetContext());
                EXPECT_NEAR(renderer->GetValueFromPosition(*target, position, renderer.GetContext()), value, 0.00001f);
                EXPECT_EQ(renderer->HitTest(*target, position, renderer.GetContext()), PScrollBarPart::Knob);
            }
            const PPoint minimumPosition = renderer->GetValuePosition(*target, 0.0f, renderer.GetContext());
            const PPoint maximumPosition = renderer->GetValuePosition(*target, 1.0f, renderer.GetContext());
            EXPECT_EQ(renderer->GetValueFromPosition(*target, minimumPosition - PPoint(50.0f, 50.0f), renderer.GetContext()), 0.0f);
            EXPECT_EQ(renderer->GetValueFromPosition(*target, maximumPosition + PPoint(50.0f, 50.0f), renderer.GetContext()), 1.0f);

            data.Value = 0.5f;
            EXPECT_EQ(renderer->HitTest(*target, minimumPosition + PPoint(1.0f, 1.0f), renderer.GetContext()), PScrollBarPart::PageDecrement);
            EXPECT_EQ(renderer->HitTest(*target, maximumPosition + PPoint(1.0f, 1.0f), renderer.GetContext()), PScrollBarPart::PageIncrement);
        }
    });
}

TEST(ScrollBarStyle, ValueMappingUsesKnobCenters)
{
    RunGUITest([](PApplication&)
    {
        const PDefaultGUIStyle style;
        Ptr<PViewRendererTestView> target = ptr_new<PViewRendererTestView>("scrollbar_style_target");
        for (POrientation orientation : {POrientation::Horizontal, POrientation::Vertical})
        {
            const bool isHorizontal = orientation == POrientation::Horizontal;
            target->SetFrame(isHorizontal ? PRect(0.0f, 0.0f, 200.0f, 16.0f) : PRect(0.0f, 0.0f, 16.0f, 200.0f));
            const PPoint trackCenter = isHorizontal ? PPoint(100.0f, 8.0f) : PPoint(8.0f, 100.0f);
            PScrollBarStyleData& data = target->GetScrollBarStyleData();
            PViewRendererTestBinding<PViewRendererScrollBar> renderer(*target, style, PGUIComponentID::ScrollBar);
            data.Orientation = orientation;
            data.Value = 0.25f;
            for (float proportion : {0.001f, 0.25f, 0.75f})
            {
                data.Proportion = proportion;
                EXPECT_EQ(renderer->GetValuePosition(*target, 0.5f, renderer.GetContext()), trackCenter);
                EXPECT_FLOAT_EQ(renderer->GetValueFromPosition(*target, trackCenter, renderer.GetContext()), 0.5f);
            }
        }
    });
}

TEST(ScrollBarStyle, HitTestingDistinguishesArrowsAndHandlesShortFrames)
{
    RunGUITest([](PApplication&)
    {
        const PDefaultGUIStyle style;
        Ptr<PViewRendererTestView> target = ptr_new<PViewRendererTestView>("scrollbar_style_target");
        for (POrientation orientation : {POrientation::Horizontal, POrientation::Vertical})
        {
            const bool isHorizontal = orientation == POrientation::Horizontal;
            PScrollBarStyleData& data = target->GetScrollBarStyleData();
            PViewRendererTestBinding<PViewRendererScrollBar> renderer(*target, style, PGUIComponentID::ScrollBar);
            data.Orientation = orientation;
            target->SetFrame(isHorizontal ? PRect(0.0f, 0.0f, 200.0f, 16.0f) : PRect(0.0f, 0.0f, 16.0f, 200.0f));
            struct ArrowHit
            {
                float Position;
                PScrollBarPart Part;
            };
            const ArrowHit arrows[] =
            {
                {6.0f, PScrollBarPart::DecrementStart},
                {18.0f, PScrollBarPart::IncrementStart},
                {182.0f, PScrollBarPart::DecrementEnd},
                {194.0f, PScrollBarPart::IncrementEnd}
            };
            for (const ArrowHit& arrow : arrows)
            {
                const PPoint position = isHorizontal ? PPoint(arrow.Position, 8.0f) : PPoint(8.0f, arrow.Position);
                EXPECT_EQ(renderer->HitTest(*target, position, renderer.GetContext()), arrow.Part);
            }
            data.IsEnabled = false;
            EXPECT_EQ(renderer->HitTest(*target, PPoint(6.0f, 6.0f), renderer.GetContext()), PScrollBarPart::None);
            data.IsEnabled = true;
            target->SetFrame(isHorizontal ? PRect(0.0f, 0.0f, 10.0f, 16.0f) : PRect(0.0f, 0.0f, 16.0f, 10.0f));
            const PPoint startPosition = isHorizontal ? PPoint(2.0f, 8.0f) : PPoint(8.0f, 2.0f);
            const PPoint endPosition(8.0f, 8.0f);
            EXPECT_EQ(renderer->HitTest(*target, startPosition, renderer.GetContext()), PScrollBarPart::DecrementStart);
            EXPECT_EQ(renderer->HitTest(*target, endPosition, renderer.GetContext()), PScrollBarPart::IncrementEnd);
            target->SetFrame(PRect());
            EXPECT_EQ(renderer->HitTest(*target, PPoint(), renderer.GetContext()), PScrollBarPart::None);
            EXPECT_FLOAT_EQ(renderer->GetValueFromPosition(*target, PPoint(50.0f, 50.0f), renderer.GetContext()), data.Value);
        }
    });
}

TEST(ScrollBarStyle, FullKnobsHaveNoDragTravel)
{
    RunGUITest([](PApplication&)
    {
        const PDefaultGUIStyle style;
        Ptr<PViewRendererTestView> target = ptr_new<PViewRendererTestView>("scrollbar_style_target");
        target->SetFrame(PRect(0.0f, 0.0f, 16.0f, 200.0f));
        PScrollBarStyleData& data = target->GetScrollBarStyleData();
        PViewRendererTestBinding<PViewRendererScrollBar> renderer(*target, style, PGUIComponentID::ScrollBar);
        data.Value = 0.5f;
        data.Proportion = 1.0f;
        EXPECT_EQ(renderer->GetValuePosition(*target, 0.0f, renderer.GetContext()), renderer->GetValuePosition(*target, 1.0f, renderer.GetContext()));
        EXPECT_FLOAT_EQ(renderer->GetValueFromPosition(*target, PPoint(0.0f, 200.0f), renderer.GetContext()), data.Value);
        data.Proportion = 0.1f;
        data.HasRange = false;
        EXPECT_EQ(renderer->GetValuePosition(*target, 0.0f, renderer.GetContext()), renderer->GetValuePosition(*target, 1.0f, renderer.GetContext()));
        EXPECT_FLOAT_EQ(renderer->GetValueFromPosition(*target, PPoint(0.0f, 200.0f), renderer.GetContext()), data.Value);
    });
}

TEST(ScrollBarStyle, DetachedScrollBarsUseTheApplicationStyleWithoutCapturingInput)
{
    RunGUITest([](PApplication& application)
    {
        Ptr<PScrollBar> scrollBar = ptr_new<PScrollBar>("scrollbar", 10.0f, 30.0f);
        scrollBar->SetFrame(PRect(0.0f, 0.0f, 16.0f, 200.0f));
        scrollBar->SetValue(20.0f);
        scrollBar->SetProportion(0.25f);
        scrollBar->OnStyleChanged();
        EXPECT_EQ(scrollBar->GetStyle(), application.GetGUIStyle());
        EXPECT_GT(scrollBar->GetPreferredSize(PPrefSizeType::Smallest).x, 0.0f);
        EXPECT_FLOAT_EQ(scrollBar->GetPreferredSize(PPrefSizeType::Smallest).y, 0.0f);
        EXPECT_FLOAT_EQ(scrollBar->GetValue(), 20.0f);
        EXPECT_FLOAT_EQ(scrollBar->GetProportion(), 0.25f);
        const PPointerEvent event;
        scrollBar->OnPointerDown(1, PPoint(8.0f, 6.0f), event, PEventPhase::Target);
        scrollBar->SlotTimerTick();
        scrollBar->OnPointerUp(1, PPoint(8.0f, 6.0f), event, PEventPhase::Target);
        EXPECT_FLOAT_EQ(scrollBar->GetValue(), 20.0f);
    });
}

struct PScrollBarHoverTestState : PtrTarget
{
    PScrollBarPart HoveredPart = PScrollBarPart::None;
};

class PScrollBarHoverTestRenderer : public PViewRendererScrollBarDefault
{
public:
    explicit PScrollBarHoverTestRenderer(Ptr<PScrollBarHoverTestState> state) : m_State(std::move(state)) {}

    virtual void PropertyChanged(PView& target, PScrollBarProperties properties, PtrTarget* context) const override
    {
        m_State->HoveredPart = dynamic_cast<const PViewStyleScrollBar&>(target).GetScrollBarStyleData().HoveredPart;
        PViewRendererScrollBarDefault::PropertyChanged(target, properties, context);
    }

private:
    const Ptr<PScrollBarHoverTestState> m_State;
};

class PScrollBarHoverTestStyle : public PDefaultGUIStyle
{
public:
    PScrollBarHoverTestStyle() : m_State(ptr_new<PScrollBarHoverTestState>())
    {
        SetRenderer(PGUIComponentID::ScrollBar, ptr_new<PScrollBarHoverTestRenderer>(m_State));
    }

    PScrollBarPart GetHoveredPart() const { return m_State->HoveredPart; }

private:
    const Ptr<PScrollBarHoverTestState> m_State;
};

TEST(ScrollBarStyle, HoverTracksPartsAndIgnoresTouchAndBubblingEvents)
{
    RunGUITest([](PApplication& application)
    {
        Ptr<PScrollBarHoverTestStyle> style = ptr_new<PScrollBarHoverTestStyle>();
        application.SetGUIStyle(style);
        Ptr<PScrollBar> scrollBar = ptr_new<PScrollBar>("hover_scrollbar", 0.0f, 100.0f, POrientation::Horizontal);
        scrollBar->SetFrame(PRect::FromSize(200, 16));
        PPointerEvent event;
        event.SupportsHover = true;
        scrollBar->OnPointerOver(1, PPoint(6, 8), event, PEventPhase::Target);
        EXPECT_EQ(style->GetHoveredPart(), PScrollBarPart::DecrementStart);
        scrollBar->OnPointerMove(1, PPoint(194, 8), event, PEventPhase::Target);
        EXPECT_EQ(style->GetHoveredPart(), PScrollBarPart::IncrementEnd);
        scrollBar->OnPointerOut(1, PPoint(201, 8), event, PEventPhase::Target);
        EXPECT_EQ(style->GetHoveredPart(), PScrollBarPart::None);
        event.SupportsHover = false;
        scrollBar->OnPointerOver(1, PPoint(6, 8), event, PEventPhase::Target);
        scrollBar->OnPointerMove(1, PPoint(194, 8), event, PEventPhase::Target);
        EXPECT_EQ(style->GetHoveredPart(), PScrollBarPart::None);
        event.SupportsHover = true;
        scrollBar->OnPointerOver(1, PPoint(6, 8), event, PEventPhase::Bubble);
        EXPECT_EQ(style->GetHoveredPart(), PScrollBarPart::None);
    });
}

TEST(ScrollBarStyle, SkinnedPartTransformsPreserveTheTrackBackground)
{
    RunGUITest([](PApplication& application)
    {
        const PPath directory(PStandardPaths::GetPath(PStandardPath::GUI, "Styles/Skinned/Normal"));
        const Ptr<const PSkinnableGUIStyle> style = ptr_new<PSkinnableGUIStyle>(directory, &application);
        application.SetGUIStyle(style);
        Ptr<PViewRendererTestView> target = ptr_new<PViewRendererTestView>("transformed_scrollbar", PViewFlag::WillDraw);
        target->SetFrame(PRect(0, 0, 200, 20));
        ASSERT_TRUE(application.AddHandler(target));
        PScopeExit removeTarget([&application, &target] { application.RemoveHandler(target); });
        PScrollBarStyleData& data = target->GetScrollBarStyleData();
        data.Orientation = POrientation::Horizontal;
        PViewRendererTestBinding<PViewRendererScrollBar> renderer(*target, *style, PGUIComponentID::ScrollBar);
        const PBrush track = target->GetBackgroundBrush();

        data.HoveredPart = PScrollBarPart::IncrementEnd;
        renderer->Paint(*target, target->GetBounds(), target->GetBounds(), renderer.GetContext());
        EXPECT_EQ(target->GetColorTransform(), style->GetColorTransform(PGUIColorTransformID::ForegroundHovered));
        EXPECT_EQ(target->GetDrawingBrushColorTransform(), style->GetColorTransform(PGUIColorTransformID::BackgroundHovered));
        EXPECT_EQ(target->GetBackgroundColorTransform(), PColorTransform::identity);
        EXPECT_EQ(target->GetBackgroundBrush(), track);

        data.HoveredPart = PScrollBarPart::PageIncrement;
        renderer->PropertyChanged(*target, PScrollBarProperty::Hovered, renderer.GetContext());
        EXPECT_EQ(target->GetBackgroundColorTransform(), style->GetColorTransform(PGUIColorTransformID::BackgroundHovered));
        renderer->Paint(*target, target->GetBounds(), target->GetBounds(), renderer.GetContext());
        EXPECT_EQ(target->GetColorTransform(), PColorTransform::identity);
        EXPECT_EQ(target->GetDrawingBrushColorTransform(), PColorTransform::identity);
        EXPECT_EQ(target->GetBackgroundBrush(), track);

        data.HoveredPart = PScrollBarPart::IncrementEnd;
        data.PressedPart = PScrollBarPart::IncrementEnd;
        renderer->Paint(*target, target->GetBounds(), target->GetBounds(), renderer.GetContext());
        EXPECT_EQ(target->GetColorTransform(), PColorTransform::identity);
        EXPECT_EQ(target->GetDrawingBrushColorTransform(), PColorTransform::identity);
        EXPECT_EQ(target->GetBackgroundColorTransform(), PColorTransform::identity);

        data.IsEnabled = false;
        renderer->PropertyChanged(*target, PScrollBarProperty::Enabled, renderer.GetContext());
        EXPECT_EQ(target->GetBackgroundColorTransform(), style->GetColorTransform(PGUIColorTransformID::BackgroundDisabled));
        renderer->Paint(*target, target->GetBounds(), target->GetBounds(), renderer.GetContext());
        EXPECT_EQ(target->GetColorTransform(), style->GetColorTransform(PGUIColorTransformID::ForegroundDisabled));
        EXPECT_EQ(target->GetDrawingBrushColorTransform(), style->GetColorTransform(PGUIColorTransformID::BackgroundDisabled));
        EXPECT_EQ(target->GetBackgroundBrush(), track);

        data.IsEnabled = true;
        data.HasRange = false;
        renderer->Paint(*target, target->GetBounds(), target->GetBounds(), renderer.GetContext());
        EXPECT_EQ(target->GetColorTransform(), style->GetColorTransform(PGUIColorTransformID::ForegroundDisabled));
        EXPECT_EQ(target->GetDrawingBrushColorTransform(), style->GetColorTransform(PGUIColorTransformID::BackgroundDisabled));
        EXPECT_EQ(target->GetBackgroundColorTransform(), style->GetColorTransform(PGUIColorTransformID::BackgroundDisabled));

        const PDefaultGUIStyle defaultStyle;
        PViewRendererTestBinding<PViewRendererScrollBar> defaultRenderer(*target, defaultStyle, PGUIComponentID::ScrollBar);
        EXPECT_EQ(target->GetColorTransform(), PColorTransform::identity);
        EXPECT_EQ(target->GetDrawingBrushColorTransform(), PColorTransform::identity);
        EXPECT_EQ(target->GetBackgroundColorTransform(), PColorTransform::identity);
    });
}

struct PScrollBarValueNotification
{
    float Value;
    bool Final;
};

TEST(ScrollBarStyle, ChangedValuesNotifyOnceAndIdenticalFeedbackDoesNotNotify)
{
    RunGUITest([](PApplication&)
    {
        Ptr<PScrollBar> scrollBar = ptr_new<PScrollBar>("value_scrollbar", 10.0f, 30.0f);
        std::vector<PScrollBarValueNotification> notifications;
        scrollBar->SignalValueChanged.Connect([&notifications, &scrollBar](float value, bool final, Ptr<PScrollBar> source)
        {
            EXPECT_EQ(source, scrollBar);
            notifications.push_back({value, final});
            source->SetValue(value);
        });

        scrollBar->SetValue(20.0f);
        ASSERT_EQ(notifications.size(), 1u);
        EXPECT_FLOAT_EQ(notifications[0].Value, 20.0f);
        EXPECT_TRUE(notifications[0].Final);
        scrollBar->SetValue(20.0f);
        EXPECT_EQ(notifications.size(), 1u);

        scrollBar->SetValue(12.0f);
        ASSERT_EQ(notifications.size(), 2u);
        EXPECT_FLOAT_EQ(notifications[1].Value, 12.0f);
        EXPECT_TRUE(notifications[1].Final);
    });
}

TEST(ScrollBarStyle, KnobDraggingNotifiesLiveChangesAndOneFinalValue)
{
    RunGUITest([](PApplication& application)
    {
        application.SetGUIStyle(ptr_new<PDefaultGUIStyle>());
        for (POrientation orientation : {POrientation::Horizontal, POrientation::Vertical})
        {
            const bool isHorizontal = orientation == POrientation::Horizontal;
            Ptr<PScrollBar> scrollBar = ptr_new<PScrollBar>("drag_scrollbar", 0.0f, 100.0f, orientation);
            scrollBar->SetFrame(isHorizontal ? PRect::FromSize(200.0f, 16.0f) : PRect::FromSize(16.0f, 200.0f));
            scrollBar->MoveTo(PApplication::GetScreenFrame().BottomRight());
            scrollBar->SetProportion(0.25f);
            scrollBar->SetValue(25.0f);
            ASSERT_TRUE(application.AddView(scrollBar, PViewDockType::RootLevelView));
            PScopeExit removeView([&application, &scrollBar] { application.RemoveView(scrollBar); });
            const PViewRendererScrollBar* renderer = scrollBar->GetRenderer();
            ASSERT_NE(renderer, nullptr);
            const PPoint start = renderer->GetValuePosition(*scrollBar, 0.25f, scrollBar->GetRendererContext());
            const PPoint finish = renderer->GetValuePosition(*scrollBar, 0.75f, scrollBar->GetRendererContext());
            std::vector<PScrollBarValueNotification> notifications;
            scrollBar->SignalValueChanged.Connect([&notifications, &scrollBar](float value, bool final, Ptr<PScrollBar> source)
            {
                EXPECT_EQ(source, scrollBar);
                notifications.push_back({value, final});
            });

            PPointerEvent mouse;
            mouse.PointerID = PMousePointerID;
            mouse.ToolType = PMotionToolType::Mouse;
            mouse.SupportsHover = true;
            mouse.Button = PMouseButton::Left;
            mouse.Buttons = GetPointerButtonMask(PMouseButton::Left);
            mouse.EventType = PPointerEventType::Down;
            mouse.ScreenPosition = scrollBar->ConvertToScreen(start);
            scrollBar->HandlePointerEvent(mouse);
            ASSERT_TRUE(scrollBar->HasPointerCapture(mouse.PointerID));
            EXPECT_TRUE(notifications.empty());

            mouse.EventType = PPointerEventType::Move;
            mouse.ScreenPosition = scrollBar->ConvertToScreen(finish);
            scrollBar->HandlePointerEvent(mouse);
            ASSERT_EQ(notifications.size(), 1u);
            EXPECT_FLOAT_EQ(notifications[0].Value, 75.0f);
            EXPECT_FALSE(notifications[0].Final);
            scrollBar->HandlePointerEvent(mouse);
            EXPECT_EQ(notifications.size(), 1u);

            mouse.EventType = PPointerEventType::Up;
            mouse.Buttons = PPointerButtonMaskNone;
            scrollBar->HandlePointerEvent(mouse);
            EXPECT_FALSE(scrollBar->HasPointerCapture(mouse.PointerID));
            ASSERT_EQ(notifications.size(), 2u);
            EXPECT_FLOAT_EQ(notifications[1].Value, 75.0f);
            EXPECT_TRUE(notifications[1].Final);

            mouse.EventType = PPointerEventType::Down;
            mouse.Buttons = GetPointerButtonMask(PMouseButton::Left);
            scrollBar->HandlePointerEvent(mouse);
            ASSERT_TRUE(scrollBar->HasPointerCapture(mouse.PointerID));
            mouse.EventType = PPointerEventType::Up;
            mouse.Buttons = PPointerButtonMaskNone;
            scrollBar->HandlePointerEvent(mouse);
            EXPECT_EQ(notifications.size(), 2u);
        }
    });
}

TEST(ScrollBarStyle, ArrowAndPageActionsNotifyEachCompletedStep)
{
    RunGUITest([](PApplication& application)
    {
        application.SetGUIStyle(ptr_new<PDefaultGUIStyle>());
        for (POrientation orientation : {POrientation::Horizontal, POrientation::Vertical})
        {
            const bool isHorizontal = orientation == POrientation::Horizontal;
            Ptr<PScrollBar> scrollBar = ptr_new<PScrollBar>("step_scrollbar", 0.0f, 100.0f, orientation);
            scrollBar->SetFrame(isHorizontal ? PRect::FromSize(200.0f, 16.0f) : PRect::FromSize(16.0f, 200.0f));
            scrollBar->MoveTo(PApplication::GetScreenFrame().BottomRight());
            scrollBar->SetProportion(0.2f);
            scrollBar->SetSteps(7.0f, 20.0f);
            ASSERT_TRUE(application.AddView(scrollBar, PViewDockType::RootLevelView));
            PScopeExit removeView([&application, &scrollBar] { application.RemoveView(scrollBar); });
            const PViewRendererScrollBar* renderer = scrollBar->GetRenderer();
            ASSERT_NE(renderer, nullptr);
            std::vector<PScrollBarValueNotification> notifications;
            scrollBar->SignalValueChanged.Connect([&notifications, &scrollBar](float value, bool final, Ptr<PScrollBar> source)
            {
                EXPECT_EQ(source, scrollBar);
                notifications.push_back({value, final});
            });
            struct Step
            {
                float Position;
                float ExpectedValue;
                PScrollBarPart Part;
            };
            const Step steps[] =
            {
                {6.0f, 43.0f, PScrollBarPart::DecrementStart},
                {18.0f, 57.0f, PScrollBarPart::IncrementStart},
                {182.0f, 43.0f, PScrollBarPart::DecrementEnd},
                {194.0f, 57.0f, PScrollBarPart::IncrementEnd},
                {0.0f, 30.0f, PScrollBarPart::PageDecrement},
                {1.0f, 70.0f, PScrollBarPart::PageIncrement}
            };
            for (const Step& step : steps)
            {
                scrollBar->SetValue(50.0f);
                notifications.clear();
                const bool isPage = step.Part == PScrollBarPart::PageDecrement || step.Part == PScrollBarPart::PageIncrement;
                PPoint position = isHorizontal ? PPoint(step.Position, 8.0f) : PPoint(8.0f, step.Position);
                if (isPage) {
                    position = renderer->GetValuePosition(*scrollBar, step.Position, scrollBar->GetRendererContext());
                }
                ASSERT_EQ(renderer->HitTest(*scrollBar, position, scrollBar->GetRendererContext()), step.Part);
                PPointerEvent mouse;
                mouse.PointerID = PMousePointerID;
                mouse.ToolType = PMotionToolType::Mouse;
                mouse.SupportsHover = true;
                mouse.Button = PMouseButton::Left;
                mouse.Buttons = GetPointerButtonMask(PMouseButton::Left);
                mouse.EventType = PPointerEventType::Down;
                mouse.ScreenPosition = scrollBar->ConvertToScreen(position);
                scrollBar->HandlePointerEvent(mouse);
                ASSERT_TRUE(scrollBar->HasPointerCapture(mouse.PointerID));
                EXPECT_EQ(notifications.size(), isPage ? 1u : 0u);

                mouse.EventType = PPointerEventType::Up;
                mouse.Buttons = PPointerButtonMaskNone;
                scrollBar->HandlePointerEvent(mouse);
                EXPECT_FALSE(scrollBar->HasPointerCapture(mouse.PointerID));
                ASSERT_EQ(notifications.size(), 1u);
                EXPECT_FLOAT_EQ(notifications[0].Value, step.ExpectedValue);
                EXPECT_TRUE(notifications[0].Final);
            }
        }
    });
}

TEST(ScrollBarStyle, TargetSynchronizationPreservesFractionalOffsets)
{
    RunGUITest([](PApplication&)
    {
        for (POrientation orientation : {POrientation::Horizontal, POrientation::Vertical})
        {
            const bool  isHorizontal    = orientation == POrientation::Horizontal;
            Ptr<PView>  target          = ptr_new<PView>("scroll_target");
            target->ScrollTo(PPoint(-45.25f, -70.75f));
            Ptr<PScrollBar> scrollBar           = ptr_new<PScrollBar>("target_scrollbar", 0.0f, 500.0f, orientation);
            size_t          notificationCount   = 0;
            target->SignalViewScrolled.Connect([&notificationCount](const PPoint&, Ptr<PView>) { ++notificationCount; });

            scrollBar->SetScrollTarget(target);
            EXPECT_EQ(target->GetScrollOffset(), PPoint(-45.25f, -70.75f));
            EXPECT_EQ(scrollBar->GetValue(), isHorizontal ? 45.25f : 70.75f);
            EXPECT_EQ(notificationCount, 0u);

            target->ScrollTo(PPoint(-55.75f, -90.25f));
            EXPECT_EQ(target->GetScrollOffset(), PPoint(-55.75f, -90.25f));
            EXPECT_EQ(scrollBar->GetValue(), isHorizontal ? 55.75f : 90.25f);
            EXPECT_EQ(notificationCount, 1u);

            scrollBar->SetValue(120.0f);
            EXPECT_EQ(target->GetScrollOffset(), isHorizontal ? PPoint(-120.0f, -90.25f) : PPoint(-55.75f, -120.0f));
            EXPECT_EQ(notificationCount, 2u);
        }
    });
}
