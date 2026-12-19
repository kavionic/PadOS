// This file is part of PadOS.
//
// Copyright (c) 2022-2026 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////
// Created: 13.06.2022 23:00


#pragma once

#include <array>
#include <cstdlib>
#include <limits>
#include <memory>
#include <vector>

#include <stdint.h>

#include <Kernel/KThread.h>
#include <Kernel/KMutex.h>
#include <Kernel/KConditionVariable.h>
#include <Signals/SignalTarget.h>
#include <Utils/CircularBuffer.h>

#include <Kernel/USB/USBEndpointState.h>
#include <Kernel/USB/USBProtocol.h>
#include <Kernel/USB/USBCommon.h>
#include <Kernel/USB/USBHostControl.h>
#include <Kernel/USB/USBHostEnumerator.h>
#include <Kernel/USB/USBHostHub.h>
#include <Kernel/USB/DevFS/USBDeviceRegistry.h>

class PString;
struct PUSBHostPipeInfo;

namespace kernel
{
class USBDriver;
class USBClassDriverHost;

namespace USBConfig
{
#if defined(STM32H7)
// Upper bound per host controller. Each driver reports its own pipe count.
inline constexpr size_t MAX_HOST_PIPES = 32;
#endif
}

using USB_TransactionCallback = std::function<void(USB_PipeIndex pipeIndex, USB_URBState urbState, size_t transactionLength)>;
using USBHostReceiveBuffer = std::unique_ptr<uint8_t[], decltype(&std::free)>;

enum class USBH_InitialTransactionPID : uint8_t
{
    Setup,
    Data
};

enum class USBHostEventID : uint8_t
{
    None,
    DeviceConnected,
    DeviceAttached,
    DeviceDetached,
    DeviceDisconnected,
    ReEnumerate,
    URBStateChanged
};

#if PADOS_OPT_DEBUG_USB_DIAGNOSTICS
struct USBHostPipeDiagnostics
{
    uint32_t SubmitCount = 0;
    uint32_t SubmitFailureCount = 0;
    uint32_t IRQDoneCount = 0;
    uint32_t IRQNotReadyCount = 0;
    uint32_t IRQStallCount = 0;
    uint32_t IRQErrorCount = 0;
    uint32_t HandledDoneCount = 0;
    uint32_t HandledNotReadyCount = 0;
    uint32_t HandledStallCount = 0;
    uint32_t HandledErrorCount = 0;
    uint32_t EventQueuedCount = 0;
    uint32_t EventDequeuedCount = 0;
    uint32_t EventOverwriteCount = 0;
    uint32_t PendingIRQStoredCount = 0;
    uint32_t PendingIRQDequeuedCount = 0;
};
#endif // PADOS_OPT_DEBUG_USB_DIAGNOSTICS

struct USBHostPipeData
{
    USBHostPipeData(uint8_t endpointAddr = 0, bool allocated = false) noexcept : EndpointAddr(endpointAddr), Claimed(allocated) {}

    USB_TransactionCallback TransactionCallback;
    uint8_t                 EndpointAddr = 0;
    uint8_t                 DeviceAddress = 0;
    USB_Speed               Speed = USB_Speed::FULL;
    USB_TransferType        EndpointType = USB_TransferType::CONTROL;
    size_t                  MaxPacketSize = 0;
    size_t                  PendingIRQTransferLength = 0;
    uint32_t                PendingIRQSubmissionGeneration = 0;
    uint32_t                SubmissionGeneration = 0;
    USB_URBState            PendingIRQURBState = USB_URBState::Idle;
    USB_URBState            URBState = USB_URBState::Idle;
    bool                    Claimed = false;
#if PADOS_OPT_DEBUG_USB_DIAGNOSTICS
    USBHostPipeDiagnostics  Diagnostics;
#endif // PADOS_OPT_DEBUG_USB_DIAGNOSTICS
};

class USBDeviceNode
{
public:
    uint8_t         m_Address               = 0;
    uint8_t         m_ParentHubAddress      = 0;
    uint8_t         m_ParentHubPort         = 0;
    uint8_t         m_SelectedConfiguration = 0;
    bool            m_SupportRemoteWakeup   = false;
    bool            m_SelfPowered           = false;
    bool            m_IsConnected           = false;
    bool            m_IsConfigured          = false;
    bool            m_IsHub                 = false;
    USB_Speed       m_Speed                 = USB_Speed::FULL;

