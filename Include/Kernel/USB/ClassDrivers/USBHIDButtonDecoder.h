// This file is part of PadOS.
//
// Copyright (c) 2026 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////

#pragma once

#include <vector>

#include <stddef.h>
#include <stdint.h>

#include <Kernel/USB/ClassDrivers/USBHIDFieldDecoder.h>

namespace kernel
{

class USBHIDButtonDecoder
{
public:
    // Add variable button fields from one report. Usages 1 through 32
    // correspond to bits 0 through 31 in the returned mask.
    void        AddButton(const USBHIDReportField& field);
    size_t      GetRequiredLength() const { return m_RequiredLength; }
    uint32_t    GetButtonFlags(const uint8_t* report, size_t length) const;

    // The caller must supply at least GetRequiredLength() bytes.
    uint32_t GetButtonFlagsUnchecked(const uint8_t* report) const;

private:
    struct ButtonGroup
    {
        size_t  ByteOffset;
        uint8_t Mask;
        uint8_t RightShift;
        uint8_t LeftShift;
    };

    struct MultiBitButton
    {
        USBHIDFieldDecoder  Decoder;
        uint32_t            Flag;
    };

    template<bool TCheckLength>
    uint32_t Decode(const uint8_t* report, size_t length) const;

    std::vector<ButtonGroup>    m_Groups;
    std::vector<MultiBitButton> m_MultiBitButtons;
    size_t                      m_RequiredLength = 0;
};

} // namespace kernel
