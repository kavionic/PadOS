// This file is part of PadOS.
//
// Copyright (c) 2026 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////

#pragma once

#include <stddef.h>
#include <stdint.h>

namespace kernel
{

struct USBHIDReportField;

class USBHIDFieldDecoder
{
public:
    USBHIDFieldDecoder() = default;
    explicit USBHIDFieldDecoder(const USBHIDReportField& field);

    size_t  GetRequiredLength() const { return m_ByteOffset + m_ByteCount; }
    bool    ExtractUnsignedValue(const uint8_t* report, size_t length, uint32_t& outValue) const;
    bool    ExtractSignedValue(const uint8_t* report, size_t length, int32_t& outValue) const;

    // The caller must supply at least GetRequiredLength() bytes. An absent
    // or unsupported field requires no bytes and always reads as zero.
    uint32_t    ExtractUnsignedValueUnchecked(const uint8_t* report) const;
    int32_t     ExtractSignedValueUnchecked(const uint8_t* report) const;

private:
    uint32_t LoadLeftAlignedValue(const uint8_t* report) const;

    size_t  m_ByteOffset    = 0;
    uint8_t m_ByteCount     = 0;
    uint8_t m_LeftShift     = 0;
    uint8_t m_RightShift    = 0;
    bool    m_IsSigned      = false;
};

} // namespace kernel
