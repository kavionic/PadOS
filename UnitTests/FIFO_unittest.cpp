// This file is part of PadOS.
//
// Copyright (c) 2026 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////

#include <array>
#include <atomic>
#include <cerrno>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <list>

#include <fcntl.h>
#include <signal.h>
#include <sys/stat.h>
#include <sys/syslimits.h>
#include <sys/uio.h>
#include <unistd.h>

#include <gtest/gtest.h>

#include <PadOS/Threads.h>
#include <Storage/FSNode.h>
#include <System/ExceptionHandling.h>
#include <Threads/Mutex.h>
#include <Threads/ObjectWaitGroup.h>
#include <Threads/Semaphore.h>
#include <Threads/Thread.h>
#include <Utils/String.h>

namespace fifo_tests
{

static std::atomic<int> g_SIGPIPECount{0};

static void handle_sigpipe(int)
{
    g_SIGPIPECount.fetch_add(1, std::memory_order_relaxed);
}

class FIFOTest : public testing::Test
{
protected:
    virtual void SetUp() override
    {
        struct sigaction action = {};
        action.sa_handler = SIG_IGN;
        sigemptyset(&action.sa_mask);
        ASSERT_EQ(sigaction(SIGPIPE, &action, &m_PreviousSIGPIPEAction), 0);
        ASSERT_NE(mkdtemp(m_DirectoryPath), nullptr);
        m_Path = PString(m_DirectoryPath) + "/fifo";
    }

    virtual void TearDown() override
    {
        m_Descriptors.clear();
        EXPECT_EQ(sigaction(SIGPIPE, &m_PreviousSIGPIPEAction, nullptr), 0);
        if (!m_Path.empty())
        {
            if (unlink(m_Path.c_str()) != 0) {
                EXPECT_EQ(errno, ENOENT);
            }
            EXPECT_EQ(rmdir(m_DirectoryPath), 0);
        }
    }

    int Open(int flags, const char* path = nullptr)
    {
        const int descriptor = open((path != nullptr) ? path : m_Path.c_str(), flags);
        if (descriptor >= 0) {
            m_Descriptors.emplace_back(descriptor, true);
        }
        return descriptor;
    }

    void Close(int descriptor)
    {
        for (PFSNode& node : m_Descriptors)
        {
            if (node.GetFileDescriptor() == descriptor) {
                node.Close();
            }
        }
    }

