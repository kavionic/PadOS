// This file is part of PadOS.
//
// Copyright (c) 2018-2026 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////

#include <cstdint>

#include <sys/stat.h>

#include <Kernel/VFS/FileIO.h>
#include <Kernel/VFS/KFSVolume.h>
#include <Kernel/VFS/KFileHandle.h>
#include <Kernel/VFS/KFilesystem.h>
#include <Kernel/VFS/KInode.h>
#include <System/ExceptionHandling.h>

#include "FileIOPrivate.h"

namespace kernel
{

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void kread_stat_trw(Ptr<KInode> inode, struct stat* outStats)
{
    krequire_active_inode_trw(inode);
    inode->m_FileOps->ReadStat(inode->m_Volume, inode, outStats);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void kread_stat_trw(int handle, struct stat* outStats)
{
    Ptr<KFileTableNode> node = kget_file_table_node_trw(handle);
    Ptr<KInode> inode = node->GetInode();
    kread_stat_trw(inode, outStats);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void kwrite_stat_trw(int handle, const struct stat& value, uint32_t mask)
{
    Ptr<KFileTableNode> node = kget_file_table_node_trw(handle);
    Ptr<KInode> inode = node->GetInode();
    krequire_active_inode_trw(inode);
    inode->m_FileOps->WriteStat(inode->m_Volume, inode, &value, mask);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PErrorCode kread_stat(int handle, struct stat* outStats) noexcept
{
    try
    {
        kread_stat_trw(handle, outStats);
        return PErrorCode::Success;
    }
    PERROR_CATCH_RET_CODE;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PErrorCode kwrite_stat(int handle, const struct stat& value, uint32_t mask) noexcept
{
    try
    {
        kwrite_stat_trw(handle, value, mask);
        return PErrorCode::Success;
    }
    PERROR_CATCH_RET_CODE;
}

} // namespace kernel
