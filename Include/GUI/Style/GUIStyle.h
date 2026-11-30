// This file is part of PadOS.
//
// Copyright (c) 2026 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////

#pragma once

#include <array>
#include <utility>

#include <GUI/ColorTransform.h>
#include <GUI/Style/GUIElementAppearance.h>
#include <GUI/Style/ViewRenderer.h>

enum class PGUIColorID : uint8_t
{
    // Text and graphics drawn on the style's background.
    Foreground,
    // Flat background color; the corresponding brush may be textured.
    Background,
    BackgroundL1,
    BackgroundL2,
    BackgroundL3,
    ElementBorder,
    BackgroundHovered,
    BackgroundPressed,
    BackgroundSelected,
    BackgroundSelectedHovered,
    BackgroundSelectedPressed,
    ForegroundHovered,
    ForegroundPressed,
    ForegroundSelected,
    ForegroundSelectedHovered,
    ForegroundSelectedPressed,
    ForegroundDisabled,
    GroupLabel,

    ButtonLabelNormal,
    ButtonLabelHovered,
    ButtonLabelPressed,
    ButtonLabelDisabled,
    ButtonLabelCheckedNormal,
    ButtonLabelCheckedHovered,
    ButtonLabelCheckedPressed,
    ButtonLabelCheckedDisabled,

    CheckBoxLabelNormal,
    CheckBoxLabelHovered,
    CheckBoxLabelPressed,
    CheckBoxLabelDisabled,
    CheckBoxLabelCheckedNormal,
    CheckBoxLabelCheckedHovered,
    CheckBoxLabelCheckedPressed,
    CheckBoxLabelCheckedDisabled,

    RadioButtonLabelNormal,
    RadioButtonLabelHovered,
    RadioButtonLabelPressed,
    RadioButtonLabelDisabled,
    RadioButtonLabelCheckedNormal,
    RadioButtonLabelCheckedHovered,
    RadioButtonLabelCheckedPressed,
    RadioButtonLabelCheckedDisabled,

    TabLabelNormal,
    TabLabelHovered,
    TabLabelPressed,
    TabLabelSelectedNormal,
    TabLabelSelectedHovered,
    TabLabelSelectedPressed,

    DropdownBackgroundNormal,
    DropdownBackgroundHovered,
    DropdownBackgroundPressed,
    DropdownBackgroundDisabled,
    DropdownBackgroundEditableNormal,
    DropdownBackgroundEditableHovered,
    DropdownBackgroundEditablePressed,
    DropdownBackgroundEditableDisabled,
    DropdownTextNormal,
    DropdownTextHovered,
    DropdownTextPressed,
    DropdownTextDisabled,
    DropdownTextEditableNormal,
    DropdownTextEditableHovered,
    DropdownTextEditablePressed,
    DropdownTextEditableDisabled,

    TextBoxBackgroundNormal,
    TextBoxBackgroundReadOnly,
    TextBoxBackgroundDisabled,
    TextBoxTextNormal,
    TextBoxTextReadOnly,
    TextBoxTextDisabled,
    Count
};

// Independent effects applied to the chosen base colors and artwork.
enum class PGUIColorTransformID : uint8_t
{
    ForegroundHovered,
    ForegroundPressed,
    ForegroundSelected,
    ForegroundDisabled,
    BackgroundHovered,
    BackgroundPressed,
    BackgroundSelected,
    BackgroundDisabled,
    Count
};

class PGUIStyle : public PtrTarget
{
public:
    explicit PGUIStyle(PApplication* application = nullptr);

    // Return a configured brush, or lazily create a solid brush from the palette color.
    // Hold the owning application mutex when obtaining or using brushes.
    PBrush GetBrush(PGUIColorID colorID) const;

    PColor GetColor(PGUIColorID colorID) const { return m_Colors[std::to_underlying(colorID)]; }

    // Unconfigured effects are identity. Renderers choose where to apply and compose them.
    const PColorTransform& GetColorTransform(PGUIColorTransformID transformID) const { return m_ColorTransforms[std::to_underlying(transformID)]; }

    virtual PGUIElementAppearance GetElementAppearance(PGUIElementID element, PGUIElementStates state = PGUIElementStates::zero) const;

    // Elements occupy the target bounds; updateRect only limits repainting.
    // Bind the appearance background when state changes, before child repaints.
    virtual void DrawElement(PView& target, PGUIElementID element, const PRect& updateRect, PGUIElementStates state = PGUIElementStates::zero) const;

    static Ptr<const PViewRenderer> CreateDefaultRenderer(PGUIComponentID componentID);

    // Configure renderers before binding views; existing bindings retain their renderer.
    // A null renderer restores lazy default selection for subsequent lookups.
    void SetRenderer(PGUIComponentID componentID, Ptr<const PViewRenderer> renderer);

    // Lookup may populate the cache. Serialize access with the owning application mutex.
    Ptr<const PViewRenderer> GetRenderer(PGUIComponentID componentID) const;

    template<class TRendererType>
    Ptr<const TRendererType> GetRenderer(PGUIComponentID componentID) const
    {
        return ptr_dynamic_cast<const TRendererType>(GetRenderer(componentID));
    }

protected:
    static constexpr std::array<PGUIElementStates, 6> ELEMENT_STATES = {
        PGUIElementStates::zero,
        PGUIElementState::Hovered,
        PGUIElementState::Pressed,
        PGUIElementState::Selected,
        PGUIElementState::Selected | PGUIElementState::Hovered,
        PGUIElementState::Selected | PGUIElementState::Pressed
    };

    // Pressed takes precedence over hovered; selection remains independent.
    static size_t GetElementStateIndex(PGUIElementStates state);

    // Configure colors, optional brushes and transforms during construction, before the style is installed.
    void SetColor(PGUIColorID colorID, PColor color) { m_Colors[std::to_underlying(colorID)] = color; }
    void SetBrush(PGUIColorID colorID, PBrush brush) { m_Brushes[std::to_underlying(colorID)] = std::move(brush); }
    void SetColorTransform(PGUIColorTransformID transformID, const PColorTransform& transform)
    {
        m_ColorTransforms[std::to_underlying(transformID)] = transform;
    }

private:
    WeakPtr<PApplication> m_Application;
    std::array<PColor, std::to_underlying(PGUIColorID::Count)> m_Colors;
    std::array<PColorTransform, std::to_underlying(PGUIColorTransformID::Count)> m_ColorTransforms;
    mutable std::array<PBrush, std::to_underlying(PGUIColorID::Count)> m_Brushes;
    mutable std::array<Ptr<const PViewRenderer>, std::to_underlying(PGUIComponentID::Count)> m_Renderers;
};
