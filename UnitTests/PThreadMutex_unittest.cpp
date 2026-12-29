// This file is part of PadOS.
//
// Copyright (c) 2026 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////

#include <cerrno>
#include <cstdint>
#include <thread>
#include <type_traits>

#include <pthread.h>

#include <sys/pados_syscalls.h>
#include <PadOS/Time.h>
#include <Threads/ConditionVariable.h>
#include <Threads/Mutex.h>
#include <Threads/ObjectWaitGroup.h>
#include <gtest/gtest.h>

static_assert(!std::is_copy_constructible_v<PMutex>);
static_assert(!std::is_move_constructible_v<PMutex>);

TEST(AddressWait, ComparesBeforeSleeping)
{
    uint32_t word = 7;

    EXPECT_EQ(address_wait_clock_ns(&word, 6, CLOCK_MONOTONIC, 0), PErrorCode::AGAIN);
    EXPECT_EQ(address_wait_clock_ns(&word, 7, CLOCK_MONOTONIC, 0), PErrorCode::TIMEDOUT);
}

TEST(AddressWait, StoreBeforeWakeCannotBeLost)
{
    uint32_t word = 0;

    std::thread writer([&word]()
    {
        __atomic_store_n(&word, 1, __ATOMIC_RELEASE);
        address_wakeup_all(&word);
    });

    const TimeValNanos  deadline    = get_monotonic_time() + TimeValNanos::FromSeconds(1.0);
    const PErrorCode    result      = address_wait_clock_ns(&word, 0, CLOCK_MONOTONIC, deadline.AsNanoseconds());

    writer.join();
    EXPECT_TRUE(result == PErrorCode::Success || result == PErrorCode::AGAIN);
    EXPECT_EQ(__atomic_load_n(&word, __ATOMIC_ACQUIRE), 1U);
}

TEST(PthreadMutex, ChecksOwnershipAndTimesOutUnderContention)
{
    pthread_mutex_t mutex = PTHREAD_ERRORCHECK_MUTEX_INITIALIZER_NP;

    ASSERT_EQ(pthread_mutex_lock(&mutex), 0);
    EXPECT_EQ(pthread_mutex_trylock(&mutex), EBUSY);
    EXPECT_EQ(pthread_mutex_lock(&mutex), EDEADLK);

    std::thread contender([&mutex]()
    {
        EXPECT_EQ(pthread_mutex_unlock(&mutex), EPERM);
        EXPECT_EQ(pthread_mutex_trylock(&mutex), EBUSY);

        const timespec deadline = (get_monotonic_time() + TimeValNanos::FromMilliseconds(2)).AsTimespec();

        EXPECT_EQ(pthread_mutex_clocklock(&mutex, CLOCK_MONOTONIC, &deadline), ETIMEDOUT);
    });

    contender.join();
    EXPECT_EQ(pthread_mutex_unlock(&mutex), 0);
    EXPECT_EQ(pthread_mutex_trylock(&mutex), 0);
    EXPECT_EQ(pthread_mutex_unlock(&mutex), 0);
    EXPECT_EQ(pthread_mutex_destroy(&mutex), 0);
}

TEST(PthreadMutex, RecursiveWaitPreservesLockDepth)
{
    PMutex              mutex("recursive", PEMutexRecursionMode_Recurse);
    PConditionVariable  condition("recursive");

    ASSERT_TRUE(mutex.Lock());
    ASSERT_TRUE(mutex.TryLock());
    EXPECT_FALSE(condition.WaitTimeout(mutex, TimeValNanos::FromMilliseconds(2)));
    EXPECT_EQ(get_last_error(), ETIMEDOUT);
    EXPECT_TRUE(mutex.Unlock());
    EXPECT_TRUE(mutex.IsLocked());
    EXPECT_TRUE(mutex.Unlock());
    EXPECT_FALSE(mutex.IsLocked());
}

TEST(PthreadMutex, ConditionWaitReacquiresMutexAfterNotification)
{
    PMutex              mutex("condition", PEMutexRecursionMode_RaiseError);
    PConditionVariable  condition("condition");

    ASSERT_TRUE(mutex.Lock());

    std::thread notifier([&mutex, &condition]()
    {
        CRITICAL_SCOPE(mutex);
        EXPECT_TRUE(condition.WakeupOne());
    });

    EXPECT_TRUE(condition.WaitDeadline(mutex, get_monotonic_time() + TimeValNanos::FromSeconds(1.0)));
    EXPECT_TRUE(mutex.IsLocked());
    EXPECT_TRUE(mutex.Unlock());
    notifier.join();
}

TEST(PthreadMutex, WaitGroupReportsConditionAndReacquiresMutex)
{
    PMutex              mutex("group", PEMutexRecursionMode_RaiseError);
    PConditionVariable  condition("group");
    PObjectWaitGroup    group("group");
    uint8_t             flags = 0;

    ASSERT_TRUE(group.AddObject(condition));
    ASSERT_TRUE(mutex.Lock());

    std::thread notifier([&mutex, &condition]()
    {
        CRITICAL_SCOPE(mutex);
        EXPECT_TRUE(condition.WakeupAll());
    });

    EXPECT_TRUE(group.WaitTimeout(mutex, TimeValNanos::FromSeconds(1.0), &flags, sizeof(flags)));
    EXPECT_EQ(flags, 1);
    EXPECT_TRUE(mutex.IsLocked());
    EXPECT_FALSE(group.WaitTimeout(mutex, TimeValNanos::zero, &flags, sizeof(flags)));
    EXPECT_EQ(get_last_error(), ETIMEDOUT);
    EXPECT_EQ(flags, 0);
    EXPECT_TRUE(mutex.IsLocked());
    EXPECT_TRUE(mutex.Unlock());
    notifier.join();
}
