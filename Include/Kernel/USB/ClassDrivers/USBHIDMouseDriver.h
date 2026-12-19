// This file is part of PadOS.
//
// Copyright (c) 2026 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////

#pragma once

#include <optional>
#include <vector>

#include <stdint.h>

#include <GUI/GUIEvent.h>
#include <Kernel/USB/ClassDrivers/USBHIDButtonDecoder.h>
#include <Kernel/USB/ClassDrivers/USBHIDDriver.h>
#include <Kernel/USB/ClassDrivers/USBHIDFieldDecoder.h>
#include <Kernel/USB/ClassDrivers/USBHIDReportParser.h>

namespace kernel
{

class USBHIDMouseDriver : public USBHIDDriver
{
public:
    static int Probe(const USBHIDInterfaceInfo& interfaceInfo);

    explicit USBHIDMouseDriver(USBHostHIDInterface& hidInterface);
    virtual ~USBHIDMouseDriver() override;

    virtual void    Startup() override;
    virtual void    Close() override;
    virtual void    HandleReport(const uint8_t* report, size_t length) override;
    virtual void    HandleDeadline(TimeValNanos currentTime) override;

private:
    struct MouseReportLayout
    {
        uint8_t                         ReportID = 0;
        std::vector<USBHIDReportField>  ButtonFields;
        std::optional<USBHIDReportField> DeltaPositionXField;
        std::optional<USBHIDReportField> DeltaPositionYField;
        std::optional<USBHIDReportField> WheelField;
    };

    struct MouseReportDecoder
    {
        USBHIDButtonDecoder Buttons;
        USBHIDFieldDecoder  DeltaPositionX;
        USBHIDFieldDecoder  DeltaPositionY;
        USBHIDFieldDecoder  Wheel;
        size_t              RequiredLength  = 0;
        uint8_t             ReportID        = 0;
    };

    void    HandleButtonChanges(uint32_t buttons);
    bool    HasPendingMove() const { return m_PendingDeltaX != 0 || m_PendingDeltaY != 0; }
    void    FlushPendingMove();

    void    EmitButtonEvent(PMouseButton button, PPointerButtonMask buttons, bool pressed);
    void    EmitMoveEvent(TimeValNanos currentTime);
    void    EmitWheelEvent(int deltaWheel, PPointerButtonMask buttons);

    bool BuildReportLayout();
    bool BuildDescriptorReportLayout(const USBHIDReportDescriptor& reportDescriptor);
    static bool HasDescriptorReportLayout(const USBHIDReportDescriptor& reportDescriptor);
    static void BuildDescriptorReportLayouts(const USBHIDReportDescriptor& reportDescriptor, std::vector<MouseReportLayout>& reportLayouts);
    void BuildBootReportLayout();
    static const MouseReportLayout* FindBestReportLayout(const std::vector<MouseReportLayout>& reportLayouts);
    static int GetReportLayoutScore(const MouseReportLayout& reportLayout);

    void                PrepareReportDecoder(const MouseReportLayout& layout);
    PPointerButtonMask  GetPointerButtons(uint32_t buttonFlags) const;

    static bool IsMouseApplicationField(const USBHIDReportField& field);
    static bool IsButtonField(const USBHIDReportField& field);
    static bool IsDeltaPositionXField(const USBHIDReportField& field);
    static bool IsDeltaPositionYField(const USBHIDReportField& field);
    static bool IsWheelField(const USBHIDReportField& field);
    static PMouseButton GetButton(uint32_t buttonUsage);
    static uint32_t GetButtonFlag(uint32_t buttonUsage);
    static MouseReportLayout& GetOrCreateReportLayout(std::vector<MouseReportLayout>& reportLayouts, uint8_t reportID);
    static void LogReport(const uint8_t* report, size_t length);

    TimeValNanos        m_NextMoveTime      = TimeValNanos::zero;
    int32_t             m_PendingDeltaX     = 0;
    int32_t             m_PendingDeltaY     = 0;
    int32_t             m_SourceID          = -1;
    uint32_t            m_PreviousButtons   = 0;
    bool                m_HasReportLayout   = false;
    MouseReportDecoder  m_ReportDecoder;
};

} // namespace kernel
