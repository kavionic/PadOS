// This file is part of PadOS.
//
// Copyright (c) 2026 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////

#include <Kernel/KAddressWait.h>
#include <Kernel/KSchedulerLock.h>
#include <Kernel/KThreadWaitNode.h>
#include <Kernel/KTime.h>
#include <Kernel/Scheduler.h>
#include <Utils/IntrusiveList.h>

namespace kernel
{

struct KAddressWaiter : PIntrusiveListNode<KAddressWaiter>
{
    const uint32_t* Address;
    KThreadCB*      Thread;
};

static constexpr size_t ADDRESS_WAIT_BUCKET_COUNT = 64;

static PIntrusiveList<KAddressWaiter>& kaddress_wait_queue(const uint32_t* address)
{
    static constinit PIntrusiveList<KAddressWaiter> queues[ADDRESS_WAIT_BUCKET_COUNT];

    return queues[reinterpret_cast<uintptr_t>(address) / sizeof(uint32_t) % ADDRESS_WAIT_BUCKET_COUNT];
}

static PErrorCode kwait_on_address(const uint32_t* address, uint32_t expected, TimeValNanos deadline)
{
    PIntrusiveList<KAddressWaiter>& queue = kaddress_wait_queue(address);
    KAddressWaiter                  waiter;
    KThreadWaitNode                 sleepNode;

    waiter.Address = address;
    waiter.Thread = gk_CurrentThread;

    {
        KSchedulerLock schedulerLock;

        // The comparison and registration must be indivisible with respect to a wakeup.
        if (__atomic_load_n(address, __ATOMIC_RELAXED) != expected) {
            return PErrorCode::AGAIN;
        }
        if (deadline.IsInfinit())
        {
            waiter.Thread->SetState(ThreadState_Waiting);
        }
        else
        {
            if (kget_monotonic_time() >= deadline) {
                return PErrorCode::TIMEDOUT;
            }
            waiter.Thread->SetState(ThreadState_Sleeping);
            sleepNode.m_Thread = waiter.Thread;
            sleepNode.m_ResumeTime = deadline;
            add_to_sleep_list(&sleepNode);
        }
        queue.Append(&waiter);
        KSWITCH_CONTEXT();
    }
    KSchedulerLock schedulerLock;

    const bool timedOut = !sleepNode.Detatch() && !deadline.IsInfinit();

    if (waiter.IsListMember())
    {
        queue.Remove(&waiter);
        return timedOut ? PErrorCode::TIMEDOUT : PErrorCode::INTR;
    }
    return PErrorCode::Success;
}

static PErrorCode kwakeup_address(const uint32_t* address, bool wakeAll)
{
    PIntrusiveList<KAddressWaiter>& queue       = kaddress_wait_queue(address);
    bool                            reschedule  = false;

    KSchedulerLock schedulerLock;

    for (KAddressWaiter* waiter = queue.GetFirst(); waiter != nullptr;)
    {
        KAddressWaiter* next = queue.GetNext(waiter);

        if (waiter->Address == address)
        {
            KThreadCB* thread = waiter->Thread;

            // A timeout or signal may already have made the thread runnable.
            if (thread->GetState() == ThreadState_Waiting || thread->GetState() == ThreadState_Sleeping)
            {
                queue.Remove(waiter);
                add_thread_to_ready_list(thread);
                reschedule |= thread->m_PriorityLevel > gk_CurrentThread->m_PriorityLevel;

                if (!wakeAll) {
                    break;
                }
            }
        }
        waiter = next;
    }
    if (reschedule) {
        KSWITCH_CONTEXT();
    }
    return PErrorCode::Success;
}

PErrorCode kaddress_wait(const uint32_t* address, uint32_t expected)
{
    return kwait_on_address(address, expected, TimeValNanos::infinit);
}

PErrorCode kaddress_wait_clock(const uint32_t* address, uint32_t expected, clockid_t clockID, TimeValNanos deadline)
{
    TimeValNanos        monotonicDeadline;
    const PErrorCode    result = kconvert_clock_to_monotonic(clockID, deadline, monotonicDeadline);

    if (result != PErrorCode::Success) {
        return result;
    }
    return kwait_on_address(address, expected, monotonicDeadline);
}

PErrorCode kaddress_wakeup_one(const uint32_t* address)
{
    return kwakeup_address(address, false);
}

PErrorCode kaddress_wakeup_all(const uint32_t* address)
{
    return kwakeup_address(address, true);
}

} // namespace kernel
