// This file is part of PadOS.
//
// Copyright (c) 2026 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////

#include <algorithm>
#include <array>
#include <cerrno>
#include <cstdint>
#include <cstring>
#include <span>
#include <system_error>
#include <vector>

#include <fcntl.h>
#include <sys/syslimits.h>
#include <sys/uio.h>
#include <unistd.h>

#include <gtest/gtest.h>

#include <ApplicationServer/AppserverMessageReader.h>
#include <ApplicationServer/Protocol.h>
#include <RPC/RPCDefinition.h>
#include <RPC/RPCDispatcher.h>
#include <RPC/RPCInvoker.h>

namespace pados_tests_appserver_transport
{

static std::vector<uint8_t> encode_message(int32_t code, std::span<const uint8_t> payload)
{
    const AppserverMessage  header{uint32_t(sizeof(AppserverMessage) + payload.size()), code};
    std::vector<uint8_t>    message(header.Length);
    std::memcpy(message.data(), &header, sizeof(header));
    if (!payload.empty()) {
        std::memcpy(message.data() + sizeof(header), payload.data(), payload.size());
    }
    return message;
}

class AppserverTransportTest : public testing::Test
{
protected:
    virtual void SetUp() override
    {
        OpenPipe();
    }

    virtual void TearDown() override
    {
        ClosePipe();
    }

    void OpenPipe()
    {
        ClosePipe();
        int descriptors[2];
        ASSERT_EQ(pipe(descriptors), 0);
        m_Reader = descriptors[0];
        m_Writer = descriptors[1];
        for (int descriptor : descriptors)
        {
            const int flags = fcntl(descriptor, F_GETFL);
            ASSERT_GE(flags, 0);
            ASSERT_EQ(fcntl(descriptor, F_SETFL, flags | O_NONBLOCK | O_NOSIGPIPE), 0);
        }
    }

    void ClosePipe()
    {
        if (m_Reader >= 0)
        {
            close(m_Reader);
            m_Reader = -1;
        }
        if (m_Writer >= 0)
        {
            close(m_Writer);
            m_Writer = -1;
        }
    }

    void WriteBytes(std::span<const uint8_t> bytes)
    {
        ASSERT_LE(bytes.size(), size_t(PIPE_BUF));
        ASSERT_EQ(write(m_Writer, bytes.data(), bytes.size()), ssize_t(bytes.size()));
    }

    void ExpectMessage(PAppserverMessageReader& reader, int32_t code, std::span<const uint8_t> payload)
    {
        ASSERT_TRUE(reader.ReadMessage(m_Reader));
        const AppserverMessage& message = reader.GetMessage();
        EXPECT_EQ(message.Code, code);
        ASSERT_EQ(message.Length, sizeof(message) + payload.size());
        const std::span<const uint8_t> received(reinterpret_cast<const uint8_t*>(&message + 1), payload.size());
        EXPECT_TRUE(std::equal(received.begin(), received.end(), payload.begin(), payload.end()));
        EXPECT_EQ(reinterpret_cast<uintptr_t>(&message + 1) % alignof(uint32_t), 0u);
    }

    void ExpectReadError(PAppserverMessageReader& reader, int expectedError)
    {
        try
        {
            reader.ReadMessage(m_Reader);
            FAIL() << "Expected transport read error " << expectedError;
        }
        catch (const std::system_error& error)
        {
            EXPECT_EQ(error.code().value(), expectedError);
        }
    }