    std::list<PFSNode>  m_Descriptors;
    PString             m_Path;
    struct sigaction    m_PreviousSIGPIPEAction = {};
    char                m_DirectoryPath[32]     = "/fifo_tests_XXXXXX";
};

TEST_F(FIFOTest, CreatesFIFOWithRequestedPermissionsAndRejectsExistingNames)
{
    ASSERT_EQ(mkfifo(m_Path.c_str(), S_IRUSR | S_IWUSR | S_IRGRP), 0);
    struct stat status;
    ASSERT_EQ(stat(m_Path.c_str(), &status), 0);
    EXPECT_TRUE(S_ISFIFO(status.st_mode));
    EXPECT_EQ(status.st_mode & (S_IRWXU | S_IRWXG | S_IRWXO), S_IRUSR | S_IWUSR | S_IRGRP);
    EXPECT_EQ(mkfifo(m_Path.c_str(), S_IRUSR | S_IWUSR), -1);
    EXPECT_EQ(errno, EEXIST);
    EXPECT_EQ(mkfifo(m_DirectoryPath, S_IRUSR | S_IWUSR), -1);
    EXPECT_EQ(errno, EEXIST);
}

TEST_F(FIFOTest, NonblockingOpenHonorsEndpointAvailability)
{
    ASSERT_EQ(mkfifo(m_Path.c_str(), S_IRUSR | S_IWUSR), 0);
    EXPECT_EQ(Open(O_WRONLY | O_NONBLOCK), -1);
    EXPECT_EQ(errno, ENXIO);
    const int reader = Open(O_RDONLY | O_NONBLOCK);
    ASSERT_GE(reader, 0);
    char value = 0;
    EXPECT_EQ(read(reader, &value, 1), 0);
    ASSERT_GE(Open(O_WRONLY | O_NONBLOCK), 0);
    EXPECT_EQ(read(reader, &value, 1), -1);
    EXPECT_EQ(errno, EAGAIN);
}

TEST_F(FIFOTest, TransfersDataReportsBufferedSizeAndDrainsBeforeEOF)
{
    ASSERT_EQ(mkfifo(m_Path.c_str(), S_IRUSR | S_IWUSR), 0);
    const int reader = Open(O_RDONLY | O_NONBLOCK);
    ASSERT_GE(reader, 0);
    const int writer = Open(O_WRONLY | O_NONBLOCK);
    ASSERT_GE(writer, 0);
    ASSERT_EQ(write(writer, "fifo", 4), 4);
    struct stat status;
    ASSERT_EQ(fstat(reader, &status), 0);
    EXPECT_EQ(status.st_size, 4);
    EXPECT_TRUE(S_ISFIFO(status.st_mode));
    Close(writer);
    char buffer[5] = {};
    EXPECT_EQ(read(reader, buffer, sizeof(buffer)), 4);
    EXPECT_STREQ(buffer, "fifo");
    EXPECT_EQ(read(reader, buffer, sizeof(buffer)), 0);
}

TEST_F(FIFOTest, VectoredReadScattersAcrossRingWrap)
{
    ASSERT_EQ(mkfifo(m_Path.c_str(), S_IRUSR | S_IWUSR), 0);
    const int channel = Open(O_RDWR | O_NONBLOCK);
    ASSERT_GE(channel, 0);

    char discarded = 0;
    ASSERT_EQ(write(channel, "x", 1), 1);
    ASSERT_EQ(read(channel, &discarded, 1), 1);

    std::array<char, PIPE_BUF>      payload;
    std::array<char, 7>             first{};
    std::array<char, PIPE_BUF - 7>  second{};

    for (size_t i = 0; i < payload.size(); ++i) {
        payload[i] = static_cast<char>(i % 127);
    }
    ASSERT_EQ(write(channel, payload.data(), payload.size()), static_cast<ssize_t>(payload.size()));

    const std::array<iovec, 3> emptySegments{};
    EXPECT_EQ(readv(channel, emptySegments.data(), 0), 0);
    EXPECT_EQ(readv(channel, emptySegments.data(), int(emptySegments.size())), 0);

    const std::array<iovec, 5> segments =
    {{
        {nullptr, 0},
        {first.data(), first.size()},
        {nullptr, 0},
        {second.data(), second.size()},
        {nullptr, 0}
    }};
    ASSERT_EQ(readv(channel, segments.data(), int(segments.size())), static_cast<ssize_t>(payload.size()));
    EXPECT_EQ(memcmp(first.data(), payload.data(), first.size()), 0);
    EXPECT_EQ(memcmp(second.data(), payload.data() + first.size(), second.size()), 0);
    EXPECT_EQ(readv(channel, emptySegments.data(), 0), 0);
    EXPECT_EQ(readv(channel, emptySegments.data(), int(emptySegments.size())), 0);
}

TEST_F(FIFOTest, VectoredReadReturnsAvailablePrefixAndDrainsBeforeEOF)
{
    ASSERT_EQ(mkfifo(m_Path.c_str(), S_IRUSR | S_IWUSR), 0);
    const int reader = Open(O_RDONLY | O_NONBLOCK);
    ASSERT_GE(reader, 0);
    const int writer = Open(O_WRONLY | O_NONBLOCK);
    ASSERT_GE(writer, 0);

    std::array<char, 8>         received;
    const std::array<iovec, 2>  segments = {{{received.data(), 3}, {received.data() + 3, received.size() - 3}}};
    for (const size_t length : {3, 5})
    {
        received.fill('?');
        ASSERT_EQ(write(writer, "abcde", length), static_cast<ssize_t>(length));
        EXPECT_EQ(readv(reader, segments.data(), int(segments.size())), static_cast<ssize_t>(length));
        EXPECT_EQ(memcmp(received.data(), "abcde", length), 0);
        for (size_t i = length; i < received.size(); ++i) {
            EXPECT_EQ(received[i], '?');
        }
    }
    EXPECT_EQ(readv(reader, segments.data(), int(segments.size())), -1);
    EXPECT_EQ(errno, EAGAIN);

    ASSERT_EQ(write(writer, "abc", 3), 3);
    Close(writer);
    EXPECT_EQ(readv(reader, segments.data(), int(segments.size())), 3);
    EXPECT_EQ(memcmp(received.data(), "abc", 3), 0);
    EXPECT_EQ(readv(reader, segments.data(), int(segments.size())), 0);
}

TEST_F(FIFOTest, BlockingVectoredReadReturnsWithoutFillingRemainingSegments)
{
    ASSERT_EQ(mkfifo(m_Path.c_str(), S_IRUSR | S_IWUSR), 0);
    const int reader = Open(O_RDONLY | O_NONBLOCK);
    ASSERT_GE(reader, 0);
    const int writer = Open(O_WRONLY);
    ASSERT_GE(writer, 0);
    const int flags = fcntl(reader, F_GETFL);
    ASSERT_NE(flags, -1);
    ASSERT_EQ(fcntl(reader, F_SETFL, flags & ~O_NONBLOCK), 0);
    ASSERT_EQ(write(writer, "abc", 3), 3);

    PSemaphore          completed("fifo_read_done", 0);
    std::array<char, 8> received{};
    ssize_t             bytesRead = -1;

    const std::array<iovec, 2> segments = {{{received.data(), 3}, {received.data() + 3, received.size() - 3}}};
    {
        PThread readerThread("fifo_vector_reader");
        readerThread.SetDeleteOnExit(false);
        readerThread.VFRun.Connect([reader, &segments, &bytesRead, &completed](PThread*) -> void*
        {
            bytesRead = readv(reader, segments.data(), int(segments.size()));
            EXPECT_TRUE(completed.Release());
            return nullptr;
        });
        ASSERT_EQ(readerThread.Start(PThreadDetachState_Joinable), PErrorCode::Success);
        PScopeExit joinReader([this, writer, &readerThread]()
        {
            Close(writer);
            void* result = nullptr;
            EXPECT_EQ(readerThread.Join(&result), PErrorCode::Success);
        });

        EXPECT_TRUE(completed.AcquireTimeout(TimeValNanos::FromSeconds(1.0)));
    }
    EXPECT_EQ(bytesRead, 3);
    EXPECT_EQ(memcmp(received.data(), "abc", 3), 0);
    for (size_t i = 3; i < received.size(); ++i) {
        EXPECT_EQ(received[i], 0);
    }
}

TEST_F(FIFOTest, NoSIGPIPEIsPerOpenDescriptionAndSharedByDup)
{
    ASSERT_EQ(mkfifo(m_Path.c_str(), S_IRUSR | S_IWUSR), 0);
    const int reader = Open(O_RDONLY | O_NONBLOCK);
    ASSERT_GE(reader, 0);
    const int suppressedWriter = Open(O_WRONLY | O_NONBLOCK | O_NOSIGPIPE);
    ASSERT_GE(suppressedWriter, 0);
    const int ordinaryWriter = Open(O_WRONLY | O_NONBLOCK);
    ASSERT_GE(ordinaryWriter, 0);
    const int duplicate = dup(suppressedWriter);
    ASSERT_GE(duplicate, 0);
    PFSNode duplicateOwner(duplicate, true);

    const int suppressedFlags = fcntl(suppressedWriter, F_GETFL);
    ASSERT_NE(suppressedFlags, -1);
    EXPECT_EQ(suppressedFlags & (O_ACCMODE | O_NONBLOCK | O_NOSIGPIPE), O_WRONLY | O_NONBLOCK | O_NOSIGPIPE);
    EXPECT_EQ(fcntl(duplicate, F_GETFL), suppressedFlags);
    const int ordinaryFlags = fcntl(ordinaryWriter, F_GETFL);
    ASSERT_NE(ordinaryFlags, -1);
    EXPECT_EQ(ordinaryFlags & O_NOSIGPIPE, 0);

    g_SIGPIPECount.store(0, std::memory_order_relaxed);
    struct sigaction action = {};
    action.sa_handler = handle_sigpipe;
    sigemptyset(&action.sa_mask);
    ASSERT_EQ(sigaction(SIGPIPE, &action, nullptr), 0);
    Close(reader);

    EXPECT_EQ(write(suppressedWriter, "x", 1), -1);
    EXPECT_EQ(errno, EPIPE);
    EXPECT_EQ(g_SIGPIPECount.load(std::memory_order_relaxed), 0);
    EXPECT_EQ(write(ordinaryWriter, "x", 1), -1);
    EXPECT_EQ(errno, EPIPE);
    EXPECT_EQ(g_SIGPIPECount.load(std::memory_order_relaxed), 1);

    ASSERT_EQ(fcntl(duplicate, F_SETFL, suppressedFlags & ~O_NOSIGPIPE), 0);
    EXPECT_EQ(fcntl(suppressedWriter, F_GETFL), suppressedFlags & ~O_NOSIGPIPE);
    EXPECT_EQ(write(suppressedWriter, "x", 1), -1);
    EXPECT_EQ(errno, EPIPE);
    EXPECT_EQ(g_SIGPIPECount.load(std::memory_order_relaxed), 2);
}

TEST_F(FIFOTest, NonblockingVectoredPipeBufWriteIsAllOrNothing)
{
    ASSERT_EQ(mkfifo(m_Path.c_str(), S_IRUSR | S_IWUSR), 0);
    const int reader = Open(O_RDONLY | O_NONBLOCK);
    ASSERT_GE(reader, 0);
    const int writer = Open(O_WRONLY | O_NONBLOCK);
    ASSERT_GE(writer, 0);

    std::array<char, PIPE_BUF>  payload;
    std::array<char, PIPE_BUF>  received;

    for (size_t i = 0; i < payload.size(); ++i) {
        payload[i] = static_cast<char>(i % 127);
    }
    const std::array<iovec, 5> segments =
    {{
        {nullptr, 0},
        {payload.data(), PIPE_BUF / 2},
        {nullptr, 0},
        {payload.data() + PIPE_BUF / 2, PIPE_BUF / 2},
        {nullptr, 0}
    }};
    ASSERT_EQ(write(writer, "x", 1), 1);
    EXPECT_EQ(writev(writer, segments.data(), int(segments.size())), -1);
    EXPECT_EQ(errno, EAGAIN);
    ASSERT_EQ(read(reader, received.data(), received.size()), 1);
    EXPECT_EQ(received[0], 'x');

    ASSERT_EQ(writev(writer, segments.data(), int(segments.size())), static_cast<ssize_t>(payload.size()));
    const std::array<iovec, 3> emptySegments{};
    EXPECT_EQ(writev(writer, emptySegments.data(), 0), 0);
    EXPECT_EQ(writev(writer, emptySegments.data(), int(emptySegments.size())), 0);
    ASSERT_EQ(read(reader, received.data(), received.size()), static_cast<ssize_t>(received.size()));
    EXPECT_EQ(received, payload);
}

TEST_F(FIFOTest, NonblockingLargeWriteReturnsTransferredPrefix)
{
    ASSERT_EQ(mkfifo(m_Path.c_str(), S_IRUSR | S_IWUSR), 0);
    const int reader = Open(O_RDONLY | O_NONBLOCK);
    ASSERT_GE(reader, 0);
    const int writer = Open(O_WRONLY | O_NONBLOCK);
    ASSERT_GE(writer, 0);

    std::array<char, PIPE_BUF / 2>  prefix;
    std::array<char, PIPE_BUF + 1>  payload;
    std::array<char, PIPE_BUF>      received;

    prefix.fill('p');
    for (size_t i = 0; i < payload.size(); ++i) {
        payload[i] = static_cast<char>(i % 127);
    }
    const std::array<iovec, 2> segments = {{{payload.data(), 7}, {payload.data() + 7, payload.size() - 7}}};
    for (const bool vectored : {false, true})
    {
        ASSERT_EQ(write(writer, prefix.data(), prefix.size()), static_cast<ssize_t>(prefix.size()));
        const size_t    transferred = PIPE_BUF - prefix.size();
        const ssize_t   written     = vectored ? writev(writer, segments.data(), int(segments.size())) : write(writer, payload.data(), payload.size());
        ASSERT_EQ(written, static_cast<ssize_t>(transferred));
        EXPECT_EQ(write(writer, "x", 1), -1);
        EXPECT_EQ(errno, EAGAIN);
        ASSERT_EQ(read(reader, received.data(), received.size()), static_cast<ssize_t>(received.size()));
        EXPECT_EQ(memcmp(received.data(), prefix.data(), prefix.size()), 0);
        EXPECT_EQ(memcmp(received.data() + prefix.size(), payload.data(), transferred), 0);

        const size_t remaining = payload.size() - transferred;
        ASSERT_EQ(write(writer, payload.data() + transferred, remaining), static_cast<ssize_t>(remaining));
        ASSERT_EQ(read(reader, received.data(), received.size()), static_cast<ssize_t>(remaining));
        EXPECT_EQ(memcmp(received.data(), payload.data() + transferred, remaining), 0);
    }
}

TEST_F(FIFOTest, VectoredAtomicWritePublishesAllSegmentsBeforeWakingReader)
{
    ASSERT_EQ(mkfifo(m_Path.c_str(), S_IRUSR | S_IWUSR), 0);
    const int reader = Open(O_RDONLY | O_NONBLOCK);
    ASSERT_GE(reader, 0);
    const int writer = Open(O_WRONLY | O_NONBLOCK | O_NOSIGPIPE);
    ASSERT_GE(writer, 0);

    PObjectWaitGroup readReady("fifo_vector_ready");
    ASSERT_TRUE(readReady.AddFile(reader));

    const thread_id controller          = get_thread_id();
    int             originalPriority    = 0;
    ASSERT_EQ(thread_get_priority(controller, &originalPriority), PErrorCode::Success);
    PScopeExit restorePriority([controller, originalPriority]() { EXPECT_EQ(thread_set_priority(controller, originalPriority), PErrorCode::Success); });
    ASSERT_EQ(thread_set_priority(controller, 1), PErrorCode::Success);

    std::array<char, 8> writeBuffer{'a', 'b', 'c', 'd', 'e', 'f', 'g', 'h'};
    std::array<char, 8> readBuffer{};
    ssize_t             bytesWritten    = -1;
    ssize_t             bytesRead       = -1;

    const std::array<iovec, 2> segments = {{{writeBuffer.data(), 3}, {writeBuffer.data() + 3, writeBuffer.size() - 3}}};
    {
        PThread writerThread("fifo_vector_writer");
        writerThread.SetDeleteOnExit(false);
        writerThread.VFRun.Connect([writer, &segments, &bytesWritten](PThread*) -> void*
        {
            bytesWritten = writev(writer, segments.data(), int(segments.size()));
            return nullptr;
        });
        ASSERT_EQ(writerThread.Start(PThreadDetachState_Joinable, 0), PErrorCode::Success);
        PScopeExit joinWriter([&writerThread]() { void* result = nullptr; EXPECT_EQ(writerThread.Join(&result), PErrorCode::Success); });

        ASSERT_TRUE(readReady.WaitTimeout(TimeValNanos::FromSeconds(1.0)));
        ASSERT_TRUE(readReady.RemoveFile(reader));
        bytesRead = read(reader, readBuffer.data(), readBuffer.size());
    }

    EXPECT_EQ(bytesWritten, static_cast<ssize_t>(writeBuffer.size()));
    EXPECT_EQ(bytesRead, static_cast<ssize_t>(writeBuffer.size()));
    EXPECT_EQ(readBuffer, writeBuffer);
}

TEST_F(FIFOTest, BlockedWriterReturnsTransferredPrefixWhenReaderDrainsAndCloses)
{
    ASSERT_EQ(mkfifo(m_Path.c_str(), S_IRUSR | S_IWUSR), 0);
    const int reader = Open(O_RDONLY | O_NONBLOCK);
    ASSERT_GE(reader, 0);
    const int writer = Open(O_WRONLY | O_NOSIGPIPE);
    ASSERT_GE(writer, 0);

    PObjectWaitGroup readReady("fifo_read_ready");
    ASSERT_TRUE(readReady.AddFile(reader));

    const thread_id controller          = get_thread_id();
    int             originalPriority    = 0;
    ASSERT_EQ(thread_get_priority(controller, &originalPriority), PErrorCode::Success);
    PScopeExit restorePriority([controller, originalPriority]() { EXPECT_EQ(thread_set_priority(controller, originalPriority), PErrorCode::Success); });
    ASSERT_EQ(thread_set_priority(controller, 1), PErrorCode::Success);

    std::array<char, PIPE_BUF + 1>  writeBuffer{};
    std::array<char, PIPE_BUF>      readBuffer{};
    ssize_t                         bytesWritten = -1;

    {
        PThread writerThread("fifo_close_writer");
        writerThread.SetDeleteOnExit(false);
        writerThread.VFRun.Connect([writer, &writeBuffer, &bytesWritten](PThread*) -> void*
        {
            bytesWritten = write(writer, writeBuffer.data(), writeBuffer.size());
            return nullptr;
        });
        ASSERT_EQ(writerThread.Start(PThreadDetachState_Joinable, 0), PErrorCode::Success);
        PScopeExit joinWriter([this, reader, &writerThread]()
        {
            Close(reader);
            void* result = nullptr;
            EXPECT_EQ(writerThread.Join(&result), PErrorCode::Success);
        });

        ASSERT_TRUE(readReady.WaitTimeout(TimeValNanos::FromSeconds(1.0)));
        ASSERT_TRUE(readReady.RemoveFile(reader));

        // Close the reader before the lower-priority writer resumes after the drain.
        const ssize_t bytesRead = read(reader, readBuffer.data(), readBuffer.size());
        Close(reader);
        EXPECT_EQ(bytesRead, ssize_t(PIPE_BUF));
    }

    EXPECT_EQ(bytesWritten, ssize_t(PIPE_BUF));
    struct stat status;
    ASSERT_EQ(fstat(writer, &status), 0);
    EXPECT_EQ(status.st_size, 0);
}

TEST_F(FIFOTest, ReadWaitReportsDataAndEOF)
{
    ASSERT_EQ(mkfifo(m_Path.c_str(), S_IRUSR | S_IWUSR), 0);
    const int reader = Open(O_RDONLY | O_NONBLOCK);
    ASSERT_GE(reader, 0);
    PObjectWaitGroup waitGroup("fifo_read_ready");
    ASSERT_TRUE(waitGroup.AddFile(reader, ObjectWaitMode::Read));
    EXPECT_TRUE(waitGroup.WaitTimeout(TimeValNanos::zero));

    const int writer = Open(O_WRONLY | O_NONBLOCK);
    ASSERT_GE(writer, 0);
    EXPECT_FALSE(waitGroup.WaitTimeout(TimeValNanos::zero));
    EXPECT_EQ(errno, ETIMEDOUT);
    ASSERT_EQ(write(writer, "x", 1), 1);
    EXPECT_TRUE(waitGroup.WaitTimeout(TimeValNanos::zero));

    char value = 0;
    ASSERT_EQ(read(reader, &value, 1), 1);
    EXPECT_EQ(value, 'x');
    EXPECT_FALSE(waitGroup.WaitTimeout(TimeValNanos::zero));
    EXPECT_EQ(errno, ETIMEDOUT);
    Close(writer);
    EXPECT_TRUE(waitGroup.WaitTimeout(TimeValNanos::zero));
    EXPECT_EQ(read(reader, &value, 1), 0);
}

TEST_F(FIFOTest, WriteWaitRequiresPipeBufCapacityOrReportsMissingReaders)
{
    ASSERT_EQ(mkfifo(m_Path.c_str(), S_IRUSR | S_IWUSR), 0);
    const int reader = Open(O_RDONLY | O_NONBLOCK);
    ASSERT_GE(reader, 0);
    const int writer = Open(O_WRONLY | O_NONBLOCK);
    ASSERT_GE(writer, 0);
    PObjectWaitGroup waitGroup("fifo_write_ready");
    ASSERT_TRUE(waitGroup.AddFile(writer, ObjectWaitMode::Write));
    EXPECT_TRUE(waitGroup.WaitTimeout(TimeValNanos::zero));

    std::array<char, PIPE_BUF> buffer = {};
    ASSERT_EQ(write(writer, buffer.data(), buffer.size()), ssize_t(buffer.size()));
    EXPECT_FALSE(waitGroup.WaitTimeout(TimeValNanos::zero));
    EXPECT_EQ(errno, ETIMEDOUT);
    ASSERT_EQ(read(reader, buffer.data(), 1), 1);
    EXPECT_FALSE(waitGroup.WaitTimeout(TimeValNanos::zero));
    EXPECT_EQ(errno, ETIMEDOUT);
    ASSERT_EQ(read(reader, buffer.data(), buffer.size()), ssize_t(buffer.size() - 1));
    EXPECT_TRUE(waitGroup.WaitTimeout(TimeValNanos::zero));

    ASSERT_EQ(write(writer, buffer.data(), buffer.size()), ssize_t(buffer.size()));
    Close(reader);
    EXPECT_TRUE(waitGroup.WaitTimeout(TimeValNanos::zero));
    EXPECT_EQ(write(writer, buffer.data(), 1), -1);
    EXPECT_EQ(errno, EPIPE);
}

TEST_F(FIFOTest, ReadWriteWaitReportsEitherDirection)
{
    ASSERT_EQ(mkfifo(m_Path.c_str(), S_IRUSR | S_IWUSR), 0);
    const int channel = Open(O_RDWR | O_NONBLOCK);
    ASSERT_GE(channel, 0);
    PObjectWaitGroup waitGroup("fifo_read_write_ready");
    ASSERT_TRUE(waitGroup.AddFile(channel, ObjectWaitMode::Read));
    ASSERT_TRUE(waitGroup.AddFile(channel, ObjectWaitMode::Write));
    ASSERT_TRUE(waitGroup.AddFile(channel, ObjectWaitMode::ReadWrite));

    uint8_t readyFlags = 0;
    ASSERT_TRUE(waitGroup.WaitTimeout(TimeValNanos::zero, &readyFlags, sizeof(readyFlags)));
    EXPECT_EQ(readyFlags, 0x06);
    std::array<char, PIPE_BUF> buffer = {};
    ASSERT_EQ(write(channel, buffer.data(), buffer.size()), ssize_t(buffer.size()));
    ASSERT_TRUE(waitGroup.WaitTimeout(TimeValNanos::zero, &readyFlags, sizeof(readyFlags)));
    EXPECT_EQ(readyFlags, 0x05);
    ASSERT_EQ(read(channel, buffer.data(), 1), 1);
    ASSERT_TRUE(waitGroup.WaitTimeout(TimeValNanos::zero, &readyFlags, sizeof(readyFlags)));
    EXPECT_EQ(readyFlags, 0x05);
    ASSERT_EQ(read(channel, buffer.data(), buffer.size()), ssize_t(buffer.size() - 1));
    ASSERT_TRUE(waitGroup.WaitTimeout(TimeValNanos::zero, &readyFlags, sizeof(readyFlags)));
    EXPECT_EQ(readyFlags, 0x06);
}

TEST_F(FIFOTest, UnlinkPreservesOpenChannelAndRecreationCreatesIndependentChannel)
{
    ASSERT_EQ(mkfifo(m_Path.c_str(), S_IRUSR | S_IWUSR), 0);
    const int original = Open(O_RDWR | O_NONBLOCK);
    ASSERT_GE(original, 0);
    ASSERT_EQ(unlink(m_Path.c_str()), 0);
    struct stat status;
    EXPECT_EQ(stat(m_Path.c_str(), &status), -1);
    EXPECT_EQ(errno, ENOENT);
    ASSERT_EQ(mkfifo(m_Path.c_str(), S_IRUSR | S_IWUSR), 0);
    const int replacement = Open(O_RDWR | O_NONBLOCK);
    ASSERT_GE(replacement, 0);
    ASSERT_EQ(write(original, "a", 1), 1);
    char value = 0;
    EXPECT_EQ(read(replacement, &value, 1), -1);
    EXPECT_EQ(errno, EAGAIN);
    EXPECT_EQ(read(original, &value, 1), 1);
    EXPECT_EQ(value, 'a');
    ASSERT_EQ(write(replacement, "b", 1), 1);
    EXPECT_EQ(read(replacement, &value, 1), 1);
    EXPECT_EQ(value, 'b');
}

TEST_F(FIFOTest, LastCloseDiscardsUnreadDataWithoutRemovingName)
{
    ASSERT_EQ(mkfifo(m_Path.c_str(), S_IRUSR | S_IWUSR), 0);
    const int reader = Open(O_RDONLY | O_NONBLOCK);
    ASSERT_GE(reader, 0);
    const int writer = Open(O_WRONLY | O_NONBLOCK);
    ASSERT_GE(writer, 0);
    ASSERT_EQ(write(writer, "old", 3), 3);
    Close(reader);
    Close(writer);
    const int reopened = Open(O_RDWR | O_NONBLOCK);
    ASSERT_GE(reopened, 0);
    char value = 0;
    EXPECT_EQ(read(reopened, &value, 1), -1);
    EXPECT_EQ(errno, EAGAIN);
    ASSERT_EQ(write(reopened, "n", 1), 1);
    EXPECT_EQ(read(reopened, &value, 1), 1);
    EXPECT_EQ(value, 'n');
}

TEST_F(FIFOTest, MakeFIFOAtResolvesRelativePathsAndIgnoresDirectoryForAbsolutePaths)
{
    const int directory = Open(O_RDONLY | O_DIRECTORY, m_DirectoryPath);
    ASSERT_GE(directory, 0);
    ASSERT_EQ(mkfifoat(directory, "fifo", S_IRUSR | S_IWUSR), 0);
    ASSERT_GE(Open(O_RDWR | O_NONBLOCK), 0);
    ASSERT_EQ(unlink(m_Path.c_str()), 0);
    EXPECT_EQ(mkfifoat(-1, "fifo", S_IRUSR | S_IWUSR), -1);
    EXPECT_EQ(errno, EBADF);
    ASSERT_EQ(mkfifoat(-1, m_Path.c_str(), S_IRUSR | S_IWUSR), 0);
    ASSERT_GE(Open(O_RDWR | O_NONBLOCK), 0);
}

}
