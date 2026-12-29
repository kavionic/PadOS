// This file is part of PadOS.
//
// Copyright (c) 2026 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////

#include <cstdlib>
#include <vector>

#include <gtest/gtest.h>

#include <App/Application.h>
#include <ApplicationServer/Protocol.h>
#include <GUI/Font.h>
#include <GUI/Style/GUIStyle.h>
#include <GUI/Style/ViewRendererSlider.h>
#include <GUI/Styles/DefaultGUIStyle.h>
#include <GUI/ViewFactoryContext.h>
#include <GUI/Widgets/Button.h>
#include <GUI/Widgets/Slider.h>
#include <GUI/Widgets/TextBox.h>
#include <GUI/Widgets/TextView.h>
#include <System/AppDefinition.h>
#include <System/ExceptionHandling.h>

#include "GUITest.h"
#include "GUITestProcess.h"
#include "ViewRendererTest.h"

namespace pados_tests_font_selection
{

struct FontPeerInfo
{
    handle_id   Handle;
    float       Width;
};

struct FontPeerChecks
{
    PErrorCode  ForeignError;
    PErrorCode  OwnError;
};

static PErrorCode measure_font_error(PApplication& application, handle_id handle)
{
    PErrorCode error = PErrorCode::Success;
    try
    {
        application.MeasureFont(handle, "A", 100.0f, false);
    }
    PERROR_CATCH([&error](PErrorCode result) { error = result; });
    return error;
}

static int font_peer_main(int argumentCount, char* arguments[])
{
    if (argumentCount != 3) {
        return 1;
    }
    const int   requestDescriptor   = atoi(arguments[1]);
    const int   replyDescriptor     = atoi(arguments[2]);

    Ptr<PApplication>   application = ptr_new<PApplication>("font_peer");
    PFont               font(PFontID::e_FontLarge, ptr_raw_pointer_cast(application));
    const FontPeerInfo  info{font.GetHandle(), font.GetStringWidth("Sample", 6)};
    if (!pados_tests_gui_process::write_value(replyDescriptor, info)) {
        return 2;
    }
    for (size_t phase = 0; phase < 2; ++phase)
    {
        handle_id foreignHandle;
        if (!pados_tests_gui_process::read_value(requestDescriptor, foreignHandle)) {
            return 3;
        }
        const PErrorCode foreignError = measure_font_error(*application, foreignHandle);
        application->DeleteFont(foreignHandle);
        application->Sync();
        const FontPeerChecks checks{foreignError, measure_font_error(*application, font.GetHandle())};
        if (!pados_tests_gui_process::write_value(replyDescriptor, checks)) {
            return 4;
        }
    }
    return 0;
}

static PAppDefinition g_font_peer_application("gui_font_peer", "", font_peer_main);

}

static void ExpectFontSelectionHandle(PApplication& application, handle_id fontHandle, PErrorCode expectedError)
{
    EXPECT_EQ(pados_tests_font_selection::measure_font_error(application, fontHandle), expectedError);
}

class PTextViewColorTestStyle : public PDefaultGUIStyle
{
public:
    PTextViewColorTestStyle(PApplication* application, PColor foreground) : PDefaultGUIStyle(application)
    {
        SetColor(PGUIColorID::Foreground, foreground);
    }
};

TEST(FontSelection, TextViewsFollowStyleColorsAndPreserveExplicitOverrides)
{
    RunGUITest([](PApplication& application)
    {
        const PColor firstColor(20, 40, 60);
        const PColor secondColor(220, 230, 240);
        application.SetGUIStyle(ptr_new<PTextViewColorTestStyle>(&application, firstColor));
        Ptr<PTextView> label = ptr_new<PTextView>("label", "Test label");
        EXPECT_EQ(label->GetFgColor(), firstColor);

        pugi::xml_document document;
        const pugi::xml_node xmlData = document.append_child("TextView");
        PViewFactoryContext context;
        Ptr<PTextView> xmlLabel = ptr_new<PTextView>(context, xmlData);
        EXPECT_EQ(xmlLabel->GetFgColor(), firstColor);
        xmlLabel->SetTextColor(PNamedColors::white);

        Ptr<PView> root = ptr_new<PView>("text_color_root");
        root->AddChild(label);
        root->AddChild(xmlLabel);
        root->Hide();
        ASSERT_TRUE(application.AddView(root, PViewDockType::RootLevelView));
        PScopeExit removeRoot([&application, &root] { application.RemoveView(root); });
        EXPECT_EQ(xmlLabel->GetFgColor(), PColor(PNamedColors::white));

        application.SetGUIStyle(ptr_new<PTextViewColorTestStyle>(&application, secondColor));
        EXPECT_EQ(label->GetFgColor(), secondColor);
        EXPECT_EQ(xmlLabel->GetFgColor(), PColor(PNamedColors::white));

        xmlLabel->SetTextColor(std::nullopt);
        EXPECT_EQ(xmlLabel->GetFgColor(), secondColor);

        application.RemoveView(root);
        application.SetGUIStyle(ptr_new<PTextViewColorTestStyle>(&application, firstColor));
        ASSERT_TRUE(application.AddView(root, PViewDockType::RootLevelView));
        EXPECT_EQ(label->GetFgColor(), firstColor);
        EXPECT_EQ(xmlLabel->GetFgColor(), firstColor);
    });
}