    int m_Reader    = -1;
    int m_Writer    = -1;
};

TEST_F(AppserverTransportTest, FragmentedHeadersAndPayloadsRemainPendingUntilComplete)
{
    const std::array<uint8_t, 8>    payload{11, 22, 33, 44, 55, 66, 77, 88};
    const std::vector<uint8_t>      message = encode_message(101, payload);
    PAppserverMessageReader         reader;

    ASSERT_NO_FATAL_FAILURE(WriteBytes(std::span(message).first(3)));
    EXPECT_FALSE(reader.ReadMessage(m_Reader));
    EXPECT_EQ(errno, EAGAIN);
    ASSERT_NO_FATAL_FAILURE(WriteBytes(std::span(message).subspan(3, sizeof(AppserverMessage) - 3 + 2)));
    EXPECT_FALSE(reader.ReadMessage(m_Reader));
    EXPECT_EQ(errno, EAGAIN);
    ASSERT_NO_FATAL_FAILURE(WriteBytes(std::span(message).subspan(sizeof(AppserverMessage) + 2)));
    ASSERT_NO_FATAL_FAILURE(ExpectMessage(reader, 101, payload));
    EXPECT_FALSE(reader.ReadMessage(m_Reader));
    EXPECT_EQ(errno, EAGAIN);
}

TEST_F(AppserverTransportTest, BulkReadsRetainFollowingMessagesAndTheirBoundaries)
{
    const std::array<uint8_t, 4>    first{1, 2, 3, 4};
    const std::array<uint8_t, 8>    second{5, 6, 7, 8, 9, 10, 11, 12};
    std::vector<uint8_t>            messages        = encode_message(101, first);
    const std::vector<uint8_t>      secondMessage   = encode_message(102, second);
    const std::vector<uint8_t>      emptyMessage    = encode_message(103, {});
    messages.insert(messages.end(), secondMessage.begin(), secondMessage.end());
    messages.insert(messages.end(), emptyMessage.begin(), emptyMessage.end());
    ASSERT_NO_FATAL_FAILURE(WriteBytes(messages));

    PAppserverMessageReader reader;
    ASSERT_NO_FATAL_FAILURE(ExpectMessage(reader, 101, first));
    uint8_t extra = 0;
    EXPECT_EQ(read(m_Reader, &extra, 1), -1);
    EXPECT_EQ(errno, EAGAIN);
    ASSERT_NO_FATAL_FAILURE(ExpectMessage(reader, 102, second));
    ASSERT_NO_FATAL_FAILURE(ExpectMessage(reader, 103, {}));
    EXPECT_FALSE(reader.ReadMessage(m_Reader));
    EXPECT_EQ(errno, EAGAIN);
}

TEST_F(AppserverTransportTest, WritevSendsBothMessageVectorsInOrder)
{
    const std::array<uint8_t, 4>    firstPayload{13, 29, 41, 53};
    const std::array<uint8_t, 8>    secondPayload{7, 11, 17, 23, 31, 37, 43, 47};
    std::vector<uint8_t>            firstMessage    = encode_message(101, firstPayload);
    std::vector<uint8_t>            secondMessage   = encode_message(102, secondPayload);
    const std::array<iovec, 2>      segments        =
    {{
        {firstMessage.data(), firstMessage.size()},
        {secondMessage.data(), secondMessage.size()}
    }};
    ASSERT_EQ(writev(m_Writer, segments.data(), int(segments.size())), ssize_t(firstMessage.size() + secondMessage.size()));

    PAppserverMessageReader reader;
    ASSERT_NO_FATAL_FAILURE(ExpectMessage(reader, 101, firstPayload));
    ASSERT_NO_FATAL_FAILURE(ExpectMessage(reader, 102, secondPayload));
    EXPECT_FALSE(reader.ReadMessage(m_Reader));
    EXPECT_EQ(errno, EAGAIN);
}

TEST_F(AppserverTransportTest, BufferedOnlyReadsDrainMessagesWithoutReadingAdditionalPipeData)
{
    const std::array<AppserverMessage, 2> buffered =
    {{
        {sizeof(AppserverMessage), 101},
        {sizeof(AppserverMessage), 102}
    }};
    ASSERT_NO_FATAL_FAILURE(WriteBytes(std::span(reinterpret_cast<const uint8_t*>(buffered.data()), sizeof(buffered))));
    PAppserverMessageReader reader;
    ASSERT_NO_FATAL_FAILURE(ExpectMessage(reader, 101, {}));
    ASSERT_NO_FATAL_FAILURE(WriteBytes(encode_message(103, {})));

    ASSERT_TRUE(reader.ReadMessage(m_Reader, false));
    EXPECT_EQ(reader.GetMessage().Code, 102);
    EXPECT_FALSE(reader.ReadMessage(m_Reader, false));
    AppserverMessage untouched;
    ASSERT_EQ(read(m_Reader, &untouched, sizeof(untouched)), ssize_t(sizeof(untouched)));
    EXPECT_EQ(untouched.Length, sizeof(untouched));
    EXPECT_EQ(untouched.Code, 103);
}

TEST_F(AppserverTransportTest, MaximumSizeMessageSurvivesCompactionOfAnIncompleteTail)
{
    const std::array<uint8_t, 4>    prefixPayload{13, 29, 41, 53};
    const std::vector<uint8_t>      prefix = encode_message(101, prefixPayload);
    std::vector<uint8_t>            payload(PAPPSERVER_MSG_PAYLOAD_SIZE);
    for (size_t i = 0; i < payload.size(); ++i) {
        payload[i] = uint8_t(i % 251);
    }
    const std::vector<uint8_t>  message     = encode_message(102, payload);
    std::vector<uint8_t>        firstWrite  = prefix;
    firstWrite.insert(firstWrite.end(), message.begin(), message.begin() + PIPE_BUF - prefix.size());
    ASSERT_NO_FATAL_FAILURE(WriteBytes(firstWrite));

    PAppserverMessageReader reader;
    ASSERT_NO_FATAL_FAILURE(ExpectMessage(reader, 101, prefixPayload));
    EXPECT_FALSE(reader.ReadMessage(m_Reader));
    EXPECT_EQ(errno, EAGAIN);
    size_t sent = PIPE_BUF - prefix.size();
    ASSERT_NO_FATAL_FAILURE(WriteBytes(std::span(message).subspan(sent, PIPE_BUF)));
    sent += PIPE_BUF;
    EXPECT_FALSE(reader.ReadMessage(m_Reader));
    EXPECT_EQ(errno, EAGAIN);
    ASSERT_NO_FATAL_FAILURE(WriteBytes(std::span(message).subspan(sent)));
    ASSERT_NO_FATAL_FAILURE(ExpectMessage(reader, 102, payload));
    EXPECT_FALSE(reader.ReadMessage(m_Reader));
    EXPECT_EQ(errno, EAGAIN);
}

TEST_F(AppserverTransportTest, ResetDiscardsBufferedMessagesWhenTheStreamIsReplaced)
{
    const std::vector<uint8_t>  first       = encode_message(101, {});
    std::vector<uint8_t>        messages    = first;
    messages.insert(messages.end(), first.begin(), first.end());
    ASSERT_NO_FATAL_FAILURE(WriteBytes(messages));
    PAppserverMessageReader reader;
    ASSERT_NO_FATAL_FAILURE(ExpectMessage(reader, 101, {}));
    const AppserverMessage* storage = &reader.GetMessage();

    ASSERT_NO_FATAL_FAILURE(OpenPipe());
    reader.Reset();
    EXPECT_FALSE(reader.ReadMessage(m_Reader));
    EXPECT_EQ(errno, EAGAIN);
    ASSERT_NO_FATAL_FAILURE(WriteBytes(encode_message(102, {})));
    ASSERT_NO_FATAL_FAILURE(ExpectMessage(reader, 102, {}));
    EXPECT_EQ(&reader.GetMessage(), storage);
}

TEST_F(AppserverTransportTest, BufferedCompleteMessagesAreDeliveredBeforeDisconnect)
{
    const std::vector<uint8_t>  first       = encode_message(101, {});
    std::vector<uint8_t>        messages    = first;
    messages.insert(messages.end(), first.begin(), first.end());
    ASSERT_NO_FATAL_FAILURE(WriteBytes(messages));
    ASSERT_EQ(close(m_Writer), 0);
    m_Writer = -1;

    PAppserverMessageReader reader;
    ASSERT_NO_FATAL_FAILURE(ExpectMessage(reader, 101, {}));
    ASSERT_NO_FATAL_FAILURE(ExpectMessage(reader, 101, {}));
    ASSERT_NO_FATAL_FAILURE(ExpectReadError(reader, EPIPE));
}

TEST_F(AppserverTransportTest, ClosedStreamsAndTruncatedMessagesReportEPIPE)
{
    const std::array<uint8_t, 4>    payload{1, 2, 3, 4};
    const std::vector<uint8_t>      message = encode_message(101, payload);
    for (size_t length : {size_t(0), sizeof(AppserverMessage) - 1, message.size() - 1})
    {
        ASSERT_NO_FATAL_FAILURE(OpenPipe());
        ASSERT_NO_FATAL_FAILURE(WriteBytes(std::span(message).first(length)));
        ASSERT_EQ(close(m_Writer), 0);
        m_Writer = -1;
        PAppserverMessageReader reader;
        ASSERT_NO_FATAL_FAILURE(ExpectReadError(reader, EPIPE));
    }
}

TEST_F(AppserverTransportTest, InvalidLengthsAreRejectedBeforePayloadDispatch)
{
    const std::array<AppserverMessage, 4> invalidHeaders =
    {{
        {0, 101},
        {sizeof(AppserverMessage) - 1, 101},
        {sizeof(AppserverMessage) + 1, 101},
        {PAPPSERVER_MSG_BUFFER_SIZE + 4, 101}
    }};
    for (const AppserverMessage& header : invalidHeaders)
    {
        ASSERT_NO_FATAL_FAILURE(OpenPipe());
        ASSERT_NO_FATAL_FAILURE(WriteBytes(std::span(reinterpret_cast<const uint8_t*>(&header), sizeof(header))));
        PAppserverMessageReader reader;
        ASSERT_NO_FATAL_FAILURE(ExpectReadError(reader, EINVAL));
    }
}

using TransportRequest = PRPCDefinition<0, false, void(const PString&, int32_t)>;

struct EmptyTransportReceiver
{
    void ReceiveRequest() { ++RequestCalls; }
    void ReceiveReply() { ++ReplyCalls; }

