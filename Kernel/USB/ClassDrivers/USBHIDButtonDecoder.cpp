// This file is part of PadOS.
//
// Copyright (c) 2026 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////

#include <algorithm>

#include <Kernel/USB/ClassDrivers/USBHIDButtonDecoder.h>
#include <Kernel/USB/ClassDrivers/USBHIDReportParser.h>

namespace kernel
{

///////////////////////////////////////////////////////////////////////////////

void USBHIDButtonDecoder::AddButton(const USBHIDReportField& field)
{
    if (field.Usage < 1 || field.Usage > 32 || field.BitSize == 0 || field.BitSize > 32) {
        return;
    }

    const uint32_t targetBit = field.Usage - 1;
    if (field.BitSize == 1)
    {
        const size_t    byteOffset  = field.BitOffset / 8;
        const uint32_t  sourceBit   = field.BitOffset % 8;
        const uint8_t   mask        = uint8_t(1u << sourceBit);
        const uint8_t   rightShift  = (sourceBit > targetBit) ? uint8_t(sourceBit - targetBit) : 0;
        const uint8_t   leftShift   = (targetBit > sourceBit) ? uint8_t(targetBit - sourceBit) : 0;

        // Consecutive fields with the same shift can share a masked load even across gaps.
        if (!m_Groups.empty())
        {
            ButtonGroup& group = m_Groups.back();
            if (group.ByteOffset == byteOffset && group.RightShift == rightShift && group.LeftShift == leftShift)
            {
                group.Mask |= mask;
                return;
            }
        }
        m_Groups.push_back({ byteOffset, mask, rightShift, leftShift });
        m_RequiredLength = std::max(m_RequiredLength, byteOffset + 1);
    }
    else
    {
        const USBHIDFieldDecoder decoder(field);
        m_MultiBitButtons.push_back({ decoder, 1u << targetBit });
        m_RequiredLength = std::max(m_RequiredLength, decoder.GetRequiredLength());
    }
}

///////////////////////////////////////////////////////////////////////////////

uint32_t USBHIDButtonDecoder::GetButtonFlags(const uint8_t* report, size_t length) const
{
    return (report != nullptr) ? Decode<true>(report, length) : 0;
}

///////////////////////////////////////////////////////////////////////////////

uint32_t USBHIDButtonDecoder::GetButtonFlagsUnchecked(const uint8_t* report) const
{
    return Decode<false>(report, 0);
}

///////////////////////////////////////////////////////////////////////////////

template<bool TCheckLength>
uint32_t USBHIDButtonDecoder::Decode(const uint8_t* report, size_t length) const
{
    uint32_t buttons = 0;
    for (const ButtonGroup& group : m_Groups)
    {
        if (!TCheckLength || group.ByteOffset < length)
        {
            const uint32_t bits = report[group.ByteOffset] & group.Mask;
            buttons |= (bits >> group.RightShift) << group.LeftShift;
        }
    }

    for (const MultiBitButton& button : m_MultiBitButtons)
    {
        if ((!TCheckLength || button.Decoder.GetRequiredLength() <= length) && button.Decoder.ExtractUnsignedValueUnchecked(report) != 0) {
            buttons |= button.Flag;
        }
    }
    return buttons;
}

} // namespace kernel
