// This file is part of PadOS.
//
// Copyright (c) 2020 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////
// Created: 24.01.2020 14:00

#pragma once
#include <vector>

#include "KNamedObject.h"
#include "KMutex.h"
#include "Ptr/Ptr.h"
#include <Kernel/KTime.h>
#include <Kernel/KConditionVariable.h>
#include <Kernel/KWaitMutex.h>
#include <System/ExceptionHandling.h>

namespace kernel
{
class KMutex;

class KObjectWaitGroup : public KNamedObject
{
public:
    static constexpr KNamedObjectType ObjectType = KNamedObjectType::ObjectWaitGroup;

    KObjectWaitGroup(const char* name);
    ~KObjectWaitGroup();

    void AddObject_trw(KWaitableObject* object, ObjectWaitMode waitMode = ObjectWaitMode::Read);
    template<typename T> void AddObject_trw(Ptr<T> object, ObjectWaitMode waitMode = ObjectWaitMode::Read) { AddObject_trw(ptr_raw_pointer_cast(object), waitMode); }

    void        SetObjects_trw(const std::vector<KWaitableObject*>& objects, ObjectWaitMode waitMode = ObjectWaitMode::Read);
    void        AppendObjects_trw(const std::vector<KWaitableObject*>& objects, ObjectWaitMode waitMode = ObjectWaitMode::Read);
    void        RemoveObject_trw(KWaitableObject* object, ObjectWaitMode waitMode = ObjectWaitMode::Read);
    template<typename T> void RemoveObject_trw(Ptr<T> object, ObjectWaitMode waitMode = ObjectWaitMode::Read) { RemoveObject_trw(ptr_raw_pointer_cast(object), waitMode); }

    void AddFile_trw(int fileHandle, ObjectWaitMode waitMode = ObjectWaitMode::Read);
    void RemoveFile_trw(int fileHandle, ObjectWaitMode waitMode = ObjectWaitMode::Read);

    void Clear_trw();

    void        Wait_trw(void* readyFlagsBuffer = nullptr, size_t readyFlagsSize = 0)
    {
        PERROR_ERRORCODE_THROW_ON_FAIL(Wait(readyFlagsBuffer, readyFlagsSize));
    }
    PErrorCode  Wait(void* readyFlagsBuffer = nullptr, size_t readyFlagsSize = 0)
    {
        return Wait({}, TimeValNanos::infinit, readyFlagsBuffer, readyFlagsSize);
    }

    void        WaitTimeout_trw(TimeValNanos timeout, void* readyFlagsBuffer = nullptr, size_t readyFlagsSize = 0)
    {
        PERROR_ERRORCODE_THROW_ON_FAIL(WaitTimeout(timeout, readyFlagsBuffer, readyFlagsSize));
    }
    PErrorCode  WaitTimeout(TimeValNanos timeout, void* readyFlagsBuffer = nullptr, size_t readyFlagsSize = 0)
    {
        return Wait({}, timeout.IsInfinit() ? TimeValNanos::infinit : kget_monotonic_time() + timeout, readyFlagsBuffer, readyFlagsSize);
    }

    void        WaitDeadline_trw(TimeValNanos deadline, void* readyFlagsBuffer = nullptr, size_t readyFlagsSize = 0)
    {
        PERROR_ERRORCODE_THROW_ON_FAIL(WaitDeadline(deadline, readyFlagsBuffer, readyFlagsSize));
    }
    PErrorCode  WaitDeadline(TimeValNanos deadline, void* readyFlagsBuffer = nullptr, size_t readyFlagsSize = 0)
    {
        return Wait({}, deadline, readyFlagsBuffer, readyFlagsSize);
    }

    void        Wait_trw(KMutex& lock, void* readyFlagsBuffer = nullptr, size_t readyFlagsSize = 0)
    {
        PERROR_ERRORCODE_THROW_ON_FAIL(Wait(lock, readyFlagsBuffer, readyFlagsSize));
    }
    PErrorCode  Wait(KMutex& lock, void* readyFlagsBuffer = nullptr, size_t readyFlagsSize = 0)
    {
        return Wait(lock, TimeValNanos::infinit, readyFlagsBuffer, readyFlagsSize);
    }