    size_t  RequestCalls    = 0;
    size_t  ReplyCalls      = 0;
};

TEST_F(AppserverTransportTest, EmptyRPCRequestsAndRepliesRetainTheirFramingAndDispatch)
{
    std::array<AppserverMessage, 2> messages =
    {{
        {sizeof(AppserverMessage), ASSync::HandlerID},
        {sizeof(AppserverMessage), ASSyncReply::HandlerID}
    }};
    PAppserverInvoker<ASSync>       invokeRequest;
    PAppserverInvoker<ASSyncReply>  invokeReply;
    EXPECT_EQ(invokeRequest.GetSize(), 0u);
    EXPECT_EQ(invokeReply.GetSize(), 0u);
    invokeRequest(&messages[0] + 1, size_t(0));
    invokeReply(&messages[1] + 1, size_t(0));
    ASSERT_NO_FATAL_FAILURE(WriteBytes(std::span(reinterpret_cast<const uint8_t*>(messages.data()), sizeof(messages))));

    EmptyTransportReceiver  receiver;
    PRPCDispatcher          dispatcher;
    PAppserverMessageReader reader;
    dispatcher.AddHandler<ASSync>(&receiver, &EmptyTransportReceiver::ReceiveRequest);
    dispatcher.AddHandler<ASSyncReply>(&receiver, &EmptyTransportReceiver::ReceiveReply);
    for (const AppserverMessage& expected : messages)
    {
        ASSERT_TRUE(reader.ReadMessage(m_Reader));
        const AppserverMessage& message = reader.GetMessage();
        EXPECT_EQ(message.Length, sizeof(AppserverMessage));
        EXPECT_EQ(message.Code, expected.Code);
        dispatcher.Dispatch(message.Code, &message + 1, 0, nullptr, 0);
    }
    EXPECT_EQ(receiver.RequestCalls, 1u);
    EXPECT_EQ(receiver.ReplyCalls, 1u);
    EXPECT_FALSE(reader.ReadMessage(m_Reader));
    EXPECT_EQ(errno, EAGAIN);
}

struct TransportReceiver
{
    void Receive(const PString& text, int32_t value)
    {
        Text = text;
        Value = value;
        ++Calls;
    }

