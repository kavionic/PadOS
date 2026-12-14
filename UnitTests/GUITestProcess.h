// This file is part of PadOS.
//
// Copyright (c) 2026 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////

#pragma once

#include <cstddef>
#include <cstdint>
#include <type_traits>

#include <errno.h>
#include <limits.h>
#include <sys/types.h>
#include <unistd.h>

namespace pados_tests_gui_process
{

template<typename TValue>
bool read_value(int descriptor, TValue& value)
{
    static_assert(std::is_trivially_copyable_v<TValue>);
    uint8_t* const  bytes   = reinterpret_cast<uint8_t*>(&value);
    size_t          offset  = 0;
    while (offset < sizeof(value))
    {
        const ssize_t count = read(descriptor, bytes + offset, sizeof(value) - offset);
        if (count > 0) {
            offset += size_t(count);
        } else if (count == 0 || errno != EINTR) {
            return false;
        }
    }
    return true;
}

template<typename TValue>
bool write_value(int descriptor, const TValue& value)
{
    static_assert(std::is_trivially_copyable_v<TValue> && sizeof(TValue) <= PIPE_BUF);
    ssize_t count;
    do {
        count = write(descriptor, &value, sizeof(value));
    } while (count == -1 && errno == EINTR);
    return count == ssize_t(sizeof(value));
}

}

// Child applications exchange fixed-size observations through private pipes.
class PGUITestProcess
{
public:
    explicit PGUITestProcess(const char* path);
    ~PGUITestProcess();

    template<typename TValue>
    bool Send(const TValue& value)
    {
        return pados_tests_gui_process::write_value(m_RequestDescriptor, value);
    }

    template<typename TValue>
    bool Receive(TValue& value)
    {
        return pados_tests_gui_process::read_value(m_ReplyDescriptor, value);
    }

    int Wait();

private:
    PGUITestProcess(const PGUITestProcess&) = delete;

    PGUITestProcess& operator=(const PGUITestProcess&) = delete;

    int     m_RequestDescriptor = -1;
    int     m_ReplyDescriptor   = -1;
    pid_t   m_ProcessID         = -1;
};
