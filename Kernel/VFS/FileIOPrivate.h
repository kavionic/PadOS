// This file is part of PadOS.
//
// Copyright (c) 2026 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////

#pragma once

#include <Kernel/VFS/KFSVolume.h>
#include <Kernel/VFS/KInode.h>
#include <System/ExceptionHandling.h>

namespace kernel
{

extern Ptr<KFSVolume> kg_RootVolume;

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

static inline void RequireActiveInode(const Ptr<KInode>& inode)
{
    if (inode == nullptr) {
        PERROR_THROW_CODE(PErrorCode::BADF);
    }
    if (!inode->IsActive()) {
        PERROR_THROW_CODE(PErrorCode(ENODEV));
    }
}

} // namespace kernel
