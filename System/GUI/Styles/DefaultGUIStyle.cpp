// This file is part of PadOS.
//
// Copyright (c) 2026 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////

#include <GUI/Style/GUIStyleFactory.h>
#include <GUI/Style/GUIStyleInfo.h>
#include <GUI/Styles/DefaultGUIStyle.h>
#include <Storage/StandardPaths.h>
#include <System/ExceptionHandling.h>
#include <Utils/FactoryAutoRegistrator.h>

static PFactoryAutoRegistrator<PDefaultGUIStyle> g_DefaultGUIStyleRegistration([]
{
    PGUIStyleFactory::Get().RegisterStyle(DEFAULT_GUI_STYLE_NAME, &PDefaultGUIStyle::GetVariants, &PDefaultGUIStyle::CreateStyle);
});

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PDefaultGUIStyle::PDefaultGUIStyle(PApplication* application) : PGUIStyle(application)
{
    SetColor(PGUIColorID::Foreground, PColor(0, 0, 0));
    SetColor(PGUIColorID::Background, PColor(169, 169, 169));
    SetColor(PGUIColorID::FrameBorder, PColor(104, 104, 104));
    SetColor(PGUIColorID::BevelHighlight, PColor(255, 255, 255));
    SetColor(PGUIColorID::BevelLight, PColor(203, 203, 203));
    SetColor(PGUIColorID::BevelDark, PColor(63, 63, 63));
    SetColor(PGUIColorID::BevelShadow, PColor(0, 0, 0));
    SetColor(PGUIColorID::GroupLabel, PColor(0, 0, 0));
    SetColor(PGUIColorID::ButtonLabelNormal, PColor(0, 0, 0));
    SetColor(PGUIColorID::ButtonLabelHovered, PColor(0, 0, 0));
    SetColor(PGUIColorID::ButtonLabelPressed, PColor(0, 0, 0));
    SetColor(PGUIColorID::ButtonLabelDisabled, PColor(128, 128, 128));
    SetColor(PGUIColorID::ButtonLabelCheckedNormal, PColor(0, 0, 0));
    SetColor(PGUIColorID::ButtonLabelCheckedHovered, PColor(0, 0, 0));
    SetColor(PGUIColorID::ButtonLabelCheckedPressed, PColor(0, 0, 0));
    SetColor(PGUIColorID::ButtonLabelCheckedDisabled, PColor(128, 128, 128));
    SetColor(PGUIColorID::CheckBoxLabelNormal, PColor(0, 0, 0));
    SetColor(PGUIColorID::CheckBoxLabelHovered, PColor(0, 0, 0));
    SetColor(PGUIColorID::CheckBoxLabelPressed, PColor(0, 0, 0));
    SetColor(PGUIColorID::CheckBoxLabelDisabled, PColor(128, 128, 128));
    SetColor(PGUIColorID::CheckBoxLabelCheckedNormal, PColor(0, 0, 0));
    SetColor(PGUIColorID::CheckBoxLabelCheckedHovered, PColor(0, 0, 0));
    SetColor(PGUIColorID::CheckBoxLabelCheckedPressed, PColor(0, 0, 0));
    SetColor(PGUIColorID::CheckBoxLabelCheckedDisabled, PColor(128, 128, 128));
    SetColor(PGUIColorID::RadioButtonLabelNormal, PColor(0, 0, 0));
    SetColor(PGUIColorID::RadioButtonLabelHovered, PColor(0, 0, 0));
    SetColor(PGUIColorID::RadioButtonLabelPressed, PColor(0, 0, 0));
    SetColor(PGUIColorID::RadioButtonLabelDisabled, PColor(128, 128, 128));
    SetColor(PGUIColorID::RadioButtonLabelCheckedNormal, PColor(0, 0, 0));
    SetColor(PGUIColorID::RadioButtonLabelCheckedHovered, PColor(0, 0, 0));
    SetColor(PGUIColorID::RadioButtonLabelCheckedPressed, PColor(0, 0, 0));
    SetColor(PGUIColorID::RadioButtonLabelCheckedDisabled, PColor(128, 128, 128));
    SetColor(PGUIColorID::TabLabelNormal, PColor(0, 0, 0));
    SetColor(PGUIColorID::TabLabelHovered, PColor(0, 0, 0));
    SetColor(PGUIColorID::TabLabelPressed, PColor(0, 0, 0));
    SetColor(PGUIColorID::TabLabelSelectedNormal, PColor(0, 0, 0));
    SetColor(PGUIColorID::TabLabelSelectedHovered, PColor(0, 0, 0));
    SetColor(PGUIColorID::TabLabelSelectedPressed, PColor(0, 0, 0));
    SetColor(PGUIColorID::DropdownBackgroundNormal, PColor(PNamedColors::darkgray));
    SetColor(PGUIColorID::DropdownBackgroundHovered, PColor(PNamedColors::darkgray));
    SetColor(PGUIColorID::DropdownBackgroundPressed, PColor(PNamedColors::darkgray));
    SetColor(PGUIColorID::DropdownBackgroundDisabled, PColor(PNamedColors::darkgray));
    SetColor(PGUIColorID::DropdownBackgroundEditableNormal, PColor(PNamedColors::white));
    SetColor(PGUIColorID::DropdownBackgroundEditableHovered, PColor(PNamedColors::white));
    SetColor(PGUIColorID::DropdownBackgroundEditablePressed, PColor(PNamedColors::white));
    SetColor(PGUIColorID::DropdownBackgroundEditableDisabled, PColor(PNamedColors::darkgray));
    SetColor(PGUIColorID::DropdownTextNormal, PColor(PNamedColors::black));
    SetColor(PGUIColorID::DropdownTextHovered, PColor(PNamedColors::black));
    SetColor(PGUIColorID::DropdownTextPressed, PColor(PNamedColors::black));
    SetColor(PGUIColorID::DropdownTextDisabled, PColor(PNamedColors::dimgray));
    SetColor(PGUIColorID::DropdownTextEditableNormal, PColor(PNamedColors::black));
    SetColor(PGUIColorID::DropdownTextEditableHovered, PColor(PNamedColors::black));
    SetColor(PGUIColorID::DropdownTextEditablePressed, PColor(PNamedColors::black));
    SetColor(PGUIColorID::DropdownTextEditableDisabled, PColor(PNamedColors::dimgray));
    SetColor(PGUIColorID::TextBoxBackgroundNormal, PColor(PNamedColors::white));
    SetColor(PGUIColorID::TextBoxBackgroundReadOnly, PColor(PNamedColors::darkgray));
    SetColor(PGUIColorID::TextBoxBackgroundDisabled, PColor(PNamedColors::darkgray));
    SetColor(PGUIColorID::TextBoxTextNormal, PColor(PNamedColors::black));
    SetColor(PGUIColorID::TextBoxTextReadOnly, PColor(PNamedColors::black));
    SetColor(PGUIColorID::TextBoxTextDisabled, PColor(PNamedColors::dimgray));

    // Disabled effects desaturate and reduce contrast for foregrounds and surfaces independently.
    SetColorTransform(PGUIColorTransformID::ForegroundHovered, PColorTransform::identity);
    SetColorTransform(PGUIColorTransformID::ForegroundPressed, PColorTransform::identity);
    SetColorTransform(PGUIColorTransformID::ForegroundSelected, PColorTransform::identity);
    SetColorTransform(
        PGUIColorTransformID::ForegroundDisabled,
        PColorTransform({
            0.07441f, 0.25032f, 0.02527f, 0.5f,
            0.07441f, 0.25032f, 0.02527f, 0.5f,
            0.07441f, 0.25032f, 0.02527f, 0.5f
        }));
    SetColorTransform(
        PGUIColorTransformID::BackgroundL1,
        PColorTransform({
            1.0f, 0.0f, 0.0f, -18.0f / 255.0f,
            0.0f, 1.0f, 0.0f, -18.0f / 255.0f,
            0.0f, 0.0f, 1.0f, -18.0f / 255.0f
        }));
    SetColorTransform(
        PGUIColorTransformID::BackgroundL2,
        PColorTransform({
            1.0f, 0.0f, 0.0f, 28.0f / 255.0f,
            0.0f, 1.0f, 0.0f, 28.0f / 255.0f,
            0.0f, 0.0f, 1.0f, 28.0f / 255.0f
        }));
    SetColorTransform(
        PGUIColorTransformID::BackgroundL3,
        PColorTransform({
            1.0f, 0.0f, 0.0f, 51.0f / 255.0f,
            0.0f, 1.0f, 0.0f, 51.0f / 255.0f,
            0.0f, 0.0f, 1.0f, 51.0f / 255.0f
        }));
    SetColorTransform(
        PGUIColorTransformID::BackgroundHovered,
        PColorTransform({
            0.9f, 0.0f, 0.0f, 0.11f,
            0.0f, 0.9f, 0.0f, 0.14f,
            0.0f, 0.0f, 0.9f, 0.17f
        }));
    SetColorTransform(
        PGUIColorTransformID::BackgroundPressed,
        PColorTransform({
            0.85f, 0.0f, 0.0f, 0.0f,
            0.0f, 0.85f, 0.0f, 0.0f,
            0.0f, 0.0f, 0.85f, 0.0f
        }));
    SetColorTransform(
        PGUIColorTransformID::BackgroundSelected,
        PColorTransform({
            0.85f, 0.0f, 0.0f, 0.03f,
            0.0f, 0.85f, 0.0f, 0.1f,
            0.0f, 0.0f, 0.85f, 0.17f
        }));
    SetColorTransform(
        PGUIColorTransformID::BackgroundDisabled,
        PColorTransform({
            0.1063f, 0.3576f, 0.0361f, 0.33f,
            0.1063f, 0.3576f, 0.0361f, 0.33f,
            0.1063f, 0.3576f, 0.0361f, 0.33f
        }));
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PString PDefaultGUIStyle::GetName()
{
    return DEFAULT_GUI_STYLE_NAME;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

std::vector<PGUIStyleVariantInfo> PDefaultGUIStyle::GetVariants()
{
    return {{DEFAULT_GUI_STYLE_VARIANT, "Default", PStandardPaths::GetPath(PStandardPath::GUI, "Styles/Default/Normal/Preview.png")}};
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

Ptr<const PGUIStyle> PDefaultGUIStyle::CreateStyle(PApplication* application, const PString& variant)
{
    if (variant != DEFAULT_GUI_STYLE_VARIANT) {
        PERROR_THROW_CODE(PErrorCode::INVAL);
    }
    return ptr_new<PDefaultGUIStyle>(application);
}