TEST(FontSelection, EnumeratesInstalledFamiliesAndStyles)
{
    RunGUITest([](PApplication& application)
    {
        const std::vector<PFontFamilyInfo> families = PFont::GetFamilies();
        EXPECT_EQ(families, PFont::GetFamilies(&application));

        bool    foundBook   = false;
        bool    foundMono   = false;
        for (size_t i = 0; i < families.size(); ++i)
        {
            const PFontFamilyInfo& family = families[i];
            if (i != 0) {
                EXPECT_LT(families[i - 1].Family, family.Family);
            }
            ASSERT_FALSE(family.Styles.empty());
            for (size_t j = 0; j < family.Styles.size(); ++j)
            {
                const PFontStyleInfo& style = family.Styles[j];
                if (j != 0) {
                    EXPECT_LT(family.Styles[j - 1].Style, style.Style);
                }
                if (family.Family == "DejaVu Sans" && style.Style == "Book") {
                    foundBook = style.Scalable && !style.FixedWidth;
                }
                if (family.Family == "DejaVu Sans Mono" && style.Style == "Book") {
                    foundMono = style.Scalable && style.FixedWidth;
                }
            }
        }
        EXPECT_TRUE(foundBook);
        EXPECT_TRUE(foundMono);
    });
}

TEST(FontSelection, FontIDsSelectTrueTypePresets)
{
    RunGUITest([](PApplication& application)
    {
        const PString text = "Hello \xc3\x85";
        struct Preset
        {
            PFontID FontID;
            float PointSize;
            float Height;
        };
        const Preset presets[] =
        {
            {PFontID::e_FontSmall, 14.0f, 23.0f},
            {PFontID::e_FontNormal, 14.0f, 23.0f},
            {PFontID::e_FontLarge, 19.0f, 30.0f},
            {PFontID::e_Font7Seg, 61.0f, 96.0f}
        };
        for (const Preset& preset : presets)
        {
            PFont font(preset.FontID);
            EXPECT_FLOAT_EQ(font.GetDescription().PointSize, preset.PointSize);
            EXPECT_EQ(font.GetDescription().Family, "DejaVu Sans");
            EXPECT_EQ(font.GetDescription().Style, "Book");
            const PFontHeight height = font.GetHeight();
            EXPECT_GT(height.ascender, 0.0f);
            EXPECT_FLOAT_EQ(height.ascender + height.descender, preset.Height);
            EXPECT_GT(font.GetStringWidth(text.data(), text.size()), 0.0f);

            const Ptr<const PFont> standardFont = application.GetStandardFont(preset.FontID);

            ASSERT_NE(standardFont, nullptr);
            EXPECT_EQ(standardFont->GetApplication(), &application);
            EXPECT_EQ(standardFont->GetDescription(), font.GetDescription());
            EXPECT_NE(standardFont->GetHandle(), font.GetHandle());
            EXPECT_EQ(application.GetStandardFont(preset.FontID), standardFont);
        }
        EXPECT_NE(application.GetStandardFont(PFontID::e_FontSmall), application.GetStandardFont(PFontID::e_FontNormal));
        EXPECT_THROW(application.GetStandardFont(PFontID::e_FontCount), std::system_error);
    });
}

TEST(FontSelection, SynchronousQueriesProcessQueuedFontDeletes)
{
    Ptr<PApplication> application = ptr_new<PApplication>("font_queue_test");
    Ptr<PFont> font = ptr_new<PFont>(PFontID::e_FontSmall, ptr_raw_pointer_cast(application));
    for (bool reselect : {true, false})
    {
        const handle_id handle = font->GetHandle();
        ExpectFontSelectionHandle(*application, handle, PErrorCode::Success);
        if (reselect) {
            font->Set(PFontID::e_FontLarge);
        } else {
            font.Reset();
        }
        ExpectFontSelectionHandle(*application, handle, PErrorCode::NOENT);
    }
}

