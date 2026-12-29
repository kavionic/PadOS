// This file is part of PadOS.
//
// Copyright (c) 2020-2025 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////
// Created: 11.07.2020 13:00

#pragma once

#include <pthread.h>

#include <System/HandleObject.h>
#include <Threads/Mutex.h>

class PConditionVariable : public PHandleObject
{
public:
    enum class NoInit {};

    explicit PConditionVariable(NoInit) : PHandleObject(INVALID_HANDLE) {}

    PConditionVariable(const char* name = "", clockid_t clockID = CLOCK_MONOTONIC)
    {
        ParseResult(PErrorCode(pthread_cond_init_named_np(&m_Handle, name, clockID)));
    }

    virtual ~PConditionVariable() override
    {
        if (m_Handle != INVALID_HANDLE)
        {
            pthread_cond_destroy(&m_Handle);
            SetHandle(INVALID_HANDLE);
        }
    }

    PConditionVariable(PConditionVariable&& other) = default;
    PConditionVariable(const PConditionVariable& other) = default;
    PConditionVariable& operator=(const PConditionVariable&) = default;

    bool    Wait(PMutex& lock) { return ParseResult(PErrorCode(pthread_cond_wait(&m_Handle, lock.GetNativeHandle()))); }
    bool    WaitTimeout(PMutex& lock, const TimeValNanos& timeout)
    {
        return ParseResult(PErrorCode(pthread_cond_wait_timeout_ns_np(&m_Handle, lock.GetNativeHandle(), timeout.AsNanoseconds())));
    }
    bool    WaitDeadline(PMutex& lock, const TimeValNanos& deadline)
    {
        const timespec time = deadline.AsTimespec();

        return ParseResult(PErrorCode(pthread_cond_timedwait(&m_Handle, lock.GetNativeHandle(), &time)));
    }

    bool    WakeupOne() { return ParseResult(PErrorCode(pthread_cond_signal(&m_Handle))); }
    bool    WakeupAll() { return ParseResult(PErrorCode(pthread_cond_broadcast(&m_Handle))); }
};
