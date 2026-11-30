// This file is part of PadOS.
//
// Copyright (c) 2017-2018 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////
// Created: 18/06/19 23:44:30

#include <Kernel/VFS/KIOContext.h>
#include <Kernel/VFS/FileIO.h>
#include <Kernel/VFS/KFileHandle.h>
#include <Kernel/VFS/KNodeMonitor.h>
#include <Kernel/VFS/KInode.h>

namespace kernel
{

Ptr<KFileTableNode> KIOContext::s_PlaceholderFile;

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void KIOContext::SetCurrentDirectory(Ptr<KInode> inode) noexcept
{
    kassert(!m_Mutex.IsLocked());
    CRITICAL_SCOPE(m_Mutex);
    m_CurrentDirectory = inode;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

Ptr<KInode> KIOContext::GetCurrentDirectory() const noexcept
{
    kassert(!m_Mutex.IsLocked());
    CRITICAL_SCOPE(m_Mutex);
    return m_CurrentDirectory;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

int KIOContext::AllocFileHandle()
{
    kassert(!m_Mutex.IsLocked());
    CRITICAL_SCOPE(m_Mutex);
    return AllocFileHandle_pl();
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void KIOContext::FreeFileHandle(int handle) noexcept
{
    kassert(!m_Mutex.IsLocked());
    CRITICAL_SCOPE(m_Mutex);
    if (handle >= 0 && handle < int(m_FileTable.size())) {
        m_FileTable[handle] = nullptr;
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

Ptr<KFileTableNode> KIOContext::GetFileNode(int handle) const
{
    kassert(!m_Mutex.IsLocked());
    CRITICAL_SCOPE(m_Mutex);
    return GetFileNode_pl(handle);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void KIOContext::SetFileNode(int handle, Ptr<KFileTableNode> node)
{
    kassert(!m_Mutex.IsLocked());
    CRITICAL_SCOPE(m_Mutex);
    SetFileNode_pl(handle, node);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

int KIOContext::AllocFileHandle_pl()
{
    kassert(m_Mutex.IsLocked());

    auto i = std::find(m_FileTable.begin(), m_FileTable.end(), nullptr);
    if (i != m_FileTable.end())
    {
        int handle = i - m_FileTable.begin();
        m_FileTable[handle] = s_PlaceholderFile;
        return handle;
    }
    else
    {
        if (m_FileTable.size() >= OPEN_MAX) {
            PERROR_THROW_CODE(PErrorCode::MFILE);
        }
        int handle = m_FileTable.size();
        m_FileTable.push_back(s_PlaceholderFile);
        return handle;
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

Ptr<KFileTableNode> KIOContext::GetFileNode_pl(int handle) const
{
    kassert(m_Mutex.IsLocked());

    if (handle >= 0 && handle < int(m_FileTable.size()) && m_FileTable[handle] != nullptr && m_FileTable[handle]->GetInode() != nullptr) {
        return m_FileTable[handle];
    }
    PERROR_THROW_CODE(PErrorCode::BADF);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void KIOContext::SetFileNode_pl(int handle, Ptr<KFileTableNode> node)
{
    kassert(m_Mutex.IsLocked());

    if (handle >= 0 && handle < int(m_FileTable.size()))
    {
        m_FileTable[handle] = node;
    }
}

} // namespace
