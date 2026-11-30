// This file is part of PadOS.
//
// Copyright (c) 2026 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////

#pragma once

#include <array>

#include <GUI/Color.h>

// Affine RGB transform in row-major order. Offsets use normalized color
// units, where 1.0 is full intensity. Alpha is preserved.
class PColorTransform
{
public:
    static const PColorTransform identity;

    constexpr PColorTransform() noexcept = default;
    constexpr explicit PColorTransform(const std::array<float, 12>& matrix) noexcept : m_Matrix(matrix), m_IsIdentity(matrix == IDENTITY_MATRIX) {}

    constexpr const std::array<float, 12>& GetMatrix() const noexcept { return m_Matrix; }
    constexpr bool IsIdentity() const noexcept { return m_IsIdentity; }
    bool IsFinite() const noexcept;

    PALWAYS_INLINE PColor Transform(PColor color) const noexcept
    {
        const float red = float(color.GetRed());
        const float green = float(color.GetGreen());
        const float blue = float(color.GetBlue());

        return PColor(
            ConvertComponent(m_Matrix[0] * red + m_Matrix[1] * green + m_Matrix[2] * blue + m_Matrix[3] * 255.0f),
            ConvertComponent(m_Matrix[4] * red + m_Matrix[5] * green + m_Matrix[6] * blue + m_Matrix[7] * 255.0f),
            ConvertComponent(m_Matrix[8] * red + m_Matrix[9] * green + m_Matrix[10] * blue + m_Matrix[11] * 255.0f),
            color.GetAlpha());
    }

    // Compose without intermediate clamping: lhs * rhs applies rhs first.
    PColorTransform operator*(const PColorTransform& rhs) const noexcept;
    constexpr bool operator==(const PColorTransform& rhs) const noexcept = default;

private:
    static PALWAYS_INLINE uint8_t ConvertComponent(float value) noexcept
    {
        // Test before conversion so infinities and NaNs cannot reach a cast.
        if (!(value > 0.0f)) {
            value = 0.0f;
        } else if (value >= 255.0f) {
            value = 255.0f;
        }
        return uint8_t(value + 0.5f);
    }

    static constexpr std::array<float, 12> IDENTITY_MATRIX = {
        1.0f, 0.0f, 0.0f, 0.0f,
        0.0f, 1.0f, 0.0f, 0.0f,
        0.0f, 0.0f, 1.0f, 0.0f
    };

    std::array<float, 12> m_Matrix = IDENTITY_MATRIX;
    bool m_IsIdentity = true;
};