TEST(FontSelection, MultipleSendBuffersPreserveQueuedFontDeletionOrder)
{
    Ptr<PApplication> application = ptr_new<PApplication>("font_queue_test");
    Ptr<PFont> font = ptr_new<PFont>(PFontID::e_FontSmall, ptr_raw_pointer_cast(application));
    const handle_id handle = font->GetHandle();
    font.Reset();
    for (size_t i = 0; i < PAPPSERVER_MSG_BUFFER_SIZE / sizeof(AppserverMessage); ++i) {
        application->DeleteFont(INVALID_HANDLE);
    }
    ExpectFontSelectionHandle(*application, handle, PErrorCode::NOENT);
    application->Sync();
}

TEST(FontSelection, FontHandlesAreGlobalAndApplicationOwned)
{
    Ptr<PApplication>                           application = ptr_new<PApplication>("font_owner_test");
    PFont                                       font(PFontID::e_FontSmall, ptr_raw_pointer_cast(application));
    PGUITestProcess                             peer("/bin/gui_font_peer");
    pados_tests_font_selection::FontPeerInfo    info;
    ASSERT_TRUE(peer.Receive(info));
    EXPECT_NE(font.GetHandle(), info.Handle);
    EXPECT_LT(font.GetStringWidth("Sample", 6), info.Width);
    ExpectFontSelectionHandle(*application, info.Handle, PErrorCode::NOENT);

    application->DeleteFont(info.Handle);
    application->Sync();
    ASSERT_TRUE(peer.Send(font.GetHandle()));
    pados_tests_font_selection::FontPeerChecks checks;
    ASSERT_TRUE(peer.Receive(checks));
    EXPECT_EQ(checks.ForeignError, PErrorCode::NOENT);
    EXPECT_EQ(checks.OwnError, PErrorCode::Success);
    ExpectFontSelectionHandle(*application, font.GetHandle(), PErrorCode::Success);

    const handle_id oldHandle = font.GetHandle();
    font.Set(PFontID::e_FontNormal);
    EXPECT_EQ(font.GetApplication(), application);
    application->Sync();
    ExpectFontSelectionHandle(*application, oldHandle, PErrorCode::NOENT);
    ASSERT_TRUE(peer.Send(oldHandle));
    ASSERT_TRUE(peer.Receive(checks));
    EXPECT_EQ(checks.ForeignError, PErrorCode::NOENT);
    EXPECT_EQ(checks.OwnError, PErrorCode::Success);
    EXPECT_EQ(peer.Wait(), 0);
}

TEST(FontSelection, FontsDoNotKeepTheirApplicationAliveAfterShutdown)
{
    Ptr<PApplication>   application = ptr_new<PApplication>("font_lifetime_test");
    PFont               font(PFontID::e_FontSmall, ptr_raw_pointer_cast(application));
    const handle_id     handle      = font.GetHandle();

    const handle_id         standardHandle  = application->GetStandardFont(PFontID::e_FontSmall)->GetHandle();
    const Ptr<const PFont>  standardFont    = application->GetStandardFont(PFontID::e_FontSmall);

    EXPECT_EQ(standardFont->GetHandle(), standardHandle);
    EXPECT_EQ(standardFont->GetApplication(), application);

    application.Reset();

    EXPECT_EQ(standardFont->GetApplication(), nullptr);
    EXPECT_EQ(font.GetApplication(), nullptr);
    EXPECT_THROW(font.GetStringWidth("A", 1), std::system_error);
    EXPECT_THROW(font.Set(PFontID::e_FontLarge), std::system_error);
    EXPECT_EQ(font.GetHandle(), handle);
}

TEST(FontSelection, FailedReselectionPreservesTheFont)
{
    RunGUITest([](PApplication& application)
    {
        PFont font(PFontID::e_FontSmall);
        const handle_id handle = font.GetHandle();
        const float width = font.GetStringWidth("Sample", 6);
        PFontDescription invalidDescription = font.GetDescription();
        invalidDescription.PointSize = 0.0f;
        EXPECT_THROW(font.Set(invalidDescription), std::system_error);
        EXPECT_EQ(font.GetHandle(), handle);
        EXPECT_EQ(font.GetApplication(), &application);
        EXPECT_FLOAT_EQ(font.GetDescription().PointSize, 14.0f);
        EXPECT_FLOAT_EQ(font.GetStringWidth("Sample", 6), width);
    });
}