    void        WaitTimeout_trw(KMutex& lock, TimeValNanos timeout, void* readyFlagsBuffer = nullptr, size_t readyFlagsSize = 0)
    {
        PERROR_ERRORCODE_THROW_ON_FAIL(WaitTimeout(lock, timeout, readyFlagsBuffer, readyFlagsSize));
    }
    PErrorCode  WaitTimeout(KMutex& lock, TimeValNanos timeout, void* readyFlagsBuffer = nullptr, size_t readyFlagsSize = 0)
    {
        return Wait(lock, timeout.IsInfinit() ? TimeValNanos::infinit : kget_monotonic_time() + timeout, readyFlagsBuffer, readyFlagsSize);
    }

    void        WaitDeadline_trw(KMutex& lock, TimeValNanos deadline, void* readyFlagsBuffer = nullptr, size_t readyFlagsSize = 0)
    {
        PERROR_ERRORCODE_THROW_ON_FAIL(WaitDeadline(lock, deadline, readyFlagsBuffer, readyFlagsSize));
    }
    PErrorCode  WaitDeadline(KMutex& lock, TimeValNanos deadline, void* readyFlagsBuffer = nullptr, size_t readyFlagsSize = 0)
    {
        return Wait(lock, deadline, readyFlagsBuffer, readyFlagsSize);
    }

    void WaitUser_trw(uint32_t* mutexWord, TimeValNanos deadline, void* readyFlagsBuffer, size_t readyFlagsSize)
    {
        PERROR_ERRORCODE_THROW_ON_FAIL(Wait(KWaitMutex(mutexWord), deadline, readyFlagsBuffer, readyFlagsSize));
    }

private:
    void        AddObjectInternal_trw(KWaitableObject* object, ObjectWaitMode waitMode);
    void        RemoveObjectInternal_trw(KWaitableObject* object, ObjectWaitMode waitMode);
    void        ClearInternal_trw();
    void        WaitForBlockedThread_trw(TimeValNanos deadline = TimeValNanos::infinit);
    PErrorCode  Wait(KWaitMutex lock, TimeValNanos deadline, void* readyFlagsBuffer, size_t readyFlagsSize) noexcept;

    KMutex m_Mutex;

    std::vector<std::pair<KWaitableObject*, ObjectWaitMode>> m_Objects;
    std::vector<KThreadWaitNode>    m_WaitNodes;
    KThreadWaitNode                 m_SleepNode;
    KConditionVariable              m_BlockedThreadCondition;
    KThreadCB* volatile             m_BlockedThread = nullptr;
    std::atomic_int32_t             m_ObjListModsPending = 0;
};

handle_id   kobject_wait_group_create_trw(const char* name);
void        kobject_wait_group_delete_trw(handle_id handle);
void        kobject_wait_group_add_object_trw(handle_id handle, handle_id objectHandle, ObjectWaitMode waitMode = ObjectWaitMode::Read);
void        kobject_wait_group_remove_object_trw(handle_id handle, handle_id objectHandle, ObjectWaitMode waitMode = ObjectWaitMode::Read);
void        kobject_wait_group_add_file_trw(handle_id handle, int fileHandle, ObjectWaitMode waitMode = ObjectWaitMode::Read);
void        kobject_wait_group_remove_file_trw(handle_id handle, int fileHandle, ObjectWaitMode waitMode = ObjectWaitMode::Read);
void        kobject_wait_group_clear_trw(handle_id handle);
void        kobject_wait_group_wait_trw(handle_id handle, uint32_t* mutexWord, void* readyFlagsBuffer = nullptr, size_t readyFlagsSize = 0);
void        kobject_wait_group_wait_timeout_ns_trw(
    handle_id handle,
    uint32_t* mutexWord,
    bigtime_t timeout,
    void* readyFlagsBuffer = nullptr,
    size_t readyFlagsSize = 0);
void        kobject_wait_group_wait_deadline_ns_trw(
    handle_id handle,
    uint32_t* mutexWord,
    bigtime_t deadline,
    void* readyFlagsBuffer = nullptr,
    size_t readyFlagsSize = 0);

} // namespace
