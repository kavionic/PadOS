// This file is part of PadOS.
//
// Copyright (c) 2026 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////

#include <cstdint>

#include <time.h>

#include <sys/pados_mutex.h>
#include <sys/pados_syscalls.h>
#include <PadOS/Threads.h>
#include <PadOS/Time.h>

// The low bits hold the thread ID. Only the idle thread has ID zero,
// leaving zero available for an unlocked mutex.
static constexpr uint32_t MUTEX_WAITERS = 0x80000000;

enum class UserMutexLockMode
{
    Try,
    Deadline,
    Timeout
};

static inline uint32_t mutex_try_acquire(uint32_t* word, uint32_t owner)
{
    uint32_t previous = 0;

    __atomic_compare_exchange_n(word, &previous, owner, false, __ATOMIC_ACQUIRE, __ATOMIC_RELAXED);

    return previous;
}

static PErrorCode mutex_lock_contended(uint32_t* word, uint32_t owner, uint32_t observed, clockid_t clockID, TimeValNanos deadline)
{
    for (;;)
    {
        if (observed == 0)
        {
            // Carry the wakeup obligation forward for any remaining sleepers.
            observed = mutex_try_acquire(word, owner | MUTEX_WAITERS);

            if (observed == 0) {
                return PErrorCode::Success;
            }
        }
        if ((observed & MUTEX_WAITERS) == 0)
        {
            const uint32_t marked = observed | MUTEX_WAITERS;

            if (!__atomic_compare_exchange_n(word, &observed, marked, false, __ATOMIC_RELAXED, __ATOMIC_RELAXED)) {
                continue;
            }
            observed = marked;
        }
        const PErrorCode error = deadline.IsInfinit() ? address_wait(word, observed) : address_wait_clock_ns(word, observed, clockID, deadline.AsNanoseconds());

        if (error != PErrorCode::Success && error != PErrorCode::AGAIN && error != PErrorCode::INTR) {
            return error;
        }
        observed = 0;
    }
}

static inline PErrorCode mutex_acquire(PUserMutex* mutex, UserMutexLockMode mode, clockid_t clockID, TimeValNanos deadline)
{
    const uint32_t  owner       = get_thread_id();
    const uint32_t  observed    = mutex_try_acquire(&mutex->Owner, owner);

    if (observed == 0) {
        return PErrorCode::Success;
    }
    if ((observed & ~MUTEX_WAITERS) == owner)
    {
        if (mutex->Type == PUSER_MUTEX_RECURSIVE)
        {
            if (mutex->Recursion == UINT32_MAX) {
                return PErrorCode::AGAIN;
            }
            ++mutex->Recursion;

            return PErrorCode::Success;
        }
        if (mode != UserMutexLockMode::Try && mutex->Type == PUSER_MUTEX_ERRORCHECK) {
            return PErrorCode::DEADLK;
        }
    }
    if (mode == UserMutexLockMode::Try) {
        return PErrorCode::BUSY;
    }
    if (mode == UserMutexLockMode::Timeout && !deadline.IsInfinit())
    {
        const TimeValNanos now = get_monotonic_time();

        deadline = (deadline > TimeValNanos::infinit - now) ? TimeValNanos::infinit : now + deadline;
    }
    return mutex_lock_contended(&mutex->Owner, owner, observed, clockID, deadline);
}

extern "C"
{

void user_mutex_lock_word(uint32_t* word, uint32_t threadID)
{
    const uint32_t observed = mutex_try_acquire(word, threadID);

    if (observed != 0) {
        mutex_lock_contended(word, threadID, observed, CLOCK_MONOTONIC, TimeValNanos::infinit);
    }
}

void user_mutex_unlock_word(uint32_t* word)
{
    const uint32_t previous = __atomic_exchange_n(word, 0, __ATOMIC_RELEASE);

    if ((previous & MUTEX_WAITERS) != 0) {
        address_wakeup_one(word);
    }
}

PErrorCode user_mutex_lock(PUserMutex* mutex)
{
    return mutex_acquire(mutex, UserMutexLockMode::Deadline, CLOCK_MONOTONIC, TimeValNanos::infinit);
}

PErrorCode user_mutex_try_lock(PUserMutex* mutex)
{
    return mutex_acquire(mutex, UserMutexLockMode::Try, CLOCK_MONOTONIC, TimeValNanos::zero);
}

PErrorCode user_mutex_lock_clock_ns(PUserMutex* mutex, clockid_t clockID, bigtime_t deadline)
{
    return mutex_acquire(mutex, UserMutexLockMode::Deadline, clockID, TimeValNanos::FromNanoseconds(deadline));
}

PErrorCode user_mutex_lock_timeout_ns(PUserMutex* mutex, bigtime_t timeout)
{
    return mutex_acquire(mutex, UserMutexLockMode::Timeout, CLOCK_MONOTONIC, TimeValNanos::FromNanoseconds(timeout));
}

bool user_mutex_is_locked(const PUserMutex* mutex)
{
    const uint32_t owner = get_thread_id();

    return (__atomic_load_n(&mutex->Owner, __ATOMIC_RELAXED) & ~MUTEX_WAITERS) == owner;
}

PErrorCode user_mutex_unlock(PUserMutex* mutex)
{
    if (mutex->Type != PUSER_MUTEX_NORMAL && !user_mutex_is_locked(mutex)) {
        return PErrorCode::PERM;
    }
    if (mutex->Recursion != 0)
    {
        --mutex->Recursion;

        return PErrorCode::Success;
    }
    user_mutex_unlock_word(&mutex->Owner);

    return PErrorCode::Success;
}

} // extern "C"