TEST(FontSelection, ReselectingUpdatesCachedWidgetSizesAndInternalEditors)
{
    RunGUITest([](PApplication& application)
    {
        Ptr<PFont> font = ptr_new<PFont>(PFontID::e_FontSmall);
        Ptr<PTextView> label = ptr_new<PTextView>("label", "Test label");
        Ptr<PButton> button = ptr_new<PButton>("button", "Test label");
        Ptr<PSlider> slider = ptr_new<PSlider>("slider");
        Ptr<PTextBox> textBox = ptr_new<PTextBox>("editor", "Test label");
        ASSERT_TRUE(application.AddHandler(button));
        PScopeExit removeHandler([&application, &button] { application.RemoveHandler(button); });
        ASSERT_NE(button->GetStyle(), nullptr);
        ASSERT_TRUE(application.AddHandler(slider));
        PScopeExit removeSlider([&application, &slider] { application.RemoveHandler(slider); });
        ASSERT_NE(slider->GetStyle(), nullptr);
        slider->SetLabel("Value: ");
        slider->SetValueStringFormat("{:.1f}");
        slider->SetLimitLabels("Minimum", "Maximum");

        label->SetFont(font);
        button->SetFont(font);
        slider->SetFont(font);
        textBox->SetFont(font);
        const PPoint labelSize = label->GetPreferredSize(PPrefSizeType::Smallest);
        const PPoint buttonSize = button->GetPreferredSize(PPrefSizeType::Smallest);
        const PPoint sliderSize = slider->GetPreferredSize(PPrefSizeType::Smallest);
        const PPoint editorSize = textBox->GetPreferredSize(PPrefSizeType::Smallest);
        ASSERT_GT(buttonSize.y, 0.0f);
        ASSERT_GT(sliderSize.y, 0.0f);
        ASSERT_NE(textBox->GetChildAt(size_t(0)), nullptr);
        EXPECT_EQ(textBox->GetChildAt(size_t(0))->GetFont(), font);

        font->Set(PFontID::e_FontLarge);
        label->SetFont(font);
        button->SetFont(font);
        slider->SetFont(font);
        textBox->SetFont(font);
        EXPECT_GT(label->GetPreferredSize(PPrefSizeType::Smallest).y, labelSize.y);
        EXPECT_GT(button->GetPreferredSize(PPrefSizeType::Smallest).y, buttonSize.y);
        EXPECT_GT(slider->GetPreferredSize(PPrefSizeType::Smallest).y, sliderSize.y);
        EXPECT_GT(textBox->GetPreferredSize(PPrefSizeType::Smallest).y, editorSize.y);
    });
}

TEST(FontSelection, DescriptionsAndFontIDsUseTheExistingViewAPI)
{
    RunGUITest([](PApplication& application)
    {
        const Ptr<PView>        view        = ptr_new<PView>("view");
        const Ptr<PTextView>    label       = ptr_new<PTextView>("label", "AV \xc3\x85");
        const Ptr<const PFont>  initialFont = application.GetStandardFont(PFontID::e_FontLarge);

        EXPECT_EQ(view->GetFont(), initialFont);
        EXPECT_EQ(label->GetFont(), initialFont);

        Ptr<PFont> font = ptr_new<PFont>(PFontDescription());

        label->SetFont(font);
        EXPECT_EQ(label->GetFont(), font);
        EXPECT_EQ(view->GetFont(), initialFont);
        EXPECT_GT(label->GetFontHeight().ascender, 0.0f);
        EXPECT_FLOAT_EQ(label->GetStringWidth(label->GetText()), font->GetStringWidth("AV \xc3\x85", 5));
        const PFontHeight height = font->GetHeight();
        EXPECT_FLOAT_EQ(label->GetPreferredSize(PPrefSizeType::Smallest).y, height.ascender + height.descender);

        font->Set(PFontID::e_FontSmall);
        label->SetFont(font);
        EXPECT_GT(label->GetFontHeight().ascender, 0.0f);
        EXPECT_FLOAT_EQ(label->GetStringWidth(label->GetText()), font->GetStringWidth("AV \xc3\x85", 5));
        EXPECT_FLOAT_EQ(label->GetPreferredSize(PPrefSizeType::Smallest).y, 23.0f);
    });
}

