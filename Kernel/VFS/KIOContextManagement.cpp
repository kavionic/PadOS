// This file is part of PadOS.
//
// Copyright (c) 2017-2026 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////

#include <limits.h>

#include <Kernel/VFS/FileIO.h>
#include <Kernel/VFS/KFileHandle.h>
#include <Kernel/VFS/KIOContext.h>
#include <Kernel/VFS/KInode.h>
#include <System/ExceptionHandling.h>

namespace kernel
{

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

KIOContext::KIOContext() : m_Mutex("iocontext", PEMutexRecursionMode_RaiseError)
{
    if (s_PlaceholderFile == nullptr) {
        s_PlaceholderFile = ptr_new<KFileTableNode>(0);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

KIOContext::~KIOContext()
{
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void KIOContext::Clone(const KIOContext& source)
{
    kassert(!source.m_Mutex.IsLocked());
    CRITICAL_SCOPE(source.m_Mutex);

    m_CurrentDirectory  = source.m_CurrentDirectory;
    m_FileTable         = source.m_FileTable;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void KIOContext::Reset()
{
    kassert(!m_Mutex.IsLocked());
    CRITICAL_SCOPE(m_Mutex);
    m_CurrentDirectory = nullptr;
    m_FileTable.clear();
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

int KIOContext::DupeFileHandle(const KIOContext& ioContextOld, int oldHandle, int newHandle)
{
    if (oldHandle < 0 || oldHandle >= OPEN_MAX || newHandle >= OPEN_MAX) {
        PERROR_THROW_CODE(PErrorCode::MFILE);
    }
    if (oldHandle == newHandle && &ioContextOld == this) {
        return oldHandle;
    }

    Ptr<KFileTableNode> file;
    {
        KScopedLock lock(ioContextOld.m_Mutex);
        file = ioContextOld.GetFileNode_pl(oldHandle);
    }
    kassert(!m_Mutex.IsLocked());
    KScopedLock lock(m_Mutex);

    for (;;)
    {
        if (newHandle < 0)
        {
            newHandle = AllocFileHandle_pl();
        }
        else
        {
            if (newHandle < int(m_FileTable.size() && m_FileTable[newHandle] != nullptr))
            {
                m_Mutex.Unlock();
                kclose(newHandle);
                m_Mutex.Lock();
                continue;
            }
            if (newHandle >= int(m_FileTable.size())) {
                m_FileTable.resize(newHandle + 1);
            }
        }
        SetFileNode_pl(newHandle, file);
        return newHandle;
    }
}

} // namespace
