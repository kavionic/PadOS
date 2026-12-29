// This file is part of PadOS.
//
// Copyright (c) 2026 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////

#pragma once

#include <stdint.h>

namespace kernel
{

class KMutex;

// A wait may release either a kernel mutex or the caller's mutex word.
// An empty binding leaves the wait queue independent of any external lock.
class KWaitMutex
{
public:
    KWaitMutex() = default;
    KWaitMutex(KMutex& mutex) : m_KernelMutex(&mutex) {}
    explicit KWaitMutex(uint32_t* word) : m_UserWord(word) {}

    void    Unlock() const;
    void    Lock() const;

private:
    KMutex*     m_KernelMutex   = nullptr;
    uint32_t*   m_UserWord      = nullptr;
};

} // namespace kernel