TEST(FontSelection, LongMeasurementsPreserveKerningAcrossMessageBoundaries)
{
    RunGUITest([](PApplication&)
    {
        PFont font{PFontDescription()};
        const float widthAV = font.GetStringWidth("AV", 2);
        const float widthVA = font.GetStringWidth("VA", 2);
        const float widthA = font.GetStringWidth("A", 1);
        const float widthV = font.GetStringWidth("V", 1);
        ASSERT_LT(widthAV, widthA + widthV);
        const size_t repetitions = FONT_MEASUREMENT_CHUNK_BYTES + 1;
        PString text;
        text.reserve(repetitions * 2);
        for (size_t i = 0; i < repetitions; ++i) {
            text += "AV";
        }
        const float expectedWidth = float(repetitions) * widthAV + float(repetitions - 1) * (widthVA - widthV - widthA);
        EXPECT_NEAR(font.GetStringWidth(text.data(), text.size()), expectedWidth, 0.01f);

        const size_t prefixLength = FONT_MEASUREMENT_CHUNK_BYTES + 2;
        const float prefixWidth = font.GetStringWidth(text.data(), prefixLength);
        EXPECT_EQ(font.GetStringLength(text, prefixWidth), int(prefixLength));
        EXPECT_EQ(font.GetStringLength(text, prefixWidth - 0.5f), int(prefixLength - 1));
        EXPECT_EQ(font.GetStringLength(text, prefixWidth - 0.5f, true), int(prefixLength));
    });
}

TEST(FontSelection, UTF8CharactersStraddlingAMessageBoundaryRemainWhole)
{
    RunGUITest([](PApplication&)
    {
        PFont font{PFontDescription()};
        const PString character = "\xe2\x82\xac";
        const float characterWidth = font.GetStringWidth(character.data(), character.size());
        const size_t repetitions = FONT_MEASUREMENT_CHUNK_BYTES;
        PString text;
        for (size_t i = 0; i < repetitions; ++i) {
            text += character;
        }
        EXPECT_NEAR(font.GetStringWidth(text.data(), text.size()), float(repetitions) * characterWidth, 0.01f);
        const size_t prefixCharacters = FONT_MEASUREMENT_CHUNK_BYTES / character.size() + 2;
        const float prefixWidth = float(prefixCharacters) * characterWidth;
        EXPECT_EQ(font.GetStringLength(text, prefixWidth), int(prefixCharacters * character.size()));
        EXPECT_EQ(font.GetStringLength(text, prefixWidth - 0.5f), int((prefixCharacters - 1) * character.size()));
        EXPECT_EQ(font.GetStringLength(text, prefixWidth - 0.5f, true), int(prefixCharacters * character.size()));
    });
}

TEST(FontSelection, SliderGeometryUsesTheStyleBeforeAndAfterHandlerRegistration)
{
    RunGUITest([](PApplication& application)
    {
        for (POrientation orientation : {POrientation::Horizontal, POrientation::Vertical})
        {
            Ptr<PSlider> slider = ptr_new<PSlider>("slider", PSliderFlag::TicksBelow, 10, orientation);
            slider->SetMinMax(10.0f, 30.0f);
            slider->SetValue(20.0f, false);
            slider->SetFrame(PRect(0.0f, 0.0f, 200.0f, 200.0f));
            EXPECT_EQ(slider->GetStyle(), application.GetGUIStyle());
            slider->PreferredSizeChanged();
            const PPoint detachedSize = slider->GetPreferredSize(PPrefSizeType::Smallest);
            const PPoint detachedPosition = slider->ValToPos(20.0f);
            EXPECT_GT(detachedSize.x, 0.0f);
            EXPECT_GT(detachedSize.y, 0.0f);
            const PPoint minimumPosition = slider->ValToPos(10.0f);
            const PPoint maximumPosition = slider->ValToPos(30.0f);
            const PPoint midpoint = (minimumPosition + maximumPosition) * 0.5f;
            // ValToPos rounds to a pixel, so its inverse can differ from the original value.
            EXPECT_NEAR(detachedPosition.x, midpoint.x, 0.5f);
            EXPECT_NEAR(detachedPosition.y, midpoint.y, 0.5f);
            EXPECT_EQ(slider->ValToPos(slider->PosToVal(detachedPosition)), detachedPosition);

            ASSERT_TRUE(application.AddHandler(slider));
            PScopeExit removeSlider([&application, &slider] { application.RemoveHandler(slider); });
            slider->OnStyleChanged();
            EXPECT_EQ(slider->GetStyle(), application.GetGUIStyle());
            EXPECT_EQ(slider->GetPreferredSize(PPrefSizeType::Smallest), detachedSize);
            EXPECT_EQ(slider->ValToPos(20.0f), detachedPosition);
            EXPECT_FLOAT_EQ(slider->PosToVal(minimumPosition), 10.0f);
            EXPECT_FLOAT_EQ(slider->PosToVal(maximumPosition), 30.0f);
            EXPECT_FLOAT_EQ(slider->PosToVal(midpoint), 20.0f);
            if (orientation == POrientation::Horizontal) {
                EXPECT_LT(minimumPosition.x, maximumPosition.x);
            } else {
                EXPECT_GT(minimumPosition.y, maximumPosition.y);
            }
            slider->SetStepCount(5);
            EXPECT_FLOAT_EQ(slider->PosToVal(minimumPosition * 0.6f + maximumPosition * 0.4f), 20.0f);
            slider->SetResolution(2.0f);
            slider->SetValue(17.2f, false);
            EXPECT_FLOAT_EQ(slider->GetValue(), 18.0f);

            slider->SetStepCount(0);
            slider->SetFrame(PRect());
            EXPECT_FLOAT_EQ(slider->PosToVal(PPoint(100.0f, 100.0f)), 18.0f);
            slider->SetMinMax(10.0f, 10.0f);
            slider->SetValue(10.0f, false);
            EXPECT_FLOAT_EQ(slider->PosToVal(slider->ValToPos(10.0f)), 10.0f);
        }
    });
}

