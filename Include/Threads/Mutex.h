// This file is part of PadOS.
//
// Copyright (c) 2018-2025 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////
// Created: 25.04.2018 20:52:53

#pragma once

#include <pthread.h>

#include <System/System.h>
#include <Threads/Threads.h>

class PMutex
{
public:
    PMutex(const char*, PEMutexRecursionMode recursionMode, clockid_t clockID = CLOCK_MONOTONIC)
    {
        const int type = (recursionMode == PEMutexRecursionMode_Recurse) ? PTHREAD_MUTEX_RECURSIVE
            : (recursionMode == PEMutexRecursionMode_Block) ? PTHREAD_MUTEX_NORMAL : PTHREAD_MUTEX_ERRORCHECK;

        pthread_mutexattr_t attributes;

        pthread_mutexattr_init(&attributes);
        pthread_mutexattr_settype(&attributes, type);
        pthread_mutexattr_setclock(&attributes, clockID);
        pthread_mutex_init(&m_Mutex, &attributes);
        pthread_mutexattr_destroy(&attributes);
    }

    ~PMutex() { pthread_mutex_destroy(&m_Mutex); }

    PMutex(const PMutex&) = delete;
    PMutex& operator=(const PMutex&) = delete;

    bool    Lock() { return ParseResult(pthread_mutex_lock(&m_Mutex)); }
    bool    LockTimeout(TimeValNanos timeout) { return ParseResult(pthread_mutex_lock_timeout_ns_np(&m_Mutex, timeout.AsNanoseconds())); }
    bool    LockDeadline(TimeValNanos deadline)
    {
        const timespec time = deadline.AsTimespec();

        return ParseResult(pthread_mutex_timedlock(&m_Mutex, &time));
    }
    bool    TryLock() { return ParseResult(pthread_mutex_trylock(&m_Mutex)); }
    bool    Unlock() { return ParseResult(pthread_mutex_unlock(&m_Mutex)); }
    bool    IsLocked() const { return pthread_mutex_islocked_np(&m_Mutex) != 0; }

    pthread_mutex_t*    GetNativeHandle() { return &m_Mutex; }
    uint32_t*           GetWaitWord() { return pthread_mutex_wait_word_np(&m_Mutex); }

private:
    static bool ParseResult(int result)
    {
        if (result != 0) {
            set_last_error(result);
        }
        return result == 0;
    }

    pthread_mutex_t m_Mutex;
};

class MutexObjGuard
{
    public:
    MutexObjGuard(PMutex& sema) : m_Mutex(&sema) { m_Mutex->Lock(); }
    ~MutexObjGuard() { if (m_Mutex != nullptr) m_Mutex->Unlock(); }

    MutexObjGuard(MutexObjGuard&& other) : m_Mutex(other.m_Mutex) { m_Mutex = nullptr; }

    private:
    PMutex* m_Mutex;

    MutexObjGuard(MutexObjGuard& other)  = delete;
};

inline MutexObjGuard    critical_create_guard(PMutex& sema) { return MutexObjGuard(sema); }
