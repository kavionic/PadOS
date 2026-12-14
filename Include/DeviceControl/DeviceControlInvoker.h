// This file is part of PadOS.
//
// Copyright (c) 2025 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////
// Created: 19.10.2025 22:30

#pragma once

#include <utility>
#include <string.h>

#include <PadOS/Filesystem.h>
#include <System/ExceptionHandling.h>
#include <RPC/RPCInvoker.h>
#include <RPC/RPCDefinition.h>

class PDeviceControlInterface
{
public:
    void SetDeviceFD(int fd) noexcept { m_DeviceFD = fd; }
    int  GetDeviceFD() const noexcept { return m_DeviceFD; }

private:
    int m_DeviceFD = -1;
};

struct PDeviceControlNoErrorHandler
{
    void operator()(PErrorCode) const noexcept {}
};

template<typename TDefinition, typename TErrorHandler = PDeviceControlNoErrorHandler>
class PDeviceControlDefInvoker : public PRPCInvoker<TDefinition::IsConst, typename TDefinition::Signature>
{
public:
    using Definition = TDefinition;

    // Returning from the error handler preserves the default logging and exception.
    PDeviceControlDefInvoker(const PDeviceControlInterface& dcInterface, TErrorHandler errorHandler = {}) :
        PRPCInvoker<TDefinition::IsConst, typename TDefinition::Signature>(
            [&dcInterface, errorHandler = std::move(errorHandler)](const void* inData, size_t inDataLength, void* outData, size_t outDataLength) mutable
            {
                const PErrorCode result = device_control(dcInterface.GetDeviceFD(), TDefinition::HandlerID, inData, inDataLength, outData, outDataLength);
                if (result != PErrorCode::Success)
                {
                    errorHandler(result);
                    p_system_log<PLogSeverity::ERROR>(
                        LogCat_General,
                        "DeviceControlDefInvoker {}/{} failed: {}",
                        dcInterface.GetDeviceFD(),
                        TDefinition::HandlerID,
                        strerror(std::to_underlying(result)));
                    PERROR_THROW_CODE(result);
                }
            }
        ) {}
};

template<int THandlerID, typename TSignature, typename TErrorHandler = PDeviceControlNoErrorHandler>
class PDeviceControlInvoker
{
public:
};

template<int THandlerID, typename TReturnType, typename TErrorHandler, typename... TArgTypes>
class PDeviceControlInvoker<THandlerID, TReturnType(TArgTypes...), TErrorHandler>
    : public PDeviceControlDefInvoker<PRPCDefinition<THandlerID, false, TReturnType, TArgTypes...>, TErrorHandler>
{
public:
    using PDeviceControlDefInvoker<PRPCDefinition<THandlerID, false, TReturnType, TArgTypes...>, TErrorHandler>::PDeviceControlDefInvoker;
};

template<int THandlerID, typename TReturnType, typename TErrorHandler, typename... TArgTypes>
class PDeviceControlInvoker<THandlerID, TReturnType(TArgTypes...) const, TErrorHandler>
    : public PDeviceControlDefInvoker<PRPCDefinition<THandlerID, true, TReturnType, TArgTypes...>, TErrorHandler>
{
public:
    using PDeviceControlDefInvoker<PRPCDefinition<THandlerID, true, TReturnType, TArgTypes...>, TErrorHandler>::PDeviceControlDefInvoker;
};
