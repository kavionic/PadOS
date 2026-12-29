// This file is part of PadOS.
//
// Copyright (c) 2026 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////

#include <sys/pados_mutex.h>

#include <Kernel/KMutex.h>
#include <Kernel/KThread.h>
#include <Kernel/KWaitMutex.h>

namespace kernel
{

void KWaitMutex::Unlock() const
{
    if (m_KernelMutex != nullptr) {
        m_KernelMutex->Unlock();
    } else if (m_UserWord != nullptr) {
        user_mutex_unlock_word(m_UserWord);
    }
}

void KWaitMutex::Lock() const
{
    if (m_KernelMutex != nullptr) {
        m_KernelMutex->Lock();
    } else if (m_UserWord != nullptr) {
        user_mutex_lock_word(m_UserWord, kget_thread_id());
    }
}

} // namespace kernel
