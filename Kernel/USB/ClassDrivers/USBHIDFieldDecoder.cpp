// This file is part of PadOS.
//
// Copyright (c) 2026 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////

#include <Kernel/USB/ClassDrivers/USBHIDFieldDecoder.h>
#include <Kernel/USB/ClassDrivers/USBHIDReportParser.h>
#include <System/Endian.h>
#include <Utils/Utils.h>

namespace kernel
{

///////////////////////////////////////////////////////////////////////////////

USBHIDFieldDecoder::USBHIDFieldDecoder(const USBHIDReportField& field)
{
    if (field.BitSize == 0 || field.BitSize > 32) {
        return;
    }

    // Place the most significant field bit at bit 31. The final right
    // shift then performs either zero extension or sign extension.
    const size_t endBit = field.BitOffset % 8 + field.BitSize;
    m_ByteOffset = field.BitOffset / 8;
    m_ByteCount = uint8_t((endBit + 7) / 8);
    m_LeftShift = uint8_t(((endBit > 32) ? 40 : 32) - endBit);
    m_RightShift = uint8_t(32 - field.BitSize);
    m_IsSigned = field.LogicalMinimum < 0;
}

///////////////////////////////////////////////////////////////////////////////

bool USBHIDFieldDecoder::ExtractUnsignedValue(const uint8_t* report, size_t length, uint32_t& outValue) const
{
    if (report == nullptr || m_ByteCount == 0 || length < GetRequiredLength())
    {
        outValue = 0;
        return false;
    }
    outValue = ExtractUnsignedValueUnchecked(report);
    return true;
}

///////////////////////////////////////////////////////////////////////////////

bool USBHIDFieldDecoder::ExtractSignedValue(const uint8_t* report, size_t length, int32_t& outValue) const
{
    if (report == nullptr || m_ByteCount == 0 || length < GetRequiredLength()) {
        return false;
    }
    outValue = ExtractSignedValueUnchecked(report);
    return true;
}

///////////////////////////////////////////////////////////////////////////////

uint32_t USBHIDFieldDecoder::ExtractUnsignedValueUnchecked(const uint8_t* report) const
{
    return LoadLeftAlignedValue(report) >> m_RightShift;
}

///////////////////////////////////////////////////////////////////////////////

int32_t USBHIDFieldDecoder::ExtractSignedValueUnchecked(const uint8_t* report) const
{
    const uint32_t value = LoadLeftAlignedValue(report);
    return m_IsSigned ? (int32_t(value) >> m_RightShift) : int32_t(value >> m_RightShift);
}

///////////////////////////////////////////////////////////////////////////////

uint32_t USBHIDFieldDecoder::LoadLeftAlignedValue(const uint8_t* report) const
{
    const uint8_t* data = report + m_ByteOffset;
    switch (m_ByteCount)
    {
        case 1: return uint32_t(data[0]) << m_LeftShift;
        case 2: return uint32_t(PLittleEndianToHost(unaligned_read<uint16_t>(data))) << m_LeftShift;
        case 3: return (PLittleEndianToHost(unaligned_read<uint16_t>(data)) | (uint32_t(data[2]) << 16)) << m_LeftShift;
        case 4: return PLittleEndianToHost(unaligned_read<uint32_t>(data)) << m_LeftShift;
        case 5:
        {
            // The upper four bytes leave 1 to 7 low bits to fill from the first byte.
            const uint32_t high = PLittleEndianToHost(unaligned_read<uint32_t>(data + 1));
            return (high << m_LeftShift) | (uint32_t(data[0]) >> (8 - m_LeftShift));
        }
        default: return 0;
    }
}

} // namespace kernel
