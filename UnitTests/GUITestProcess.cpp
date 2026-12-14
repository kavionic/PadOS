// This file is part of PadOS.
//
// Copyright (c) 2026 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////

#include <initializer_list>

#include <fcntl.h>
#include <spawn.h>
#include <sys/wait.h>

#include <System/ExceptionHandling.h>
#include <Utils/String.h>

#include "GUITestProcess.h"

PGUITestProcess::PGUITestProcess(const char* path)
{
    int requests[2] = {-1, -1};
    int replies[2]  = {-1, -1};

    PScopeFail closeDescriptors([&requests, &replies]()
    {
        for (int descriptor : {requests[0], requests[1], replies[0], replies[1]})
        {
            if (descriptor != -1) {
                close(descriptor);
            }
        }
    });
    if (pipe(requests) != 0 || pipe(replies) != 0) {
        PERROR_THROW_CODE(PErrorCode(errno));
    }
    if (fcntl(requests[1], F_SETFL, O_NOSIGPIPE) == -1 || fcntl(replies[1], F_SETFL, O_NOSIGPIPE) == -1) {
        PERROR_THROW_CODE(PErrorCode(errno));
    }

    posix_spawn_file_actions_t actions = nullptr;
    PERROR_ERRORCODE_THROW_ON_FAIL(PErrorCode(posix_spawn_file_actions_init(&actions)));
    PScopeExit destroyActions([&actions]() { posix_spawn_file_actions_destroy(&actions); });
    PERROR_ERRORCODE_THROW_ON_FAIL(PErrorCode(posix_spawn_file_actions_addclose(&actions, requests[1])));
    PERROR_ERRORCODE_THROW_ON_FAIL(PErrorCode(posix_spawn_file_actions_addclose(&actions, replies[0])));

    PString requestDescriptor   = PString::format_string("{}", requests[0]);
    PString replyDescriptor     = PString::format_string("{}", replies[1]);
    char*   arguments[]         = {const_cast<char*>(path), requestDescriptor.data(), replyDescriptor.data(), nullptr};
    PERROR_ERRORCODE_THROW_ON_FAIL(PErrorCode(posix_spawn(&m_ProcessID, path, &actions, nullptr, arguments, environ)));
    close(requests[0]);
    close(replies[1]);
    m_RequestDescriptor = requests[1];
    m_ReplyDescriptor = replies[0];
}

PGUITestProcess::~PGUITestProcess()
{
    Wait();
}

int PGUITestProcess::Wait()
{
    if (m_RequestDescriptor != -1)
    {
        close(m_RequestDescriptor);
        m_RequestDescriptor = -1;
    }
    if (m_ReplyDescriptor != -1)
    {
        close(m_ReplyDescriptor);
        m_ReplyDescriptor = -1;
    }
    if (m_ProcessID == -1) {
        return -1;
    }
    int     status = 0;
    pid_t   result;
    do {
        result = waitpid(m_ProcessID, &status, 0);
    } while (result == -1 && errno == EINTR);
    m_ProcessID = -1;
    return (result != -1 && WIFEXITED(status)) ? WEXITSTATUS(status) : -1;
}
