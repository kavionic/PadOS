// This file is part of PadOS.
//
// Copyright (c) 2026 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////

#pragma once

#include <array>
#include <bitset>
#include <utility>

#include <GUI/ColorTransform.h>
#include <GUI/GUIDefines.h>
#include <GUI/Style/ViewRenderer.h>

enum class PGUIColorID : uint8_t
{
    // Text and graphics drawn on the style's background.
    Foreground,
    // Flat background color; the corresponding brush may be textured.
    Background,
    FrameBorder,
    BevelHighlight,
    BevelLight,
    BevelDark,
    BevelShadow,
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
    // Each level transforms Background directly; levels are not cumulative.
    BackgroundL1,
    BackgroundL2,
    BackgroundL3,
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

    // Insets reserve the border band. Transparent frames leave the inner rectangle untouched.
    virtual PRect GetFrameInsets(PGUIFrameStyle frameStyle, PGUIFrameMode mode) const;

    // Filled frames use the current drawing brush inside the border, or the style's default fill when no brush is selected.
    // The frame does not change persistent background bindings or drawing properties.
    virtual void DrawFrame(PView& target, const PRect& frame, PGUIFrameStyle frameStyle, PGUIFrameMode mode) const;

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
    // CreateRenderer may populate several slots from one resource. CacheRenderer preserves
    // explicit selections, including a null renderer requesting the default.
    virtual void    CreateRenderer(PGUIComponentID componentID, PApplication* application) const {}
    void            CacheRenderer(PGUIComponentID componentID, Ptr<const PViewRenderer> renderer) const noexcept;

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

    // A configured null slot selects the default even when a related renderer is loaded later.
    mutable std::array<Ptr<const PViewRenderer>, std::to_underlying(PGUIComponentID::Count)>    m_Renderers;
    mutable std::bitset<std::to_underlying(PGUIComponentID::Count)>                             m_ConfiguredRenderers;
};
