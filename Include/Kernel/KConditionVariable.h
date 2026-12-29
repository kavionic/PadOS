// This file is part of PadOS.
//
// Copyright (c) 2018-2020 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////
// Created: 27.04.2018 22:30:54

#pragma once

#include <Kernel/KNamedObject.h>
#include <Kernel/KWaitMutex.h>

namespace kernel
{

class KMutex;
class KIRQGuard;

class KConditionVariable : public KNamedObject
{
public:
    static constexpr KNamedObjectType ObjectType = KNamedObjectType::ConditionVariable;
    
    KConditionVariable(const char* name, clockid_t clockID = CLOCK_MONOTONIC);
    ~KConditionVariable();
    
    PErrorCode  Wait() { return WaitInternal({}, false); }
    PErrorCode  WaitTimeout(TimeValNanos timeout) { return WaitTimeoutInternal({}, false, timeout); }
    PErrorCode  WaitDeadline(TimeValNanos deadline) { return WaitDeadlineInternal({}, false, m_ClockID, deadline); }
    PErrorCode  WaitClock(clockid_t clockID, TimeValNanos deadline) { return WaitDeadlineInternal({}, false, clockID, deadline); }

    PErrorCode  Wait(KMutex& lock) { return WaitInternal(lock, false); }
    PErrorCode  WaitTimeout(KMutex& lock, TimeValNanos timeout) { return WaitTimeoutInternal(lock, false, timeout); }
    PErrorCode  WaitDeadline(KMutex& lock, TimeValNanos deadline) { return WaitDeadlineInternal(lock, false, m_ClockID, deadline); }
    PErrorCode  WaitClock(KMutex& lock, clockid_t clockID, TimeValNanos deadline) { return WaitDeadlineInternal(lock, false, clockID, deadline); }

    PErrorCode  WaitCancelable(KWaitMutex lock) { return WaitInternal(lock, true); }
    PErrorCode  WaitTimeoutCancelable(KWaitMutex lock, TimeValNanos timeout) { return WaitTimeoutInternal(lock, true, timeout); }
    PErrorCode  WaitDeadlineCancelable(KWaitMutex lock, TimeValNanos deadline) { return WaitDeadlineInternal(lock, true, m_ClockID, deadline); }
    PErrorCode  WaitClockCancelable(KWaitMutex lock, clockid_t clockID, TimeValNanos deadline) { return WaitDeadlineInternal(lock, true, clockID, deadline); }

    PErrorCode IRQWait();
    PErrorCode IRQWaitTimeout(TimeValNanos timeout);
    PErrorCode IRQWaitDeadline(TimeValNanos deadline);
    PErrorCode IRQWaitClock(clockid_t clockID, TimeValNanos deadline);

    // Require thread context and a guard whose release enables both the source IRQ and scheduler interrupts.
    // No other IRQ guard or interrupt mask may enclose the wait.
    // Release both protections after enqueueing the waiter, and reacquire them before returning, including on errors.
    // The guard protects the caller's predicate against both immediate and deferred handlers for its IRQ.
    PErrorCode IRQWait(KIRQGuard& irqGuard);
    PErrorCode IRQWaitTimeout(KIRQGuard& irqGuard, TimeValNanos timeout);
    PErrorCode IRQWaitDeadline(KIRQGuard& irqGuard, TimeValNanos deadline);
    PErrorCode IRQWaitClock(KIRQGuard& irqGuard, clockid_t clockID, TimeValNanos deadline);

    PErrorCode  WakeupOne() { return Wakeup(1); }
    PErrorCode  WakeupAll() { return Wakeup(0); }

private:
    PErrorCode  WaitInternal(KWaitMutex lock, bool cancelable, TimeValNanos deadline = TimeValNanos::infinit);
    PErrorCode  WaitTimeoutInternal(KWaitMutex lock, bool cancelable, TimeValNanos timeout);
    PErrorCode  WaitDeadlineInternal(KWaitMutex lock, bool cancelable, clockid_t clockID, TimeValNanos deadline);
    PErrorCode  Wakeup(int threadCount);
    PErrorCode  IRQWaitDeadlineInternal(KIRQGuard* irqGuard, clockid_t clockID, TimeValNanos deadline);

    clockid_t m_ClockID = CLOCK_MONOTONIC;

    KConditionVariable(const KConditionVariable&) = delete;
    KConditionVariable& operator=(const KConditionVariable&) = delete;
};

} // namespace