    PString         m_ManufacturerString;
    PString         m_ProductString;
    PString         m_SerialNumberString;
    USB_DescDevice  m_DeviceDesc;
    std::vector<uint8_t> m_ConfigurationDescriptor;

    USB_PipeIndex   m_HubStatusPipe         = USB_INVALID_PIPE;
    uint8_t         m_HubStatusEndpoint     = USB_INVALID_ENDPOINT;
    size_t          m_HubStatusEndpointSize = 0;
    uint8_t         m_HubPortCount          = 0;
    uint16_t        m_HubPowerOnDelayMS     = 0;
    std::vector<uint8_t> m_HubStatusBuffer;
};

struct USBHostEvent
{
    USBHostEvent(USBHostEventID eventID = USBHostEventID::None) : EventID(eventID) {}

    size_t          TransferLength = 0;
    uint32_t        SubmissionGeneration = 0;
    USBHostEventID  EventID;
    USB_URBState    URBState = USB_URBState::Idle;
    uint16_t        PipeIndex = 0;
};

static_assert(sizeof(USBHostEvent) == 12);


class USBHost : public KThread, public SignalTarget
{
public:
    USBHost();
    ~USBHost();

    // From Thread:
    virtual void* Run() override;

    bool Setup(USBDriver* driver, int threadPriority);
    void Shutdown();

    USBHostControl& GetControlHandler();
    USBDeviceNode*  CreateDeviceNode();
    USBDeviceNode*  GetDevice(uint8_t deviceAddr);
    USBDeviceNode*  GetHubDevice(USB_PipeIndex pipeIndex);
    USBDeviceNode*  GetDeviceOnHubPort(uint8_t hubAddress, uint8_t portIndex);

    void            RestartDeviceInitialization();

    bool            AddClassDriver(Ptr<USBClassDriverHost> pclass);
    bool            Enumerate();
    bool            EnumeratePortDevice(uint8_t hubAddress, uint8_t portIndex, USB_Speed speed);
    bool            ReEnumerate();

    bool            IsPortEnabled();
    // Interrupt IN pipes take the endpoint descriptor's unmodified bInterval.
    bool            OpenPipe(
        USB_PipeIndex pipeIndex,
        uint8_t endpointAddr,
        uint8_t deviceAddr,
        USB_Speed speed,
        USB_TransferType endpointType,
        size_t maxPacketSize,
        uint8_t interval = 0);
    bool            ClosePipe(USB_PipeIndex pipeIndex);
    bool            CancelPipe(USB_PipeIndex pipeIndex);
    USB_URBState    GetURBState(USB_PipeIndex pipeIndex);
    bool            SetDataToggle(USB_PipeIndex pipeIndex, bool toggle);
    bool            GetDataToggle(USB_PipeIndex pipeIndex);
    bool            GetPipeInfo(uint8_t deviceAddress, uint8_t endpointAddr, PUSBHostPipeInfo* outInfo) const;
#if PADOS_OPT_DEBUG_USB_DIAGNOSTICS
    size_t          GetPipeDebugEntryCount(uint8_t deviceAddress, uint8_t endpointAddr) const;
    bool            GetPipeDebugEntryLabel(uint8_t deviceAddress, uint8_t endpointAddr, size_t entryIndex, PString* outLabel) const;
    bool            GetPipeDebugEntryValue(uint8_t deviceAddress, uint8_t endpointAddr, size_t entryIndex, PString* outValue) const;
#endif // PADOS_OPT_DEBUG_USB_DIAGNOSTICS

    // The returned capacity includes cache padding. Submit only the requested payload length.
    static USBHostReceiveBuffer AllocateReceiveBuffer(size_t length, size_t& receiveCapacity);