    PString Text;
    int32_t Value   = 0;
    size_t  Calls   = 0;
};

TEST_F(AppserverTransportTest, RPCArgumentsRoundTripThroughTheMessageStream)
{
    PString                 original        = "Application RPC text with UTF-8 \xc3\x85 and owned string storage";
    const PString           expected        = original;
    const size_t            argumentSize    = PAppserverInvoker<TransportRequest>::GetSize(original, 42);
    std::vector<uint8_t>    bytes(sizeof(AppserverMessage) + argumentSize);
    AppserverMessage&       message         = *reinterpret_cast<AppserverMessage*>(bytes.data());
    message = {uint32_t(bytes.size()), TransportRequest::HandlerID};
    PAppserverInvoker<TransportRequest> invoke;
    invoke(&message + 1, argumentSize, original, 42);
    original.clear();
    ASSERT_NO_FATAL_FAILURE(WriteBytes(bytes));

    PAppserverMessageReader reader;
    ASSERT_TRUE(reader.ReadMessage(m_Reader));
    const AppserverMessage& received = reader.GetMessage();
    TransportReceiver       receiver;
    PRPCDispatcher          dispatcher;
    dispatcher.AddHandler<TransportRequest>(&receiver, &TransportReceiver::Receive);
    dispatcher.Dispatch(received.Code, &received + 1, received.Length - sizeof(received), nullptr, 0);
    EXPECT_EQ(receiver.Calls, 1u);
    EXPECT_EQ(receiver.Text, expected);
    EXPECT_EQ(receiver.Value, 42);
    EXPECT_FALSE(reader.ReadMessage(m_Reader));
    EXPECT_EQ(errno, EAGAIN);
    EXPECT_EQ(receiver.Text, expected);
}

}
