// This file is part of PadOS.
//
// Copyright (c) 2026 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////

#pragma once

#include <array>

#include <GUI/Style/DropdownMenuStyleData.h>
#include <GUI/Style/GUIStyle.h>
#include <GUI/Style/ViewRenderer.h>

class PViewRendererDropdownMenu : public PViewRenderer
{
public:
    static constexpr PGUIComponentID COMPONENT_ID = PGUIComponentID::DropdownMenu;

    virtual void PropertyChanged(PView& target, PDropdownMenuProperties properties, PtrTarget* context) const = 0;
    virtual PRect GetEditorFrame(const PView& target, PtrTarget* context) const = 0;
    virtual bool HitTest(const PView& target, const PPoint& position, PtrTarget* context) const = 0;

    static PGUIColorID GetBackgroundColorID(const PDropdownMenuStyleData& data) { return BACKGROUND_COLORS[GetColorIndex(data)]; }
    static PGUIColorID GetTextColorID(const PDropdownMenuStyleData& data) { return TEXT_COLORS[GetColorIndex(data)]; }

protected:
    static void UpdateStateTransforms(PView& target, const PDropdownMenuStyleData& data)
    {
        const PGUIStyle& style = *target.GetStyle();
        if (!data.IsEnabled)
        {
            target.SetColorTransform(style.GetColorTransform(PGUIColorTransformID::ForegroundDisabled));
            target.SetBackgroundColorTransform(style.GetColorTransform(PGUIColorTransformID::BackgroundDisabled));
        }
        else if (!data.IsOpen && data.IsPointerOver)
        {
            target.SetColorTransform(style.GetColorTransform(PGUIColorTransformID::ForegroundHovered));
            target.SetBackgroundColorTransform(style.GetColorTransform(PGUIColorTransformID::BackgroundHovered));
        }
        else
        {
            target.SetColorTransform(PColorTransform::identity);
            target.SetBackgroundColorTransform(PColorTransform::identity);
        }
    }

private:
    static size_t GetColorIndex(const PDropdownMenuStyleData& data)
    {
        const size_t state = (data.IsEnabled && data.IsOpen) ? 1 : 0;
        return state + (data.IsReadOnly ? 0 : BACKGROUND_COLORS.size() / 2);
    }

    // Normal and open, then the corresponding editable states.
    static constexpr std::array<PGUIColorID, 4> BACKGROUND_COLORS =
    {
        PGUIColorID::DropdownBackgroundNormal,
        PGUIColorID::DropdownBackgroundPressed,
        PGUIColorID::DropdownBackgroundEditableNormal,
        PGUIColorID::DropdownBackgroundEditablePressed
    };

    static constexpr std::array<PGUIColorID, 4> TEXT_COLORS =
    {
        PGUIColorID::DropdownTextNormal,
        PGUIColorID::DropdownTextPressed,
        PGUIColorID::DropdownTextEditableNormal,
        PGUIColorID::DropdownTextEditablePressed
    };
};
