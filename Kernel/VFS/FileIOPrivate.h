// This file is part of PadOS.
//
// Copyright (c) 2026 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////

#pragma once

#include <unistd.h>

#include <Kernel/KProcess.h>
#include <Kernel/VFS/FileIO.h>
#include <Kernel/VFS/KFSVolume.h>
#include <Kernel/VFS/KInode.h>
#include <System/ExceptionHandling.h>

namespace kernel
{

extern Ptr<KFSVolume> kg_RootVolume;

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

static inline void krequire_active_inode_trw(const Ptr<KInode>& inode)
{
    if (inode == nullptr) {
        PERROR_THROW_CODE(PErrorCode::BADF);
    }
    if (!inode->IsActive()) {
        PERROR_THROW_CODE(PErrorCode(ENODEV));
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

static inline void kcheck_inode_access_trw(const Ptr<KInode>& inode, const KFileAccessCredentials& credentials, int mode)
{
    krequire_active_inode_trw(inode);
    if (mode != F_OK && !credentials.HasAccess(inode->m_FileMode, inode->m_UserID, inode->m_GroupID, mode)) {
        PERROR_THROW_CODE(PErrorCode::ACCES);
    }
}

Ptr<KInode> kresolve_inode_for_lookup_trw(KLocateFlags locateFlags, Ptr<KInode> parent, Ptr<KInode> inode, const KFileAccessCredentials* accessCredentials);

} // namespace kernel