TEST(FontSelection, SliderPropertyChangesRefreshPrivateMeasurements)
{
    RunGUITest([](PApplication& application)
    {
        Ptr<PViewRendererTestView> target = ptr_new<PViewRendererTestView>("slider_style_target", PViewFlag::WillDraw);
        ASSERT_TRUE(application.AddHandler(target));
        PScopeExit removeTarget([&application, &target] { application.RemoveHandler(target); });
        Ptr<PFont> font = ptr_new<PFont>(PFontID::e_FontSmall);
        target->SetFont(font);
        target->SetFrame(PRect(0.0f, 0.0f, 200.0f, 200.0f));
        const PGUIStyle* style = target->GetStyle();
        ASSERT_NE(style, nullptr);

        PSliderStyleData& data = target->GetSliderStyleData();
        data.Orientation = POrientation::Vertical;
        data.MinLabel = "i";
        data.MaxLabel = "i";
        PViewRendererTestBinding<PViewRendererSlider> renderer(*target, *style, PGUIComponentID::Slider);
        PPoint initialSize;
        PPoint maximumSize;
        renderer->GetPreferredSize(*target, &initialSize, &maximumSize, renderer.GetContext());
        const PtrTarget* privateData = renderer.GetContext();
        ASSERT_NE(privateData, nullptr);

        // Measurement queries must not consume the pending property change.
        data.MinLabel = "A substantially longer minimum label";
        renderer->PropertyChanged(*target, PSliderProperty::MinLabel, renderer.GetContext());
        PPoint changedSize;
        renderer->GetPreferredSize(*target, &changedSize, &maximumSize, renderer.GetContext());
        EXPECT_GT(changedSize.x, initialSize.x);
        EXPECT_EQ(renderer.GetContext(), privateData);

        // Batch both endpoints, with no intervening paint.
        data.MinLabel = "i";
        data.MaxLabel = "i";
        renderer->PropertyChanged(*target, PSliderProperties(PSliderProperty::MinLabel, PSliderProperty::MaxLabel), renderer.GetContext());
        renderer->GetPreferredSize(*target, &changedSize, &maximumSize, renderer.GetContext());
        EXPECT_EQ(changedSize, initialSize);

        data.MaxLabel = "Maximum";
        renderer->PropertyChanged(*target, PSliderProperty::MaxLabel, renderer.GetContext());
        PPoint smallFontSize;
        renderer->GetPreferredSize(*target, &smallFontSize, &maximumSize, renderer.GetContext());
        font->Set(PFontID::e_FontLarge);
        target->SetFont(font);
        renderer->PropertyChanged(*target, PSliderProperty::Font, renderer.GetContext());
        renderer->GetPreferredSize(*target, &changedSize, &maximumSize, renderer.GetContext());
        EXPECT_GT(changedSize.x, smallFontSize.x);
        EXPECT_GT(changedSize.y, smallFontSize.y);
    });
}