    // receiveCapacity follows USB_TransferSegment::ReceiveCapacity; ignored for transmit.
    bool            SubmitURB(USB_PipeIndex pipeIndex, USB_RequestDirection direction,
        USB_TransferType enpointType, USBH_InitialTransactionPID initialPID, void* buffer, size_t length,
        USB_TransactionCallback&& callback, size_t receiveCapacity = 0);
    bool            SubmitVectorURB(USB_PipeIndex pipeIndex, USB_RequestDirection direction, USB_TransferType endpointType, USBH_InitialTransactionPID initialPID, const USB_TransferSegment* segments, size_t segmentCount, size_t length, USB_TransactionCallback&& callback);
    bool            ControlSendSetup(USB_PipeIndex pipeIndex, USB_ControlRequest* request, USB_TransactionCallback&& callback);
    bool            ControlSendData(USB_PipeIndex pipeIndex, void* buffer, size_t length, USB_TransactionCallback&& callback);
    bool            ControlReceiveData(USB_PipeIndex pipeIndex, void* buffer, size_t length, USB_TransactionCallback&& callback);
    bool            BulkSendData(USB_PipeIndex pipeIndex, void* buffer, size_t length, USB_TransactionCallback&& callback);
    bool            BulkReceiveData(USB_PipeIndex pipeIndex, void* buffer, size_t length,
        USB_TransactionCallback&& callback, size_t receiveCapacity = 0);
    bool            BulkSendVectorData(USB_PipeIndex pipeIndex, const USB_TransferSegment* segments, size_t segmentCount, size_t length, USB_TransactionCallback&& callback);
    bool            BulkReceiveVectorData(USB_PipeIndex pipeIndex, const USB_TransferSegment* segments, size_t segmentCount, size_t length, USB_TransactionCallback&& callback);
    bool            InterruptReceiveData(USB_PipeIndex pipeIndex, void* buffer, size_t length, USB_TransactionCallback&& callback);
    bool            InterruptReceiveData(USB_PipeIndex pipeIndex, const USB_TransferSegment& segment, USB_TransactionCallback&& callback);
    bool            InterruptSendData(USB_PipeIndex pipeIndex, void* buffer, size_t length, USB_TransactionCallback&& callback);
    bool            IsochronousReceiveData(USB_PipeIndex pipeIndex, void* buffer, size_t length, USB_TransactionCallback&& callback);
    bool            IsochronousSendData(USB_PipeIndex pipeIndex, void* buffer, size_t length, USB_TransactionCallback&& callback);
    USB_PipeIndex   AllocPipe(uint8_t endpointAddr);
    void            FreePipe(USB_PipeIndex pipeIndex);

    bool            ConfigureDevice(const USB_DescConfiguration* configDesc, uint8_t deviceAddr);
    void            FinishDeviceConfiguration(uint8_t deviceAddr);

    void            CloseDevice(uint8_t deviceAddr);


    KMutex& GetMutex() { return m_Mutex; }

    Signal<void, bool>              SignalConnectionChanged;
    VFConnector<uint8_t, USBHost*>  VFSelectConfiguration;

private:
    friend class USBHostCDCReceiveTest;

    enum class RootPortInitializationState : uint8_t
    {
        Idle,
        WaitingForPortReset,
        ResettingPort,
        WaitingForDeviceAttach,
        WaitingForEnumeration
    };

    static constexpr TimeValNanos HOST_START_DELAY        = TimeValNanos::FromMilliseconds(200);
    // Hold reset for 100ms to accommodate devices that need more than the 10ms USB minimum.
    static constexpr TimeValNanos PORT_RESET_DURATION     = TimeValNanos::FromMilliseconds(100);
    static constexpr TimeValNanos DEVICE_ATTACH_TIMEOUT   = TimeValNanos::FromSeconds(1.0);
    static constexpr TimeValNanos ENUMERATION_START_DELAY = TimeValNanos::FromMilliseconds(100);

    static constexpr size_t PIPES_PER_MASK  = std::numeric_limits<uint32_t>::digits;
    static constexpr size_t PIPE_MASK_COUNT = (USBConfig::MAX_HOST_PIPES + PIPES_PER_MASK - 1) / PIPES_PER_MASK;

    static constexpr size_t     GetPipeMaskIndex(size_t pipeIndex) { return (PIPE_MASK_COUNT == 1) ? 0 : pipeIndex / PIPES_PER_MASK; }
    static constexpr uint32_t   GetPipeBit(size_t pipeIndex) { return 0x01u << (pipeIndex % PIPES_PER_MASK); }

