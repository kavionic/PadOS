// This file is part of PadOS.
//
// Copyright (c) 2022-2026 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////
// Created: 13.06.2022 23:00

#include <algorithm>
#include <bit>
#if PADOS_OPT_DEBUG_USB_DIAGNOSTICS
#include <iterator>
#endif // PADOS_OPT_DEBUG_USB_DIAGNOSTICS

#include <malloc.h>
#include <string.h>

#include <DeviceControl/USB.h>
#include <System/ExceptionHandling.h>
#include <System/Sections.h>
#include <Utils/String.h>
#include <Utils/Utils.h>
#include <Kernel/KTime.h>
#include <Kernel/KLogging.h>
#include <Kernel/USB/USBHost.h>
#include <Kernel/USB/USBClassDriverHost.h>
#include <Kernel/USB/USBDriver.h>
#include <Kernel/HAL/STM32/USB_STM32.h>
#include <Kernel/USB/USBCommon.h>


namespace kernel
{

#if PADOS_OPT_DEBUG_USB_DIAGNOSTICS
static constexpr const char* USBHOST_PIPE_DEBUG_LABELS[] =
{
    "usbhost.queueLength",
    "usbhost.queueRemainingSpace",
    "usbhost.queueOverflowCount",
    "usbhost.submitCount",
    "usbhost.submitFailureCount",
    "usbhost.irqDoneCount",
    "usbhost.irqNotReadyCount",
    "usbhost.irqStallCount",
    "usbhost.irqErrorCount",
    "usbhost.handledDoneCount",
    "usbhost.handledNotReadyCount",
    "usbhost.handledStallCount",
    "usbhost.handledErrorCount",
    "usbhost.eventQueuedCount",
    "usbhost.eventDequeuedCount",
    "usbhost.eventOverwriteCount",
    "usbhost.pendingIRQStoredCount",
    "usbhost.pendingIRQDequeuedCount"
};

static constexpr size_t USBHOST_PIPE_DEBUG_ENTRY_COUNT = std::size(USBHOST_PIPE_DEBUG_LABELS);

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

static void IncrementUSBHostPipeIRQCounter(USBHostPipeDiagnostics& diagnostics, USB_URBState urbState)
{
    switch (urbState)
    {
        case USB_URBState::Done:
            ++diagnostics.IRQDoneCount;
            break;
        case USB_URBState::NotReady:
            ++diagnostics.IRQNotReadyCount;
            break;
        case USB_URBState::Stall:
            ++diagnostics.IRQStallCount;
            break;
        case USB_URBState::Error:
            ++diagnostics.IRQErrorCount;
            break;
        case USB_URBState::Idle:
            break;
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

static void IncrementUSBHostPipeHandledCounter(USBHostPipeDiagnostics& diagnostics, USB_URBState urbState)
{
    switch (urbState)
    {
        case USB_URBState::Done:
            ++diagnostics.HandledDoneCount;
            break;
        case USB_URBState::NotReady:
            ++diagnostics.HandledNotReadyCount;
            break;
        case USB_URBState::Stall:
            ++diagnostics.HandledStallCount;
            break;
        case USB_URBState::Error:
            ++diagnostics.HandledErrorCount;
            break;
        case USB_URBState::Idle:
            break;
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

static PString FormatUSBHostPipeDebugValue(const USBHostPipeData& pipe, size_t queueLength, size_t queueRemainingSpace, uint32_t queueOverflowCount, size_t entryIndex)
{
    switch (entryIndex)
    {
        case 0:  return PString::format_string("{}", queueLength);
        case 1:  return PString::format_string("{}", queueRemainingSpace);
        case 2:  return PString::format_string("{}", queueOverflowCount);
        case 3:  return PString::format_string("{}", pipe.Diagnostics.SubmitCount);
        case 4:  return PString::format_string("{}", pipe.Diagnostics.SubmitFailureCount);
        case 5:  return PString::format_string("{}", pipe.Diagnostics.IRQDoneCount);
        case 6:  return PString::format_string("{}", pipe.Diagnostics.IRQNotReadyCount);
        case 7:  return PString::format_string("{}", pipe.Diagnostics.IRQStallCount);
        case 8:  return PString::format_string("{}", pipe.Diagnostics.IRQErrorCount);
        case 9:  return PString::format_string("{}", pipe.Diagnostics.HandledDoneCount);
        case 10: return PString::format_string("{}", pipe.Diagnostics.HandledNotReadyCount);
        case 11: return PString::format_string("{}", pipe.Diagnostics.HandledStallCount);
        case 12: return PString::format_string("{}", pipe.Diagnostics.HandledErrorCount);
        case 13: return PString::format_string("{}", pipe.Diagnostics.EventQueuedCount);
        case 14: return PString::format_string("{}", pipe.Diagnostics.EventDequeuedCount);
        case 15: return PString::format_string("{}", pipe.Diagnostics.EventOverwriteCount);
        case 16: return PString::format_string("{}", pipe.Diagnostics.PendingIRQStoredCount);
        case 17: return PString::format_string("{}", pipe.Diagnostics.PendingIRQDequeuedCount);
        default: return PString();
    }
}
#endif // PADOS_OPT_DEBUG_USB_DIAGNOSTICS

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

USBHost::USBHost()
    : KThread("usb_host")
    , m_DeviceRegistry(this, 0)
    , m_Mutex("usb_host", PEMutexRecursionMode_RaiseError)
    , m_EventQueueCondition("usbh_event_queue")
{
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

USBHost::~USBHost()
{
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

bool USBHost::Setup(USBDriver* driver, int threadPriority)
{
    if (m_Driver != nullptr) return true;

    m_Driver = driver;

    m_ControlHandler.Setup(this);
    m_Enumerator.Setup(this);
    m_HubHandler.Setup(this);

    if (!m_StartOfFrameDrivers.empty()) {
        m_Driver->IRQStartOfFrame.Connect(this, &USBHost::IRQStartOfFrame);
    }
    m_Driver->IRQDeviceConnected.Connect(this, &USBHost::IRQDeviceConnected);
    m_Driver->IRQDeviceDisconnected.Connect(this, &USBHost::IRQDeviceDisconnected);
    m_Driver->IRQPortEnableChange.Connect(this, &USBHost::IRQPortEnableChange);
    m_Driver->IRQPipeURBStateChanged.Connect(this, &USBHost::IRQPipeURBStateChanged);

    Reset();

    if (!m_Driver->StartHost())
    {
        return false;
    }
    SetDeleteOnExit(false);
    Start_trw(KSpawnThreadFlag::None, PThreadDetachState_Detached, threadPriority);

    return true;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void USBHost::Shutdown()
{
    Reset();
    m_Driver->StopHost();
    if (!m_StartOfFrameDrivers.empty()) {
        m_Driver->IRQStartOfFrame.Disconnect(this, &USBHost::IRQStartOfFrame);
    }
    m_EventQueue.Clear();
    m_Driver = nullptr;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

USBHostControl& USBHost::GetControlHandler()
{
    return m_ControlHandler;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

USBDeviceNode* USBHost::CreateDeviceNode()
{
    for (size_t index = 0; index < m_Devices.size(); ++index)
    {
        if (!m_Devices[index].m_IsConnected)
        {
            m_Devices[index] = m_Device0;
            USBDeviceNode* device = &m_Devices[index];
            device->m_Address = uint8_t(index + 1);
            device->m_IsConnected = true;
            device->m_IsConfigured = false;
            return device;
        }
    }
    if (m_Devices.size() >= 127) {
        return nullptr;
    }
    m_Devices.emplace_back(m_Device0);
    USBDeviceNode* device = &m_Devices.back();
    device->m_Address = uint8_t(m_Devices.size());
    device->m_IsConnected = true;
    device->m_IsConfigured = false;
    return device;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

USBDeviceNode* USBHost::GetDevice(uint8_t deviceAddr)
{
    if (deviceAddr != 0)
    {
        const size_t index = deviceAddr - 1;
        if (index < m_Devices.size() && m_Devices[index].m_IsConnected) {
            return &m_Devices[index];
        } else {
            return nullptr;
        }
    }
    else
    {
        return &m_Device0;
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

kernel::USBDeviceNode* USBHost::GetHubDevice(USB_PipeIndex pipeIndex)
{
    for (USBDeviceNode& device : m_Devices)
    {
        if (device.m_IsConnected && device.m_IsHub && device.m_HubStatusPipe == pipeIndex) {
            return &device;
        }
    }
    return nullptr;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

USBDeviceNode* USBHost::GetDeviceOnHubPort(uint8_t hubAddress, uint8_t portIndex)
{
    for (USBDeviceNode& device : m_Devices)
    {
        if (device.m_IsConnected && device.m_ParentHubAddress == hubAddress && device.m_ParentHubPort == portIndex) {
            return &device;
        }
    }
    return nullptr;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void* USBHost::Run()
{
    CRITICAL_SCOPE(m_Mutex);
    USBHostEvent event;
    for (;;)
    {
        if (PopEvent(event))
        {
            if (event.EventID != USBHostEventID::URBStateChanged && event.EventID != USBHostEventID::None) {
                kernel_log<PLogSeverity::INFO_LOW_VOL>(
                    LogCategoryUSBHost,
                    "Root event {} at {} ms: enabled={}, initialization={}.",
                    std::to_underlying(event.EventID),
                    kget_monotonic_time().AsMilliseconds(),
                    m_PortEnabled,
                    std::to_underlying(m_RootPortInitializationState)
                );
            }
            switch (event.EventID)
            {
                case USBHostEventID::ReEnumerate:
                    m_PortEnabled = false;
                    CancelRootPortInitialization();
                    [[fallthrough]];
                case USBHostEventID::DeviceConnected:
                    HandleRootPortConnected();
                    break;
                case USBHostEventID::DeviceAttached:
                    HandleRootPortAttached();
                    break;
                case USBHostEventID::DeviceDetached:
                    [[fallthrough]];
                case USBHostEventID::DeviceDisconnected:
                    HandleDeviceDisconnected();
                    break;
                case USBHostEventID::URBStateChanged:
                    HandleURBStateChanged(event.PipeIndex, event.URBState, event.TransferLength, event.SubmissionGeneration);
                    break;
                case USBHostEventID::None:
                    break;
            }
        }

        const TimeValNanos currentTime = kget_monotonic_time();
        if (!m_ControlHandler.HandleRequestTimeout(currentTime)) {
            HandleRootPortInitializationDeadline(currentTime);
        }
        HandleClassDriverDeadlines(currentTime);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void USBHost::RestartDeviceInitialization()
{
    PushEvent(USBHostEventID::ReEnumerate, true);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

bool USBHost::AddClassDriver(Ptr<USBClassDriverHost> driver)
{
    if (driver == nullptr)
    {
        kernel_log<PLogSeverity::ERROR>(LogCategoryUSBHost, "USBHost::AddClassDriver() called with nullptr.");
        return false;
    }
    m_ClassDrivers.push_back(driver);

    driver->Init(this);
    if (driver->NeedsDeadlines()) {
        m_DeadlineDrivers.push_back(ptr_raw_pointer_cast(driver));
    }
    if (driver->NeedsStartOfFrame())
    {
        if (m_Driver == nullptr)
        {
            m_StartOfFrameDrivers.push_back(ptr_raw_pointer_cast(driver));
        }
        else
        {
            USBIRQDisabler irqDisabler(*m_Driver);
            m_StartOfFrameDrivers.push_back(ptr_raw_pointer_cast(driver));
            if (m_StartOfFrameDrivers.size() == 1) {
                m_Driver->IRQStartOfFrame.Connect(this, &USBHost::IRQStartOfFrame);
            }
        }
    }
    return true;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

bool USBHost::Enumerate()
{
    return m_Enumerator.Enumerate(p_bind_method(this, &USBHost::HandleEnumerationDone));
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

bool USBHost::EnumeratePortDevice(uint8_t hubAddress, uint8_t portIndex, USB_Speed speed)
{
    kernel_log<PLogSeverity::INFO_LOW_VOL>(LogCategoryUSBHost, "Enumerating hub {} port {} at {} speed.", hubAddress, portIndex, USB_GetSpeedName(speed));

    if (speed == USB_Speed::LOW && !m_Driver->HostSupportsLowSpeedHubDevices())
    {
        kernel_log<PLogSeverity::WARNING>(
            LogCategoryUSBHost,
            "Skipping low-speed device on hub {} port {}: host driver does not support low-speed devices behind hubs.",
            hubAddress,
            portIndex
        );
        return false;
    }

    PrepareDevice0(speed, hubAddress, portIndex);
    GetControlHandler().AllocPipes(0, speed, (speed == USB_Speed::LOW) ? 8 : 64);
    return Enumerate();
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

bool USBHost::ReEnumerate()
{
    PushEvent(USBHostEventID::ReEnumerate);
    return true;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

bool USBHost::IsPortEnabled()
{
    return m_PortEnabled;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

bool USBHost::OpenPipe(
    USB_PipeIndex pipeIndex,
    uint8_t endpointAddr,
    uint8_t deviceAddr,
    USB_Speed speed,
    USB_TransferType endpointType,
    size_t maxPacketSize,
    uint8_t interval)
{
    const bool result = m_Driver->SetupPipe(pipeIndex, endpointAddr, deviceAddr, speed, endpointType, maxPacketSize, interval);
    USBHostPipeData* pipe = GetPipeData(pipeIndex);
    if (result && pipe != nullptr)
    {
        pipe->EndpointAddr = endpointAddr;
        pipe->DeviceAddress = deviceAddr;
        pipe->Speed = speed;
        pipe->EndpointType = endpointType;
        pipe->MaxPacketSize = maxPacketSize;
#if PADOS_OPT_DEBUG_USB_DIAGNOSTICS
        pipe->Diagnostics = USBHostPipeDiagnostics();
#endif // PADOS_OPT_DEBUG_USB_DIAGNOSTICS
    }
    return result;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

bool USBHost::ClosePipe(USB_PipeIndex pipeIndex)
{
    return m_Driver->HaltChannel(pipeIndex);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

bool USBHost::CancelPipe(USB_PipeIndex pipeIndex)
{
    USBHostPipeData* pipe = GetPipeData(pipeIndex);
    if (pipe == nullptr) {
        return false;
    }

    pipe->TransactionCallback = nullptr;
    const bool result = m_Driver->HaltChannel(pipeIndex);

    ++pipe->SubmissionGeneration;
    DiscardPendingURBState(pipeIndex);
    pipe->URBState = (result) ? USB_URBState::Idle : USB_URBState::Error;
    return result;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

USB_URBState USBHost::GetURBState(USB_PipeIndex pipeIndex)
{
    USBHostPipeData* pipe = GetPipeData(pipeIndex);

    if (pipe != nullptr) {
        return pipe->URBState;
    }
    return USB_URBState::Idle;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

bool USBHost::SetDataToggle(USB_PipeIndex pipeIndex, bool toggle)
{
    return m_Driver->SetDataToggle(pipeIndex, toggle);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

bool USBHost::GetDataToggle(USB_PipeIndex pipeIndex)
{
    return m_Driver->GetDataToggle(pipeIndex);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

bool USBHost::GetPipeInfo(uint8_t deviceAddress, uint8_t endpointAddr, PUSBHostPipeInfo* outInfo) const
{
    if (outInfo == nullptr) {
        return false;
    }

    *outInfo = PUSBHostPipeInfo();

    for (size_t pipeIndex = 0; pipeIndex < m_Pipes.size(); ++pipeIndex)
    {
        const USBHostPipeData& pipe = m_Pipes[pipeIndex];
        if (pipe.Claimed && pipe.DeviceAddress == deviceAddress && pipe.EndpointAddr == endpointAddr)
        {
            outInfo->IsValid = true;
            outInfo->PipeIndex = static_cast<int32_t>(pipeIndex);
            outInfo->DeviceAddress = pipe.DeviceAddress;
            outInfo->EndpointAddress = pipe.EndpointAddr;
            outInfo->Speed = pipe.Speed;
            outInfo->Direction = ((pipe.EndpointAddr & USB_ADDRESS_DIR_IN) != 0) ? USB_RequestDirection::DEVICE_TO_HOST : USB_RequestDirection::HOST_TO_DEVICE;
            outInfo->EndpointType = pipe.EndpointType;
            outInfo->MaxPacketSize = pipe.MaxPacketSize;
            outInfo->URBState = pipe.URBState;
            outInfo->HasTransactionCallback = pipe.TransactionCallback ? true : false;
            if ((m_PendingURBMasks[GetPipeMaskIndex(pipeIndex)] & GetPipeBit(pipeIndex)) != 0)
            {
                outInfo->HasPendingIRQURBState = true;
                outInfo->PendingIRQURBState = pipe.PendingIRQURBState;
                outInfo->PendingIRQTransferLength = pipe.PendingIRQTransferLength;
            }

            return true;
        }
    }
    return false;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

#if PADOS_OPT_DEBUG_USB_DIAGNOSTICS
size_t USBHost::GetPipeDebugEntryCount(uint8_t deviceAddress, uint8_t endpointAddr) const
{
    USB_PipeIndex pipeIndex = USB_INVALID_PIPE;
    const USBHostPipeData* pipe = FindPipeData(deviceAddress, endpointAddr, &pipeIndex);

    if (pipe == nullptr) {
        return 0;
    }

    size_t entryCount = USBHOST_PIPE_DEBUG_ENTRY_COUNT;
    if (m_Driver != nullptr) {
        entryCount += m_Driver->GetHostPipeDebugEntryCount(pipeIndex);
    }
    return entryCount;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

bool USBHost::GetPipeDebugEntryLabel(uint8_t deviceAddress, uint8_t endpointAddr, size_t entryIndex, PString* outLabel) const
{
    return GetPipeDebugEntryString(deviceAddress, endpointAddr, entryIndex, false, outLabel);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

bool USBHost::GetPipeDebugEntryValue(uint8_t deviceAddress, uint8_t endpointAddr, size_t entryIndex, PString* outValue) const
{
    return GetPipeDebugEntryString(deviceAddress, endpointAddr, entryIndex, true, outValue);
}
#endif // PADOS_OPT_DEBUG_USB_DIAGNOSTICS

///////////////////////////////////////////////////////////////////////////////

USBHostReceiveBuffer USBHost::AllocateReceiveBuffer(size_t length, size_t& receiveCapacity)
{
    const size_t capacity = align_up(length, __SCB_DCACHE_LINE_SIZE);
    if (capacity == 0) {
        PERROR_THROW_CODE(PErrorCode::INVAL);
    }

    USBHostReceiveBuffer storage(static_cast<uint8_t*>(memalign(__SCB_DCACHE_LINE_SIZE, capacity)), &std::free);
    if (storage == nullptr) {
        PERROR_THROW_CODE(PErrorCode::NOMEM);
    }
    kassert(USB_STM32::IsDirectDMAReceiveBuffer(storage.get(), capacity));
    receiveCapacity = capacity;
    return storage;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

bool USBHost::SubmitURB(USB_PipeIndex pipeIndex, USB_RequestDirection direction,
        USB_TransferType enpointType, USBH_InitialTransactionPID initialPID, void* buffer, size_t length,
        USB_TransactionCallback&& callback, size_t receiveCapacity)
{
    const USB_TransferSegment segment = {buffer, length, receiveCapacity};
    return SubmitVectorURB(pipeIndex, direction, enpointType, initialPID, &segment, 1, length, std::move(callback));
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

bool USBHost::SubmitVectorURB(USB_PipeIndex pipeIndex, USB_RequestDirection direction, USB_TransferType endpointType, USBH_InitialTransactionPID initialPID, const USB_TransferSegment* segments, size_t segmentCount, size_t length, USB_TransactionCallback&& callback)
{
    USBHostPipeData* pipe = GetPipeData(pipeIndex);
    if (pipe != nullptr)
    {
        ++pipe->SubmissionGeneration;
        DiscardPendingURBState(pipeIndex);
#if PADOS_OPT_DEBUG_USB_DIAGNOSTICS
        ++pipe->Diagnostics.SubmitCount;
#endif // PADOS_OPT_DEBUG_USB_DIAGNOSTICS
        pipe->TransactionCallback = std::move(callback);
        pipe->URBState = USB_URBState::NotReady;

        const bool result = m_Driver->HostSubmitRequest(pipeIndex, direction, endpointType, initialPID, segments, segmentCount, length);
#if PADOS_OPT_DEBUG_USB_DIAGNOSTICS
        if (!result) {
            ++pipe->Diagnostics.SubmitFailureCount;
        }
#endif // PADOS_OPT_DEBUG_USB_DIAGNOSTICS
        if (!result)
        {
            pipe->TransactionCallback = nullptr;
            pipe->URBState = USB_URBState::Idle;
        }
        return result;
    }
    return false;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

bool USBHost::ControlSendSetup(USB_PipeIndex pipeIndex, USB_ControlRequest* request, USB_TransactionCallback&& callback)
{
    return SubmitURB(pipeIndex, USB_RequestDirection::HOST_TO_DEVICE, USB_TransferType::CONTROL, USBH_InitialTransactionPID::Setup, request, sizeof(USB_ControlRequest), std::move(callback));
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

bool USBHost::ControlSendData(USB_PipeIndex pipeIndex, void* buffer, size_t length, USB_TransactionCallback&& callback)
{
    return SubmitURB(pipeIndex, USB_RequestDirection::HOST_TO_DEVICE, USB_TransferType::CONTROL, USBH_InitialTransactionPID::Data, buffer, length, std::move(callback));
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

bool USBHost::ControlReceiveData(USB_PipeIndex pipeIndex, void* buffer, size_t length, USB_TransactionCallback&& callback)
{
    return SubmitURB(pipeIndex, USB_RequestDirection::DEVICE_TO_HOST, USB_TransferType::CONTROL, USBH_InitialTransactionPID::Data, buffer, length, std::move(callback));
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

bool USBHost::BulkSendData(USB_PipeIndex pipeIndex, void* buffer, size_t length, USB_TransactionCallback&& callback)
{
    return SubmitURB(pipeIndex, USB_RequestDirection::HOST_TO_DEVICE, USB_TransferType::BULK, USBH_InitialTransactionPID::Data, buffer, length, std::move(callback));
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

bool USBHost::BulkReceiveData(USB_PipeIndex pipeIndex, void* buffer, size_t length,
        USB_TransactionCallback&& callback, size_t receiveCapacity)
{
    return SubmitURB(pipeIndex, USB_RequestDirection::DEVICE_TO_HOST, USB_TransferType::BULK,
        USBH_InitialTransactionPID::Data, buffer, length, std::move(callback), receiveCapacity);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

bool USBHost::BulkSendVectorData(USB_PipeIndex pipeIndex, const USB_TransferSegment* segments, size_t segmentCount, size_t length, USB_TransactionCallback&& callback)
{
    return SubmitVectorURB(pipeIndex, USB_RequestDirection::HOST_TO_DEVICE, USB_TransferType::BULK, USBH_InitialTransactionPID::Data, segments, segmentCount, length, std::move(callback));
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

bool USBHost::BulkReceiveVectorData(USB_PipeIndex pipeIndex, const USB_TransferSegment* segments, size_t segmentCount, size_t length, USB_TransactionCallback&& callback)
{
    return SubmitVectorURB(pipeIndex, USB_RequestDirection::DEVICE_TO_HOST, USB_TransferType::BULK, USBH_InitialTransactionPID::Data, segments, segmentCount, length, std::move(callback));
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

bool USBHost::InterruptReceiveData(USB_PipeIndex pipeIndex, void* buffer, size_t length, USB_TransactionCallback&& callback)
{
    const USB_TransferSegment segment{buffer, length};
    return InterruptReceiveData(pipeIndex, segment, std::move(callback));
}

///////////////////////////////////////////////////////////////////////////////

bool USBHost::InterruptReceiveData(USB_PipeIndex pipeIndex, const USB_TransferSegment& segment, USB_TransactionCallback&& callback)
{
    return SubmitVectorURB(
        pipeIndex,
        USB_RequestDirection::DEVICE_TO_HOST,
        USB_TransferType::INTERRUPT,
        USBH_InitialTransactionPID::Data,
        &segment,
        1,
        segment.Length,
        std::move(callback));
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

bool USBHost::InterruptSendData(USB_PipeIndex pipeIndex, void* buffer, size_t length, USB_TransactionCallback&& callback)
{
    return SubmitURB(pipeIndex, USB_RequestDirection::HOST_TO_DEVICE, USB_TransferType::INTERRUPT, USBH_InitialTransactionPID::Data, buffer, length, std::move(callback));
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

bool USBHost::IsochronousReceiveData(USB_PipeIndex pipeIndex, void* buffer, size_t length, USB_TransactionCallback&& callback)
{
    return SubmitURB(pipeIndex, USB_RequestDirection::DEVICE_TO_HOST, USB_TransferType::ISOCHRONOUS, USBH_InitialTransactionPID::Data, buffer, length, std::move(callback));
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

bool USBHost::IsochronousSendData(USB_PipeIndex pipeIndex, void* buffer, size_t length, USB_TransactionCallback&& callback)
{
    return SubmitURB(pipeIndex, USB_RequestDirection::HOST_TO_DEVICE, USB_TransferType::ISOCHRONOUS, USBH_InitialTransactionPID::Data, buffer, length, std::move(callback));
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

USB_PipeIndex USBHost::AllocPipe(uint8_t endpointAddr)
{
    for (USB_PipeIndex i = 0; i < m_Pipes.size(); ++i)
    {
        if (!m_Pipes[i].Claimed)
        {
            m_Pipes[i].TransactionCallback = nullptr;
            m_Pipes[i].EndpointAddr = endpointAddr;
            m_Pipes[i].DeviceAddress = 0;
            m_Pipes[i].Speed = USB_Speed::FULL;
            m_Pipes[i].EndpointType = USB_TransferType::CONTROL;
            m_Pipes[i].MaxPacketSize = 0;
            m_Pipes[i].URBState = USB_URBState::Idle;
#if PADOS_OPT_DEBUG_USB_DIAGNOSTICS
            m_Pipes[i].Diagnostics = USBHostPipeDiagnostics();
#endif // PADOS_OPT_DEBUG_USB_DIAGNOSTICS
            m_Pipes[i].Claimed = true;
            return i;
        }
    }
    const size_t maxPipeCount = m_Driver->GetMaxPipeCount();
    if (m_Pipes.size() < maxPipeCount)
    {
        m_Pipes.emplace_back(endpointAddr, true);
        return m_Pipes.size() - 1;
    }
    return USB_INVALID_PIPE;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void USBHost::FreePipe(USB_PipeIndex pipeIndex)
{
    if (pipeIndex >= 0 && pipeIndex < m_Pipes.size())
    {
        m_Pipes[pipeIndex].TransactionCallback = nullptr;
        m_Pipes[pipeIndex].EndpointAddr = 0;
        m_Pipes[pipeIndex].DeviceAddress = 0;
        m_Pipes[pipeIndex].Speed = USB_Speed::FULL;
        m_Pipes[pipeIndex].EndpointType = USB_TransferType::CONTROL;
        m_Pipes[pipeIndex].MaxPacketSize = 0;
        ++m_Pipes[pipeIndex].SubmissionGeneration;
        m_Pipes[pipeIndex].URBState = USB_URBState::Idle;
#if PADOS_OPT_DEBUG_USB_DIAGNOSTICS
        m_Pipes[pipeIndex].Diagnostics = USBHostPipeDiagnostics();
#endif // PADOS_OPT_DEBUG_USB_DIAGNOSTICS
        m_Pipes[pipeIndex].Claimed = false;
        DiscardPendingURBState(pipeIndex);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

bool USBHost::ConfigureDevice(const USB_DescConfiguration* configDesc, uint8_t deviceAddr)
{
    USBDeviceNode* device = GetDevice(deviceAddr);
    if (device == nullptr) {
        return false;
    }

    const void* endDesc = reinterpret_cast<const uint8_t*>(configDesc) + PLittleEndianToHost(configDesc->wTotalLength);

    for (const USB_DescriptorHeader* desc = configDesc->GetNext(); desc < endDesc; )
    {
        const USB_DescInterfaceAssociation* desc_iad = nullptr;
        if (desc->bDescriptorType == USB_DescriptorType::INTERFACE_ASSOCIATION)
        {
            desc_iad = static_cast<const USB_DescInterfaceAssociation*>(desc);

            desc = desc->GetNext(); // Next desc should be Interface.
        }

        if (desc->bDescriptorType != USB_DescriptorType::INTERFACE) {
            return false;
        }

        const USB_DescInterface* interfaceDesc = static_cast<const USB_DescInterface*>(desc);
        desc = desc->GetNext();

        if (desc_iad != nullptr)
        {
            // IAD's first interface number and class should match current interface
            if (desc_iad->bFirstInterface != interfaceDesc->bInterfaceNumber || desc_iad->bFunctionClass != interfaceDesc->bInterfaceClass) {
                kernel_log<PLogSeverity::ERROR>(LogCategoryUSB, "Invalid interface association.");
                return false;
            }
        }

        kernel_log<PLogSeverity::INFO_LOW_VOL>(LogCategoryUSBHost, "Class    : {:x}h", int(interfaceDesc->bInterfaceClass));
        kernel_log<PLogSeverity::INFO_LOW_VOL>(LogCategoryUSBHost, "SubClass : {:x}h", interfaceDesc->bInterfaceSubClass);
        kernel_log<PLogSeverity::INFO_LOW_VOL>(LogCategoryUSBHost, "Protocol : {:x}h", interfaceDesc->bInterfaceProtocol);

        if (interfaceDesc->bInterfaceClass == USB_ClassCode::HUB)
        {
            const USB_DescriptorHeader* nextDesc = nullptr;
            if (!m_HubHandler.ConfigureInterface(deviceAddr, interfaceDesc, endDesc, &nextDesc)) {
                return false;
            }
            desc = nextDesc;
            continue;
        }

        // Find driver for this interface.
        bool driverFound = false;
        for (const Ptr<USBClassDriverHost>& driver : m_ClassDrivers)
        {
            if (driver->GetClassCode() != interfaceDesc->bInterfaceClass) {
                continue;
            }
            try
            {
                const USB_DescriptorHeader* nextDesc = driver->Open(deviceAddr, interfaceDesc, desc_iad, endDesc);
                driver->m_IsActive = true;

                kernel_log<PLogSeverity::INFO_LOW_VOL>(LogCategoryUSB, "{} opened", driver->GetName());

                desc = nextDesc;

                driverFound = true;
                break;
            }
            PERROR_CATCH([](PErrorCode error) { kernel_log<PLogSeverity::ERROR>(LogCategoryUSBHost, "Failed to open channel."); });
        }
        if (!driverFound)
        {
            kernel_log<PLogSeverity::ERROR>(LogCategoryUSB, "Interface {}: class = {}, subclass = {}, protocol = {} is not supported.",
                interfaceDesc->bInterfaceNumber, std::to_underlying(interfaceDesc->bInterfaceClass), interfaceDesc->bInterfaceSubClass, interfaceDesc->bInterfaceProtocol);

            // Find the next interface.
            for (desc = desc->GetNext(); desc < endDesc; desc = desc->GetNext())
            {
                if (desc->bDescriptorType == USB_DescriptorType::INTERFACE_ASSOCIATION || desc->bDescriptorType == USB_DescriptorType::INTERFACE) {
                    break;
                }
            }
        }
    }
    return true;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void USBHost::FinishDeviceConfiguration(uint8_t deviceAddr)
{
    USBDeviceNode* device = GetDevice(deviceAddr);
    if (device == nullptr) {
        return;
    }
    device->m_IsConfigured = true;
    try
    {
        m_DeviceRegistry.RegisterDevice(*device);
    }
    PERROR_CATCH([](PErrorCode error)
    {
        kernel_log<PLogSeverity::ERROR>(LogCategoryUSBHost, "Failed to register USB devfs nodes: {}", strerror(std::to_underlying(error)));
    });
    if (device->m_ParentHubAddress != 0) {
        m_HubHandler.CompletePortChange(device->m_ParentHubAddress);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void USBHost::CloseDevice(uint8_t deviceAddr)
{
    USBDeviceNode* device = GetDevice(deviceAddr);
    if (device == nullptr) {
        return;
    }

    kernel_log<PLogSeverity::WARNING>(
        LogCategoryUSBHost,
        "Closing device {} at {} ms: parent-hub={}, port={}, hub={}, configured={}.",
        deviceAddr,
        kget_monotonic_time().AsMilliseconds(),
        device->m_ParentHubAddress,
        device->m_ParentHubPort,
        device->m_IsHub,
        device->m_IsConfigured
    );

    for (USBDeviceNode& childDevice : m_Devices)
    {
        if (childDevice.m_IsConnected && childDevice.m_ParentHubAddress == deviceAddr) {
            CloseDevice(childDevice.m_Address);
        }
    }

    if (device->m_IsHub) {
        m_HubHandler.StopInterruptReceive(*device);
    }
    m_ControlHandler.CancelDeviceRequests(deviceAddr);
    CloseDeviceClassDrivers(deviceAddr);
    m_DeviceRegistry.RemoveDevice(deviceAddr);
    *device = USBDeviceNode();
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

bool USBHost::IsTerminalURBState(USB_URBState urbState)
{
    return urbState == USB_URBState::Done || urbState == USB_URBState::Stall || urbState == USB_URBState::Error;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

ITCMC bool USBHost::PushEvent(USBHostEventID eventID, bool clearQueue)
{
    return PushEvent(USBHostEvent(eventID), clearQueue);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

ITCMC bool USBHost::PushEvent(const USBHostEvent& event, bool clearQueue)
{
    USBIRQDisabler irqDisabler(*m_Driver);

    if (clearQueue)
    {
        m_EventQueue.Clear();
    }

#if PADOS_OPT_DEBUG_USB_DIAGNOSTICS
    static volatile uint32_t maxEvents = 0;
    const bool eventQueueFull = m_EventQueue.GetRemainingSpace() == 0;
    if (eventQueueFull) {
        ++m_EventQueueOverflowCount;
    }

    if (event.EventID == USBHostEventID::URBStateChanged)
    {
        USBHostPipeData* pipe = GetPipeData(event.PipeIndex);
        if (pipe != nullptr)
        {
            ++pipe->Diagnostics.EventQueuedCount;
            if (eventQueueFull) {
                ++pipe->Diagnostics.EventOverwriteCount;
            }
        }
    }
#endif // PADOS_OPT_DEBUG_USB_DIAGNOSTICS

    m_EventQueue.Write(&event, 1);
#if PADOS_OPT_DEBUG_USB_DIAGNOSTICS
    if (m_EventQueue.GetLength() > maxEvents) {
        maxEvents = m_EventQueue.GetLength();
    }
#endif // PADOS_OPT_DEBUG_USB_DIAGNOSTICS

    m_EventQueueCondition.WakeupAll();
    return true;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

bool USBHost::PopEvent(USBHostEvent& event)
{
    kassert(m_Mutex.IsLocked());
    m_Mutex.Unlock();

    bool result;
    // IRQWaitDeadline() requires kernel-wide IRQ exclusion while the waiter is linked to the scheduler.
    CRITICAL_BEGIN(CRITICAL_IRQ)
    {
        PErrorCode waitResult = PErrorCode::Success;
        for (;;)
        {
            result = PopPendingURBStateChanged(event);
            if (result) {
                break;
            }
            if (!m_EventQueue.IsEmpty())
            {
                result = m_EventQueue.Read(&event, 1) == 1;
#if PADOS_OPT_DEBUG_USB_DIAGNOSTICS
                if (result && event.EventID == USBHostEventID::URBStateChanged)
                {
                    USBHostPipeData* pipe = GetPipeData(event.PipeIndex);
                    if (pipe != nullptr) {
                        ++pipe->Diagnostics.EventDequeuedCount;
                    }
                }
#endif // PADOS_OPT_DEBUG_USB_DIAGNOSTICS
                break;
            }
            // A completion or queued event can arrive as the wait times out.
            if (waitResult == PErrorCode::TIMEDOUT) {
                break;
            }
            waitResult = m_EventQueueCondition.IRQWaitDeadline(GetNextEventDeadline());
        }
        if (waitResult == PErrorCode::TIMEDOUT) {
            set_last_error(waitResult);
        }
    } CRITICAL_END;
    m_Mutex.Lock();
    return result;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void USBHost::DiscardPendingURBState(size_t pipeIndex)
{
    uint32_t&       pending = m_PendingURBMasks[GetPipeMaskIndex(pipeIndex)];
    const uint32_t  pipeBit = GetPipeBit(pipeIndex);
    if ((pending & pipeBit) != 0)
    {
        // An IRQ can set another pipe's bit in the same word.
        CRITICAL_SCOPE(CRITICAL_IRQ);
        pending &= ~pipeBit;
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

inline bool USBHost::PopPendingURBStateChanged(USBHostEvent& event)
{
    for (size_t wordIndex = 0; wordIndex < m_PendingURBMasks.size(); ++wordIndex)
    {
        uint32_t& pending = m_PendingURBMasks[wordIndex];
        if (pending != 0)
        {
            const size_t        pipeIndex   = wordIndex * PIPES_PER_MASK + std::countr_zero(pending);
            USBHostPipeData&    pipe        = m_Pipes[pipeIndex];

            pending &= pending - 1;
            event.EventID = USBHostEventID::URBStateChanged;
            event.PipeIndex = static_cast<uint16_t>(pipeIndex);
            event.TransferLength = pipe.PendingIRQTransferLength;
            event.SubmissionGeneration = pipe.PendingIRQSubmissionGeneration;
            event.URBState = pipe.PendingIRQURBState;
#if PADOS_OPT_DEBUG_USB_DIAGNOSTICS
            ++pipe.Diagnostics.PendingIRQDequeuedCount;
#endif // PADOS_OPT_DEBUG_USB_DIAGNOSTICS
            return true;
        }
    }
    return false;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

inline TimeValNanos USBHost::GetNextEventDeadline() const
{
    const TimeValNanos hostDeadline = std::min(m_ClassDriverDeadline, m_RootPortInitializationDeadline);
    return std::min(hostDeadline, m_ControlHandler.GetRequestDeadline());
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void USBHost::HandleClassDriverDeadlines(TimeValNanos currentTime)
{
    m_ClassDriverDeadline = TimeValNanos::infinit;
    for (USBClassDriverHost* driver : m_DeadlineDrivers)
    {
        if (driver->IsActive())
        {
            if (driver->m_Deadline <= currentTime) {
                driver->HandleDeadline(currentTime);
            }
            m_ClassDriverDeadline = std::min(m_ClassDriverDeadline, driver->m_Deadline);
        }
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void USBHost::SetRootPortInitializationDeadline(RootPortInitializationState state, TimeValNanos delay)
{
    m_RootPortInitializationState = state;
    m_RootPortInitializationDeadline = kget_monotonic_time() + delay;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void USBHost::CancelRootPortInitialization()
{
    if (m_RootPortInitializationState == RootPortInitializationState::ResettingPort) {
        m_Driver->SetPortReset(false);
    }
    m_RootPortInitializationState = RootPortInitializationState::Idle;
    m_RootPortInitializationDeadline = TimeValNanos::infinit;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void USBHost::HandleRootPortConnected()
{
    if (m_RootPortInitializationState != RootPortInitializationState::Idle && !m_PortEnabled) {
        return;
    }
    if (m_PortEnabled)
    {
        kernel_log<PLogSeverity::INFO_LOW_VOL>(LogCategoryUSBHost, "Ignoring duplicate root-port connect while port is still enabled.");
        return;
    }

    const bool hostStopped = Stop();
    CloseActiveClassDrivers();
    Reset();
    if (hostStopped && m_Driver->StartHost()) {
        SetRootPortInitializationDeadline(RootPortInitializationState::WaitingForPortReset, HOST_START_DELAY);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void USBHost::HandleRootPortAttached()
{
    if (m_RootPortInitializationState == RootPortInitializationState::WaitingForDeviceAttach)
    {
        SetRootPortInitializationDeadline(RootPortInitializationState::WaitingForEnumeration, ENUMERATION_START_DELAY);
        m_PortEnabled = true;
        kernel_log<PLogSeverity::INFO_LOW_VOL>(LogCategoryUSBHost, "Device reset Completed.");
        m_ResetErrorCount = 0;
        SignalConnectionChanged(true);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void USBHost::HandleRootPortInitializationDeadline(TimeValNanos currentTime)
{
    if (m_RootPortInitializationDeadline.IsInfinit() || currentTime <= m_RootPortInitializationDeadline) {
        return;
    }

    switch (m_RootPortInitializationState)
    {
        case RootPortInitializationState::WaitingForPortReset:
            if (m_Driver->SetPortReset(true)) {
                SetRootPortInitializationDeadline(RootPortInitializationState::ResettingPort, PORT_RESET_DURATION);
            } else {
                CancelRootPortInitialization();
            }
            break;
        case RootPortInitializationState::ResettingPort:
            if (m_Driver->SetPortReset(false))
            {
                kernel_log<PLogSeverity::INFO_LOW_VOL>(LogCategoryUSBHost, "Device connected.");
                m_Device0.m_Address = 0;
                SetRootPortInitializationDeadline(RootPortInitializationState::WaitingForDeviceAttach, DEVICE_ATTACH_TIMEOUT);
            }
            else
            {
                CancelRootPortInitialization();
            }
            break;
        case RootPortInitializationState::WaitingForDeviceAttach:
            CancelRootPortInitialization();
            if (++m_ResetErrorCount > 3) {
                kernel_log<PLogSeverity::WARNING>(LogCategoryUSBHost, "Device reset failed.");
            } else {
                RestartDeviceInitialization();
            }
            break;
        case RootPortInitializationState::WaitingForEnumeration:
            CancelRootPortInitialization();
            PrepareDevice0(m_Driver->HostGetSpeed(), 0, 0);
            m_ControlHandler.AllocPipes(0, m_Device0.m_Speed, (m_Device0.m_Speed == USB_Speed::LOW) ? 8 : 64);
            Enumerate();
            break;
        case RootPortInitializationState::Idle:
            CancelRootPortInitialization();
            break;
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void USBHost::Reset()
{
    CancelRootPortInitialization();
    m_DeviceRegistry.Clear();

    m_PortEnabled     = false;
    m_ResetErrorCount = 0;
    m_EnumErrorCount  = 0;
#if PADOS_OPT_DEBUG_USB_DIAGNOSTICS
    m_EventQueueOverflowCount = 0;
#endif // PADOS_OPT_DEBUG_USB_DIAGNOSTICS
    m_Device0 = USBDeviceNode();
    m_Device0.m_Address = 0;
    m_Device0.m_Speed   = USB_Speed::FULL;

    m_ControlHandler.Reset();
    m_Enumerator.Reset();
    m_HubHandler.Reset();
    m_Pipes.clear();
    m_PendingURBMasks.fill(0);
    m_Devices.clear();
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

bool USBHost::Stop()
{
    const bool result = m_Driver->StopHost();
    m_ControlHandler.FreePipes();
    return result;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

bool USBHost::CloseActiveClassDrivers()
{
    bool closedClassDrivers = false;

    for (const Ptr<USBClassDriverHost>& driver : m_ClassDrivers)
    {
        if (driver->IsActive())
        {
            try
            {
                driver->Close();
            }
            PERROR_CATCH(
                [](PErrorCode error)
                {
                    kernel_log<PLogSeverity::ERROR>(LogCategoryUSBHost, "Failed to close channel.");
                }
            );

            driver->m_IsActive = false;
            closedClassDrivers = true;
        }
    }
    return closedClassDrivers;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void USBHost::HandleDeviceDisconnected()
{
    const bool wasConnected = m_PortEnabled;
    const bool wasConnecting = m_RootPortInitializationState != RootPortInitializationState::Idle;

    Stop();
    const bool closedClassDrivers = CloseActiveClassDrivers();
    Reset();

    if (wasConnected || wasConnecting || closedClassDrivers)
    {
        SignalConnectionChanged(false);
        kernel_log<PLogSeverity::INFO_LOW_VOL>(LogCategoryUSBHost, "Device disconnected.");
    }
    m_Driver->StartHost();
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void USBHost::PrepareDevice0(USB_Speed speed, uint8_t parentHubAddress, uint8_t parentHubPort)
{
    m_Device0 = USBDeviceNode();
    m_Device0.m_Address = 0;
    m_Device0.m_ParentHubAddress = parentHubAddress;
    m_Device0.m_ParentHubPort = parentHubPort;
    m_Device0.m_Speed = speed;
    m_Device0.m_IsConnected = true;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void USBHost::CloseDeviceClassDrivers(uint8_t deviceAddr)
{
    for (const Ptr<USBClassDriverHost>& driver : m_ClassDrivers)
    {
        if (driver->IsActive()) {
            driver->CloseDevice(deviceAddr);
        }
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

USBHostPipeData* USBHost::GetPipeData(USB_PipeIndex pipeIndex)
{
    return const_cast<USBHostPipeData*>(const_cast<const USBHost*>(this)->GetPipeData(pipeIndex));
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

const USBHostPipeData* USBHost::GetPipeData(USB_PipeIndex pipeIndex) const
{
    if (pipeIndex >= 0)
    {
        const size_t pipeArrayIndex = static_cast<size_t>(pipeIndex);
        if (pipeArrayIndex < m_Pipes.size() && m_Pipes[pipeArrayIndex].Claimed) {
            return &m_Pipes[pipeArrayIndex];
        }
    }
    return nullptr;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

const USBHostPipeData* USBHost::FindPipeData(uint8_t deviceAddress, uint8_t endpointAddr, USB_PipeIndex* outPipeIndex) const
{
    if (outPipeIndex != nullptr) {
        *outPipeIndex = USB_INVALID_PIPE;
    }
    for (size_t pipeIndex = 0; pipeIndex < m_Pipes.size(); ++pipeIndex)
    {
        const USBHostPipeData& pipe = m_Pipes[pipeIndex];
        if (pipe.Claimed && pipe.DeviceAddress == deviceAddress && pipe.EndpointAddr == endpointAddr)
        {
            if (outPipeIndex != nullptr) {
                *outPipeIndex = static_cast<USB_PipeIndex>(pipeIndex);
            }
            return &pipe;
        }
    }
    return nullptr;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

#if PADOS_OPT_DEBUG_USB_DIAGNOSTICS
bool USBHost::GetPipeDebugEntryString(uint8_t deviceAddress, uint8_t endpointAddr, size_t entryIndex, bool readValue, PString* outString) const
{
    if (outString == nullptr) {
        return false;
    }

    USB_PipeIndex pipeIndex = USB_INVALID_PIPE;
    const USBHostPipeData* pipe = FindPipeData(deviceAddress, endpointAddr, &pipeIndex);
    if (pipe == nullptr) {
        return false;
    }

    if (entryIndex < USBHOST_PIPE_DEBUG_ENTRY_COUNT)
    {
        if (readValue) {
            *outString = FormatUSBHostPipeDebugValue(*pipe, m_EventQueue.GetLength(), m_EventQueue.GetRemainingSpace(), m_EventQueueOverflowCount, entryIndex);
        } else {
            *outString = USBHOST_PIPE_DEBUG_LABELS[entryIndex];
        }
        return true;
    }

    if (m_Driver == nullptr) {
        return false;
    }

    const size_t driverEntryIndex = entryIndex - USBHOST_PIPE_DEBUG_ENTRY_COUNT;
    if (readValue) {
        return m_Driver->GetHostPipeDebugEntryValue(pipeIndex, driverEntryIndex, outString);
    }
    return m_Driver->GetHostPipeDebugEntryLabel(pipeIndex, driverEntryIndex, outString);
}
#endif // PADOS_OPT_DEBUG_USB_DIAGNOSTICS

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void USBHost::SetupClassDrivers(uint8_t deviceAddr)
{
    if (m_ClassDrivers.empty())
    {
        kernel_log<PLogSeverity::WARNING>(LogCategoryUSBHost, "No class drivers has been registered.");
    }
    else
    {
        for (const Ptr<USBClassDriverHost>& driver : m_ClassDrivers)
        {
            if (driver->IsActive()) {
                driver->StartupDevice(deviceAddr);
            }
        }
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void USBHost::HandleEnumerationDone(bool result, uint8_t deviceAddr)
{
    if (result)
    {
        USBDeviceNode* device = GetDevice(deviceAddr);
        if (device != nullptr)
        {
            kernel_log<PLogSeverity::INFO_LOW_VOL>(LogCategoryUSBHost, "Manufacturer : {}",   (device->m_ManufacturerString.empty())  ? "N/A" : device->m_ManufacturerString.c_str());
            kernel_log<PLogSeverity::INFO_LOW_VOL>(LogCategoryUSBHost, "Product : {}",        (device->m_ProductString.empty())       ? "N/A" : device->m_ProductString.c_str());
            kernel_log<PLogSeverity::INFO_LOW_VOL>(LogCategoryUSBHost, "Serial Number : {}",  (device->m_SerialNumberString.empty())  ? "N/A" : device->m_SerialNumberString.c_str());

            kernel_log<PLogSeverity::INFO_LOW_VOL>(LogCategoryUSBHost, "Enumeration done. Device has {} configurations.", device->m_DeviceDesc.bNumConfigurations);

            if (!VFSelectConfiguration.Empty()) {
                device->m_SelectedConfiguration = VFSelectConfiguration(this);
            }
            m_ControlHandler.ReqSetConfiguration(deviceAddr, device->m_SelectedConfiguration, p_bind_method(this, &USBHost::HandleSetConfigurationResult));
        }
    }
    else
    {
        m_Enumerator.Reset();
        if (m_Device0.m_ParentHubAddress != 0)
        {
            kernel_log<PLogSeverity::WARNING>(LogCategoryUSBHost, "Device enumeration failed on hub {} port {}.", m_Device0.m_ParentHubAddress, m_Device0.m_ParentHubPort);
            m_HubHandler.HandlePortEnumerationFailed(m_Device0.m_ParentHubAddress, m_Device0.m_ParentHubPort);
        }
        else if (++m_EnumErrorCount > 3)
        {
            kernel_log<PLogSeverity::WARNING>(LogCategoryUSBHost, "Device enumeration failed.");
        }
        else
        {
            m_ControlHandler.FreePipes();
            RestartDeviceInitialization();
        }
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void USBHost::HandleSetConfigurationResult(bool result, uint8_t deviceAddr)
{
    if (result)
    {
        kernel_log<PLogSeverity::INFO_LOW_VOL>(LogCategoryUSBHost, "Configuration set.");

        USBDeviceNode* device = GetDevice(deviceAddr);

        if (device != nullptr && device->m_IsHub)
        {
            m_HubHandler.Initialize(deviceAddr);
        }
        else if (device != nullptr && device->m_SupportRemoteWakeup)
        {
            USB_ControlRequest request(
                USB_RequestRecipient::DEVICE,
                USB_RequestType::STANDARD,
                USB_RequestDirection::HOST_TO_DEVICE,
                uint8_t(USB_RequestCode::SET_FEATURE),
                uint16_t(USB_RequestFeatureSelector::DEVICE_REMOTE_WAKEUP),
                0,
                0
            );
            m_ControlHandler.SendControlRequest(deviceAddr, request, nullptr, p_bind_method(this, &USBHost::HandleSetWakeupFeatureResult));
        }
        else
        {
            SetupClassDrivers(deviceAddr);
            FinishDeviceConfiguration(deviceAddr);
        }
    }
    else
    {
        kernel_log<PLogSeverity::ERROR>(LogCategoryUSBHost, "Set configuration request failed.");
        USBDeviceNode* device = GetDevice(deviceAddr);
        if (device != nullptr && device->m_ParentHubAddress != 0)
        {
            const uint8_t parentHubAddress = device->m_ParentHubAddress;
            CloseDevice(deviceAddr);
            m_HubHandler.CompletePortChange(parentHubAddress);
        }
        else
        {
            m_ControlHandler.FreePipes();
            RestartDeviceInitialization();
        }
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void USBHost::HandleSetWakeupFeatureResult(bool result, uint8_t deviceAddr)
{
    if (result) {
        kernel_log<PLogSeverity::INFO_LOW_VOL>(LogCategoryUSBHost, "Device remote wakeup enabled.");
    } else {
        kernel_log<PLogSeverity::INFO_LOW_VOL>(LogCategoryUSBHost, "Remote wakeup not supported by device.");
    }
    SetupClassDrivers(deviceAddr);
    FinishDeviceConfiguration(deviceAddr);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void USBHost::HandleURBStateChanged(USB_PipeIndex pipeIndex, USB_URBState urbState, size_t transferLength, uint32_t submissionGeneration)
{
    USBHostPipeData* pipe = GetPipeData(pipeIndex);
    if (pipe == nullptr || pipe->SubmissionGeneration != submissionGeneration) {
        return;
    }

#if PADOS_OPT_DEBUG_USB_DIAGNOSTICS
    IncrementUSBHostPipeHandledCounter(pipe->Diagnostics, urbState);
#endif // PADOS_OPT_DEBUG_USB_DIAGNOSTICS

    if (pipe->TransactionCallback)
    {
        if (urbState == USB_URBState::Done || urbState == USB_URBState::Error || urbState == USB_URBState::Stall)
        {
            USB_TransactionCallback callback = std::move(pipe->TransactionCallback);
            pipe->TransactionCallback = nullptr;
            pipe->URBState = USB_URBState::Idle;
            callback(pipeIndex, urbState, transferLength);
        }
        else
        {
            pipe->URBState = urbState;
            USB_TransactionCallback callback = pipe->TransactionCallback;
            callback(pipeIndex, urbState, transferLength);
        }
    }
    else
    {
        pipe->URBState = USB_URBState::Idle;
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

ITCMC bool USBHost::IRQDeviceConnected()
{
    const bool clearPendingEvents = !m_PortEnabled;
    PushEvent(USBHostEventID::DeviceConnected, clearPendingEvents);
    return true;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

ITCMC void USBHost::IRQDeviceDisconnected()
{
    PushEvent(USBHostEventID::DeviceDisconnected, true);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

ITCMC void USBHost::IRQPortEnableChange(bool isEnabled)
{
    if (isEnabled) {
        PushEvent(USBHostEventID::DeviceAttached);
    } else {
        PushEvent(USBHostEventID::DeviceDetached, true);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

ITCMC void USBHost::IRQStartOfFrame()
{
    for (USBClassDriverHost* driver : m_StartOfFrameDrivers)
    {
        if (driver->IsActive()) {
            driver->StartOfFrame();
        }
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

ITCMC void USBHost::IRQPipeURBStateChanged(USB_PipeIndex pipeIndex, USB_URBState urbState, size_t length)
{
    uint32_t submissionGeneration = 0;
    {
        USBIRQDisabler irqDisabler(*m_Driver);
        USBHostPipeData* pipe = GetPipeData(pipeIndex);
        if (pipe == nullptr) {
            return;
        }

        submissionGeneration = pipe->SubmissionGeneration;
#if PADOS_OPT_DEBUG_USB_DIAGNOSTICS
        IncrementUSBHostPipeIRQCounter(pipe->Diagnostics, urbState);
#endif // PADOS_OPT_DEBUG_USB_DIAGNOSTICS
        if (IsTerminalURBState(urbState))
        {
            pipe->PendingIRQTransferLength = length;
            pipe->PendingIRQSubmissionGeneration = submissionGeneration;
            pipe->PendingIRQURBState = urbState;
            m_PendingURBMasks[GetPipeMaskIndex(pipeIndex)] |= GetPipeBit(pipeIndex);
#if PADOS_OPT_DEBUG_USB_DIAGNOSTICS
            ++pipe->Diagnostics.PendingIRQStoredCount;
#endif // PADOS_OPT_DEBUG_USB_DIAGNOSTICS
            m_EventQueueCondition.WakeupAll();
            return;
        }
    }

    USBHostEvent event(USBHostEventID::URBStateChanged);

    event.PipeIndex            = static_cast<uint16_t>(pipeIndex);
    event.TransferLength       = length;
    event.SubmissionGeneration = submissionGeneration;
    event.URBState             = urbState;

    PushEvent(event);
}

} // namespace kernel
