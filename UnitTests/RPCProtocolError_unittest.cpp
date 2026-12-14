// This file is part of PadOS.
//
// Copyright (c) 2026 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////

#include <array>
#include <new>
#include <stdexcept>

#include <gtest/gtest.h>

#include <RPC/ArgumentDeserializer.h>
#include <RPC/RPCDispatcher.h>
#include <RPC/RPCProtocolError.h>

namespace pados_tests_rpc_protocol_error
{

[[noreturn]] void throw_operation_error(PErrorCode error)
{
    if (error == PErrorCode::NOMEM) {
        throw std::bad_alloc();
    } else if (error == PErrorCode::INVAL) {
        throw std::runtime_error("operation failure");
    } else {
        PERROR_THROW_CODE(error);
    }
}

struct DecodeFailureArgument
{
};

struct ConstructionFailureArgument
{
    ConstructionFailureArgument() { throw std::bad_alloc(); }
};

}

template<>
struct PArgumentPacker<pados_tests_rpc_protocol_error::DecodeFailureArgument>
{
    static ssize_t Read(const void* data, size_t, pados_tests_rpc_protocol_error::DecodeFailureArgument*)
    {
        pados_tests_rpc_protocol_error::throw_operation_error(*static_cast<const PErrorCode*>(data));
    }
};

namespace pados_tests_rpc_protocol_error
{

template<typename TCallback>
void expect_protocol_error(TCallback callback, PErrorCode expected)
{
    try
    {
        callback();
        FAIL() << "Expected an RPC protocol error.";
    }
    catch (const PRPCProtocolError& error)
    {
        EXPECT_EQ(error.code().value(), std::to_underlying(expected));
    }
}

struct Receiver
{
    int32_t ReturnValue()
    {
        ++Calls;
        return 42;
    }

    void ReceiveBool(bool) { ++Calls; }

    void Fail(PErrorCode error)
    {
        ++Calls;
        throw_operation_error(error);
    }

    size_t Calls = 0;
};

TEST(RPCProtocolError, UnpackerFailuresPreserveErrorCodes)
{
    using Deserializer = PArgumentDeserializer<void, const DecodeFailureArgument&>;
    const std::array errors{PErrorCode::IO, PErrorCode::NOMEM, PErrorCode::INVAL};
    for (PErrorCode error : errors)
    {
        expect_protocol_error([&error]
        {
            Deserializer::Invoke(&error, sizeof(error), [](const DecodeFailureArgument&) { FAIL() << "Callback must not run."; });
        }, error);
    }
}

TEST(RPCProtocolError, ArgumentConstructionFailureIsClassifiedBeforeCallback)
{
    using Deserializer = PArgumentDeserializer<void, const ConstructionFailureArgument&>;
    expect_protocol_error([]
    {
        Deserializer::Invoke(nullptr, 0, [](const ConstructionFailureArgument&) { FAIL() << "Callback must not run."; });
    }, PErrorCode::NOMEM);
}

TEST(RPCProtocolError, UnknownProceduresAndInvalidOutputDoNotInvokeCallback)
{
    Receiver        receiver;
    PRPCDispatcher  dispatcher;
    dispatcher.AddHandler(3, &receiver, &Receiver::ReturnValue);

    const std::array requests{-1, 0, 2, 4};
    for (int request : requests) {
        expect_protocol_error([&dispatcher, request] { dispatcher.Dispatch(request, nullptr, 0, nullptr, 0); }, PErrorCode::NOSYS);
    }
    int32_t result = 0;
    expect_protocol_error([&dispatcher] { dispatcher.Dispatch(3, nullptr, 0, nullptr, sizeof(int32_t)); }, PErrorCode::INVAL);
    expect_protocol_error([&dispatcher, &result] { dispatcher.Dispatch(3, nullptr, 0, &result, sizeof(result) - 1); }, PErrorCode::INVAL);
    EXPECT_EQ(receiver.Calls, 0u);
    dispatcher.Dispatch(3, nullptr, 0, &result, sizeof(result));
    EXPECT_EQ(result, 42);
    EXPECT_EQ(receiver.Calls, 1u);
}

TEST(RPCProtocolError, TruncatedArgumentsAndMissingAlignmentDoNotInvokeCallback)
{
    Receiver        receiver;
    PRPCDispatcher  dispatcher;
    dispatcher.AddHandler(0, &receiver, &Receiver::ReceiveBool);
    expect_protocol_error([&dispatcher] { dispatcher.Dispatch(0, nullptr, 0, nullptr, 0); }, PErrorCode::INVAL);
    const bool value = true;
    expect_protocol_error([&dispatcher, &value] { dispatcher.Dispatch(0, &value, sizeof(value), nullptr, 0); }, PErrorCode::INVAL);
    EXPECT_EQ(receiver.Calls, 0u);
}

TEST(RPCProtocolError, CallbackExceptionsKeepTheirOriginalType)
{
    Receiver        receiver;
    PRPCDispatcher  dispatcher;
    dispatcher.AddHandler(0, &receiver, &Receiver::Fail);
    PErrorCode error = PErrorCode::IO;
    try
    {
        dispatcher.Dispatch(0, &error, sizeof(error), nullptr, 0);
        FAIL() << "Expected the callback's system error.";
    }
    catch (const PRPCProtocolError&)
    {
        FAIL() << "Callback errors must not become protocol errors.";
    }
    catch (const std::system_error& callbackError)
    {
        EXPECT_EQ(callbackError.code().value(), std::to_underlying(error));
    }
    error = PErrorCode::NOMEM;
    EXPECT_THROW(dispatcher.Dispatch(0, &error, sizeof(error), nullptr, 0), std::bad_alloc);
    error = PErrorCode::INVAL;
    try
    {
        dispatcher.Dispatch(0, &error, sizeof(error), nullptr, 0);
        FAIL() << "Expected the callback's runtime error.";
    }
    catch (const PRPCProtocolError&)
    {
        FAIL() << "Callback errors must not become protocol errors.";
    }
    catch (const std::runtime_error& callbackError)
    {
        EXPECT_STREQ(callbackError.what(), "operation failure");
    }
    EXPECT_EQ(receiver.Calls, 3u);
}

}
