// This file is part of PadOS.
//
// Copyright (c) 2018-2024 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////
// Created: 27.04.2018 22:30:54


#include <Kernel/KConditionVariable.h>
#include <Kernel/KIRQGuard.h>
#include <Kernel/KLogging.h>
#include <Kernel/KSchedulerLock.h>
#include <Kernel/KTime.h>
#include <Kernel/Scheduler.h>
#include <PadOS/Time.h>
#include <System/ExceptionHandling.h>

namespace kernel
{

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

KConditionVariable::KConditionVariable(const char* name, clockid_t clockID) : KNamedObject(name, KNamedObjectType::ConditionVariable), m_ClockID(clockID)
{
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

KConditionVariable::~KConditionVariable()
{
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PErrorCode KConditionVariable::WaitInternal(KWaitMutex lock, bool cancelable, TimeValNanos deadline)
{
    KThreadCB*          thread  = gk_CurrentThread;
    const bool          timed   = !deadline.IsInfinit();
    const ThreadState   state   = timed ? ThreadState_Sleeping : ThreadState_Waiting;

    KThreadWaitNode waitNode;
    KThreadWaitNode sleepNode;

    {
        KSchedulerLock schedulerLock;

#ifdef PADOS_MODULE_POSIX_SIGNALS
        if (cancelable && kis_thread_canceled()) {
            return PErrorCode::INTR;
        }
#endif
        if (timed)
        {
            if (kget_monotonic_time() >= deadline) {
                return PErrorCode::TIMEDOUT;
            }
            sleepNode.m_Thread = thread;
            sleepNode.m_ResumeTime = deadline;
            add_to_sleep_list(&sleepNode);
        }
        waitNode.m_Thread = thread;
        m_WaitQueue.Append(&waitNode);
        thread->SetState(state);
        thread->SetBlockingObject(this);
        lock.Unlock();

        KSWITCH_CONTEXT();
    }
    // Detach both nodes before the thread can block on the mutex again.
    PScopeExit relock([&lock]() { lock.Lock(); });

    for (;;)
    {
        KSchedulerLock schedulerLock;

        if (!waitNode.IsListMember())
        {
            thread->SetBlockingObject(nullptr);
            sleepNode.Detatch();
            return waitNode.m_TargetDeleted ? PErrorCode::INVAL : PErrorCode::Success;
        }
#ifdef PADOS_MODULE_POSIX_SIGNALS
        if (cancelable && kis_thread_canceled())
        {
            thread->SetBlockingObject(nullptr);
            waitNode.Detatch();
            sleepNode.Detatch();
            return PErrorCode::INTR;
        }
#endif
        if (timed && !sleepNode.IsListMember())
        {
            thread->SetBlockingObject(nullptr);
            waitNode.Detatch();
            return PErrorCode::TIMEDOUT;
        }
        // Stay registered across unrelated wakeups so a notification cannot
        // fall between removing the waiter and registering it again.
        thread->SetState(state);
        KSWITCH_CONTEXT();
    }
}

PErrorCode KConditionVariable::WaitTimeoutInternal(KWaitMutex lock, bool cancelable, TimeValNanos timeout)
{
    return WaitInternal(lock, cancelable, timeout.IsInfinit() ? TimeValNanos::infinit : kget_monotonic_time() + timeout);
}

PErrorCode KConditionVariable::WaitDeadlineInternal(KWaitMutex lock, bool cancelable, clockid_t clockID, TimeValNanos clockDeadline)
{
    TimeValNanos        deadline;
    const PErrorCode    result = kconvert_clock_to_monotonic(clockID, clockDeadline, deadline);

    if (result != PErrorCode::Success) {
        return result;
    }
    return WaitInternal(lock, cancelable, deadline);
}

PErrorCode KConditionVariable::IRQWait()
{
    IRQEnableState irqState = get_interrupt_enabled_state();
    
    if (irqState == IRQEnableState::Enabled)
    {
        p_system_log<PLogSeverity::ERROR>(LogCatKernel_General, "KConditionVariable::IRQWait() called with interrupts enabled!");
        return PErrorCode::INVAL;
    }
    
    KThreadCB* thread = gk_CurrentThread;
    
    for (;;)
    {
        KThreadWaitNode waitNode;

        waitNode.m_Thread = thread;
        thread->SetState(ThreadState_Waiting);
        m_WaitQueue.Append(&waitNode);

        thread->SetBlockingObject(this);

        KSWITCH_CONTEXT();
        set_interrupt_enabled_state(IRQEnableState::Enabled); // Enable interrupts and allow the scheduled context switch to happen.
        set_interrupt_enabled_state(irqState); // Disable interrupts again when we wake up.

        thread->SetBlockingObject(nullptr);

        if (waitNode.m_TargetDeleted) {
            return PErrorCode::INVAL;
        }
        if (!waitNode.Detatch())
        {
            return PErrorCode::Success;
        }                
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PErrorCode KConditionVariable::IRQWaitDeadline(TimeValNanos deadline)
{
    return IRQWaitClock(m_ClockID, deadline);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PErrorCode KConditionVariable::IRQWaitClock(clockid_t clockID, TimeValNanos clockDeadline)
{
    IRQEnableState irqState = get_interrupt_enabled_state();
    
    if (irqState == IRQEnableState::Enabled)
    {
        p_system_log<PLogSeverity::ERROR>(LogCatKernel_General, "KConditionVariable::IRQWaitDeadline() called with interrupts enabled!");
        return PErrorCode::INVAL;
    }
    return IRQWaitDeadlineInternal(nullptr, clockID, clockDeadline);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PErrorCode KConditionVariable::IRQWaitTimeout(TimeValNanos timeout)
{
    return IRQWaitClock(CLOCK_MONOTONIC_COARSE, (!timeout.IsInfinit()) ? (kget_monotonic_time() + timeout) : TimeValNanos::infinit);
}

PErrorCode KConditionVariable::IRQWait(KIRQGuard& irqGuard)
{
    return IRQWaitClock(irqGuard, CLOCK_MONOTONIC, TimeValNanos::infinit);
}

PErrorCode KConditionVariable::IRQWaitTimeout(KIRQGuard& irqGuard, TimeValNanos timeout)
{
    const TimeValNanos deadline = timeout.IsInfinit() ? TimeValNanos::infinit : kget_monotonic_time() + timeout;
    return IRQWaitClock(irqGuard, CLOCK_MONOTONIC_COARSE, deadline);
}

PErrorCode KConditionVariable::IRQWaitDeadline(KIRQGuard& irqGuard, TimeValNanos deadline)
{
    return IRQWaitClock(irqGuard, m_ClockID, deadline);
}

PErrorCode KConditionVariable::IRQWaitClock(KIRQGuard& irqGuard, clockid_t clockID, TimeValNanos deadline)
{
    if (!irqGuard.CanWait() || is_in_isr() || __get_PRIMASK() != 0 || __get_FAULTMASK() != 0) {
        return PErrorCode::INVAL;
    }
    return IRQWaitDeadlineInternal(&irqGuard, clockID, deadline);
}

///////////////////////////////////////////////////////////////////////////////
/// Wakeup 1 or more threads waiting for the condition. If threadCount is 0 all
/// waiting threads will be woken up, if threadCount is > 0, up to threadCount
/// number of threads are woken up.
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PErrorCode KConditionVariable::Wakeup(int threadCount)
{
    CRITICAL_BEGIN(CRITICAL_IRQ)
    {
        if (wakeup_wait_queue(&m_WaitQueue, 0, threadCount)) KSWITCH_CONTEXT();
    } CRITICAL_END;    
    return PErrorCode::Success;
}

PErrorCode KConditionVariable::IRQWaitDeadlineInternal(KIRQGuard* irqGuard, clockid_t clockID, TimeValNanos clockDeadline)
{
    const IRQEnableState irqState = get_interrupt_enabled_state();

    TimeValNanos deadline;
    const PErrorCode result = kconvert_clock_to_monotonic(clockID, clockDeadline, deadline);
    if (result != PErrorCode::Success) {
        return result;
    }

    KThreadCB* thread = gk_CurrentThread;

    for (;;)
    {
        KThreadWaitNode waitNode;
        KThreadWaitNode sleepNode;

        if (deadline.IsInfinit() || kget_monotonic_time() < deadline)
        {
            waitNode.m_Thread      = thread;

            m_WaitQueue.Append(&waitNode);
            if (!deadline.IsInfinit())
            {
                thread->SetState(ThreadState_Sleeping);
                sleepNode.m_Thread = thread;
                sleepNode.m_ResumeTime = deadline;
                add_to_sleep_list(&sleepNode);
            }
            else
            {
                thread->SetState(ThreadState_Waiting);
            }
        }
        else
        {
            return PErrorCode::TIMEDOUT;
        }

        thread->SetBlockingObject(this);

        KSWITCH_CONTEXT();
        if (irqGuard != nullptr)
        {
            irqGuard->Unlock(); // Restore the source IRQ and BASEPRI after the waiter is visible.
            irqGuard->Lock(); // Reacquire both protections before inspecting the wait nodes.
        }
        else
        {
            set_interrupt_enabled_state(IRQEnableState::Enabled);
            set_interrupt_enabled_state(irqState);
        }

        thread->SetBlockingObject(nullptr);

        sleepNode.Detatch();
        if (waitNode.m_TargetDeleted) {
            return PErrorCode::INVAL;
        }
        if (!waitNode.Detatch()) {
            return PErrorCode::Success;
        }
    }
}

} // namespace kernel
