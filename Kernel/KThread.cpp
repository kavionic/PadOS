// This file is part of PadOS.
//
// Copyright (c) 2025-2026 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////
// Created: 23.10.2025 19:30

#include <Kernel/KPIDNode.h>
#include <Kernel/KPosixSignals.h>
#include <Kernel/KThread.h>
#include <Kernel/KThreadCB.h>
#include <Kernel/KTime.h>
#include <Kernel/Scheduler.h>
#include <Threads/ThreadUserspaceState.h>


namespace kernel
{

thread_local KThread* KThread::st_CurrentThread = nullptr;

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

KThread* KThread::GetCurrentThread()
{
    return st_CurrentThread;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

#ifdef PADOS_MODULE_POSIX_SIGNALS

static void kinitiate_thread_cancellation(KThreadCB& thread) noexcept
{
    thread.m_ThreadUserData->IsCanceled = true;
    if (thread.m_CancelType == THREAD_CANCEL_ASYNCHRONOUS)
    {
        thread.m_ThreadUserData->CancellationPending = true; // Make SIGKILL hard-kill.
        ksend_signal_to_thread(thread, SIGKILL);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void kthread_cancel_pl(KThreadCB& thread) noexcept
{
    kassert(g_PIDMapMutex.IsLocked());

    kassert(thread.m_ThreadUserData != nullptr);

    if (!thread.m_ThreadUserData->CancellationPending)
    {
        thread.m_ThreadUserData->CancellationPending = true;
        if (thread.m_CancelState == THREAD_CANCEL_ENABLE)
        {
            kinitiate_thread_cancellation(thread);
        }
        wakeup_thread(thread, true);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PErrorCode kthread_setcancelstate(PThreadCancelState state, PThreadCancelState* outOldState)
{
    KThreadCB& thread = kget_current_thread();

    kassert(!g_PIDMapMutex.IsLocked());
    KScopedLock lock(g_PIDMapMutex);

    const PThreadCancelState oldState = thread.m_CancelState;

    if (state != oldState)
    {
        PThreadUserData* userData = thread.m_ThreadUserData;
        if (userData == nullptr) {
            return PErrorCode::INVAL;
        }

        thread.m_CancelState = state;

        if (state == THREAD_CANCEL_DISABLE)
        {
            userData->IsCanceled = false;
        }
        else if (userData->CancellationPending)
        {
            kinitiate_thread_cancellation(thread);
        }
    }
    if (outOldState != nullptr) {
        *outOldState = oldState;
    }
    return PErrorCode::Success;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PErrorCode kthread_setcanceltype(PThreadCancelType type, PThreadCancelType* outOldType)
{
    KThreadCB& thread = kget_current_thread();

    kassert(!g_PIDMapMutex.IsLocked());
    KScopedLock lock(g_PIDMapMutex);

    const PThreadCancelType oldType = thread.m_CancelType;

    if (type != oldType)
    {
        thread.m_CancelType = type;
    }
    if (outOldType != nullptr) {
        *outOldType = oldType;
    }
    return PErrorCode::Success;
}

#endif // PADOS_MODULE_POSIX_SIGNALS

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

thread_id kget_thread_id() noexcept
{
    return gk_CurrentThread->GetHandle();
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PErrorCode ksnooze_ns(bigtime_t delayNanos)
{
    return ksnooze_until_ns(kget_monotonic_time_ns() + delayNanos);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PErrorCode ksnooze_ms(bigtime_t millis)
{
    return ksnooze(TimeValNanos::FromMilliseconds(millis));
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PErrorCode ksnooze_until_ns(bigtime_t resumeTimeNanos)
{
    const TimeValNanos resumeTime = TimeValNanos::FromNanoseconds(resumeTimeNanos);
    KThreadCB* thread = gk_CurrentThread;

    KThreadWaitNode waitNode;

    waitNode.m_Thread = thread;
    waitNode.m_ResumeTime = resumeTime + TimeValNanos::FromMilliseconds(1); // Add 1 tick-time to ensure we always round up.

    for (;;)
    {
        CRITICAL_BEGIN(CRITICAL_IRQ)
        {
#ifdef PADOS_MODULE_POSIX_SIGNALS
            if (kis_thread_canceled()) {
                return PErrorCode::INTR;
            }
#endif // PADOS_MODULE_POSIX_SIGNALS
            add_to_sleep_list(&waitNode);
            thread->SetState(ThreadState_Sleeping);
        } CRITICAL_END;

        KSWITCH_CONTEXT();

        CRITICAL_BEGIN(CRITICAL_IRQ)
        {
            waitNode.Detatch();
        } CRITICAL_END;
        if (kget_monotonic_time() >= waitNode.m_ResumeTime)
        {
            return PErrorCode::Success;
        }
        else
        {
            return PErrorCode::INTR;
        }
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PErrorCode ksnooze_until(TimeValNanos resumeTime)
{
    return ksnooze_until_ns(resumeTime.AsNanoseconds());
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PErrorCode ksnooze(TimeValNanos delay)
{
    return ksnooze_ns(delay.AsNanoseconds());
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PErrorCode kyield()
{
    KSWITCH_CONTEXT();
    return PErrorCode::Success;
}



} // namespace kernel
