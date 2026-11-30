// This file is part of PadOS.
//
// Copyright (c) 2026 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////

#include <GUI/ColorTransform.h>
#include <Math/Misc.h>

const PColorTransform PColorTransform::identity;

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

bool PColorTransform::IsFinite() const noexcept
{
    for (float coefficient : m_Matrix)
    {
        if (!PMath::is_finite(coefficient)) {
            return false;
        }
    }
    return true;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PColorTransform PColorTransform::operator*(const PColorTransform& rhs) const noexcept
{
    std::array<float, 12> matrix;
    for (size_t row = 0; row < 3; ++row)
    {
        const size_t rowOffset = row * 4;
        for (size_t column = 0; column < 3; ++column)
        {
            matrix[rowOffset + column] = m_Matrix[rowOffset] * rhs.m_Matrix[column]
                + m_Matrix[rowOffset + 1] * rhs.m_Matrix[4 + column]
                + m_Matrix[rowOffset + 2] * rhs.m_Matrix[8 + column];
        }
        matrix[rowOffset + 3] = m_Matrix[rowOffset] * rhs.m_Matrix[3]
            + m_Matrix[rowOffset + 1] * rhs.m_Matrix[7]
            + m_Matrix[rowOffset + 2] * rhs.m_Matrix[11] + m_Matrix[rowOffset + 3];
    }
    return PColorTransform(matrix);
}
