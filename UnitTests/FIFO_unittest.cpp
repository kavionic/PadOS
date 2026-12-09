// This file is part of PadOS.
//
// Copyright (c) 2026 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////

#include <cerrno>
#include <cstdlib>
#include <list>

#include <fcntl.h>
#include <signal.h>
#include <sys/stat.h>
#include <unistd.h>

#include <gtest/gtest.h>

#include <Storage/FSNode.h>
#include <Utils/String.h>

namespace fifo_tests
{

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