    static bool         IsTerminalURBState(USB_URBState urbState);
    bool                PushEvent(USBHostEventID eventID, bool clearQueue = false);
    bool                PushEvent(const USBHostEvent& event, bool clearQueue = false);
    bool                PopEvent(USBHostEvent& event);
    void                DiscardPendingURBState(size_t pipeIndex);
    inline bool         PopPendingURBStateChanged(USBHostEvent& event);
    inline TimeValNanos GetNextEventDeadline() const;
    void                HandleClassDriverDeadlines(TimeValNanos currentTime);

    void                SetRootPortInitializationDeadline(RootPortInitializationState state, TimeValNanos delay);
    void                CancelRootPortInitialization();
    void                HandleRootPortConnected();
    void                HandleRootPortAttached();
    void                HandleRootPortInitializationDeadline(TimeValNanos currentTime);

    void                Reset();
    bool                Stop();
    bool                CloseActiveClassDrivers();
    void                HandleDeviceDisconnected();
    void                PrepareDevice0(USB_Speed speed, uint8_t parentHubAddress, uint8_t parentHubPort);
    void                CloseDeviceClassDrivers(uint8_t deviceAddr);

    USBHostPipeData*    GetPipeData(USB_PipeIndex pipeIndex);
    const USBHostPipeData* GetPipeData(USB_PipeIndex pipeIndex) const;
    const USBHostPipeData* FindPipeData(uint8_t deviceAddress, uint8_t endpointAddr, USB_PipeIndex* outPipeIndex) const;
#if PADOS_OPT_DEBUG_USB_DIAGNOSTICS
    bool                GetPipeDebugEntryString(uint8_t deviceAddress, uint8_t endpointAddr, size_t entryIndex, bool readValue, PString* outString) const;
#endif // PADOS_OPT_DEBUG_USB_DIAGNOSTICS

    void SetupClassDrivers(uint8_t deviceAddr);

    void HandleEnumerationDone(bool result, uint8_t deviceAddr);
    void HandleSetConfigurationResult(bool result, uint8_t deviceAddr);
    void HandleSetWakeupFeatureResult(bool result, uint8_t deviceAddr);
    void HandleURBStateChanged(USB_PipeIndex pipeIndex, USB_URBState urbState, size_t transferLength, uint32_t submissionGeneration);

    bool IRQDeviceConnected();
    void IRQDeviceDisconnected();
    void IRQPortEnableChange(bool isEnabled);
    void IRQStartOfFrame();
    void IRQPipeURBStateChanged(USB_PipeIndex pipeIndex, USB_URBState urbState, size_t length);

    USBHostControl                          m_ControlHandler;
    USBHostEnumerator                       m_Enumerator;
    USBHostHub                              m_HubHandler;
    USBDeviceRegistry                       m_DeviceRegistry;
    USBDriver*                              m_Driver = nullptr;

    KMutex                                  m_Mutex;
    KConditionVariable                      m_EventQueueCondition;
    PCircularBuffer<USBHostEvent, 256>       m_EventQueue;
#if PADOS_OPT_DEBUG_USB_DIAGNOSTICS
    uint32_t                                m_EventQueueOverflowCount = 0;
#endif // PADOS_OPT_DEBUG_USB_DIAGNOSTICS

    USBDeviceNode                           m_Device0;
    std::vector<USBDeviceNode>              m_Devices;

    std::vector<Ptr<USBClassDriverHost>>    m_ClassDrivers;
    std::vector<USBClassDriverHost*>        m_StartOfFrameDrivers;
    std::vector<USBClassDriverHost*>        m_DeadlineDrivers;
    std::vector<USBHostPipeData>            m_Pipes;
    // A pipe's pending IRQ fields are valid only while its bit is set.
    std::array<uint32_t, PIPE_MASK_COUNT>   m_PendingURBMasks = {};

    // Cache the earliest class deadline before entering the IRQ-disabled wait.
    TimeValNanos m_ClassDriverDeadline = TimeValNanos::infinit;

    TimeValNanos                            m_RootPortInitializationDeadline = TimeValNanos::infinit;
    RootPortInitializationState             m_RootPortInitializationState    = RootPortInitializationState::Idle;
    uint8_t                                 m_ResetErrorCount                = 0;
    uint8_t                                 m_EnumErrorCount                 = 0;
    bool                                    m_PortEnabled                    = false;
};


} // namespace kernel
