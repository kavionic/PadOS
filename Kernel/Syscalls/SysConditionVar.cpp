// This file is part of PadOS.
//
// Copyright (c) 2025 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////
// Created: 30.08.2025 15:00

#include <sys/pados_syscalls.h>

#include <Kernel/KConditionVariable.h>
#include <Kernel/KWaitMutex.h>
#include <Kernel/Syscalls.h>
#include <System/ExceptionHandling.h>

namespace kernel
{

extern "C"
{
///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PErrorCode sys_condition_var_create(handle_id* outHandle, const char* name, clockid_t clockID)
{
    try
    {
        *outHandle = KNamedObject::RegisterObject_trw(ptr_new<KConditionVariable>(name, clockID));
        return PErrorCode::Success;
    }
    PERROR_CATCH_RET_CODE;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PErrorCode sys_condition_var_delete(handle_id handle)
{
    try
    {
        KNamedObject::FreeHandle_trw(handle, KConditionVariable::ObjectType);
        return PErrorCode::Success;
    }
    PERROR_CATCH_RET_CODE;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PErrorCode sys_condition_var_wait(handle_id handle, uint32_t* mutexWord)
{
    return KNamedObject::ForwardToHandle<KConditionVariable>(handle, PErrorCode::INVAL, &KConditionVariable::WaitCancelable, KWaitMutex(mutexWord));
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PErrorCode sys_condition_var_wait_timeout_ns(handle_id handle, uint32_t* mutexWord, bigtime_t timeout)
{
    return KNamedObject::ForwardToHandle<KConditionVariable>(
        handle,
        PErrorCode::INVAL,
        &KConditionVariable::WaitTimeoutCancelable,
        KWaitMutex(mutexWord),
        TimeValNanos::FromNanoseconds(timeout));
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PErrorCode sys_condition_var_wait_deadline_ns(handle_id handle, uint32_t* mutexWord, bigtime_t deadline)
{
    return KNamedObject::ForwardToHandle<KConditionVariable>(
        handle,
        PErrorCode::INVAL,
        &KConditionVariable::WaitDeadlineCancelable,
        KWaitMutex(mutexWord),
        TimeValNanos::FromNanoseconds(deadline));
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PErrorCode sys_condition_var_wait_clock_ns(handle_id handle, uint32_t* mutexWord, clockid_t clockID, bigtime_t deadline)
{
    return KNamedObject::ForwardToHandle<KConditionVariable>(
        handle,
        PErrorCode::INVAL,
        &KConditionVariable::WaitClockCancelable,
        KWaitMutex(mutexWord),
        clockID,
        TimeValNanos::FromNanoseconds(deadline));
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PErrorCode sys_condition_var_wakeup_one(handle_id handle)
{
    return KNamedObject::ForwardToHandle<KConditionVariable>(handle, PErrorCode::INVAL, &KConditionVariable::WakeupOne);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PErrorCode sys_condition_var_wakeup_all(handle_id handle)
{
    return KNamedObject::ForwardToHandle<KConditionVariable>(handle, PErrorCode::INVAL, &KConditionVariable::WakeupAll);
}

} // extern "C"

} // namespace kernel
