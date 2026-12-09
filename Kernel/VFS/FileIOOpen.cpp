// This file is part of PadOS.
//
// Copyright (c) 2026 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////

#include <fcntl.h>
#include <string.h>
#include <unistd.h>

#include <Kernel/KProcess.h>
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

static int knormalize_open_flags_trw(int openFlags)
{
    if ((openFlags & O_PATH) != 0) {
        openFlags &= O_PATH | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC | O_KERNEL;
    } else if ((openFlags & O_ACCMODE) == O_ACCMODE) {
        PERROR_THROW_CODE(PErrorCode::INVAL);
    }
    return openFlags;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

static void kvalidate_open_flags_for_inode_trw(const KInode& inode, int openFlags, bool newlyCreated)
{
    const bool  isDirectory             = inode.IsDirectory();
    const bool  pathOnly                = (openFlags & O_PATH) != 0;
    const bool  writeAccessRequested    = (openFlags & O_ACCMODE) != O_RDONLY;
    const bool  truncateRequested       = (openFlags & O_TRUNC) != 0;

    if (!pathOnly && (openFlags & O_NOFOLLOW) != 0 && S_ISLNK(inode.m_FileMode)) {
        PERROR_THROW_CODE(PErrorCode::LOOP);
    }
    if ((openFlags & O_DIRECTORY) != 0 && !isDirectory) {
        PERROR_THROW_CODE(PErrorCode::NOTDIR);
    }
    if (isDirectory && !pathOnly && (writeAccessRequested || truncateRequested)) {
        PERROR_THROW_CODE(PErrorCode::ISDIR);
    }
    if (!newlyCreated && S_ISREG(inode.m_FileMode) && truncateRequested && !writeAccessRequested) {
        PERROR_THROW_CODE(PErrorCode::PERM);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

static Ptr<KFileTableNode> kopen_inode_trw(Ptr<KInode> inode, int openFlags, const KFileAccessCredentials& credentials, bool newlyCreated)
{
    krequire_active_inode_trw(inode);
    kvalidate_open_flags_for_inode_trw(*inode, openFlags, newlyCreated);

    Ptr<KFileTableNode> file;
    if ((openFlags & O_PATH) != 0)
    {
        file = ptr_new<KFileTableNode>(openFlags);
    }
    else
    {
        const int   accessMode  = openFlags & O_ACCMODE;
        const int   access      = (accessMode == O_RDONLY) ? R_OK : (accessMode == O_WRONLY) ? W_OK : R_OK | W_OK;
        if ((access & W_OK) != 0 && S_ISREG(inode->m_FileMode) && inode->m_Volume->HasFlag(FSVolumeFlags::FS_IS_READONLY)) {
            PERROR_THROW_CODE(PErrorCode::ROFS);
        }
        // The creating open is authorized by the parent directory, independently of the new file's mode.
        if (!newlyCreated) {
            kcheck_inode_access_trw(inode, credentials, access);
        }
        if (inode->IsDirectory()) {
            file = inode->m_FileOps->OpenDirectory(inode->m_Volume, inode, openFlags);
        } else {
            file = inode->m_FileOps->OpenFile(inode->m_Volume, inode, openFlags & ~O_CREAT, newlyCreated);
        }
    }
    file->SetInode(inode);
    return file;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

static KFileCreateResult klocate_or_create_open_inode_trw(
    KLocateFlags locateFlags,
    Ptr<KInode> parent,
    const char* name,
    size_t nameLength,
    int openFlags,
    int permissions,
    const KFileAccessCredentials& credentials)
{
    try
    {
        return {klocate_inode_by_name_trw(locateFlags, parent, name, nameLength, &credentials), false};
    }
    PERROR_CATCH_RET(([locateFlags, &parent, name, nameLength, openFlags, permissions, &credentials](const std::exception&, PErrorCode error)
        {
            if (error != PErrorCode::NOENT || (openFlags & O_CREAT) == 0) {
                throw;
            }
            if ((openFlags & O_DIRECTORY) != 0) {
                PERROR_THROW_CODE(PErrorCode::NOTDIR);
            }
            if (parent->m_Volume->HasFlag(FSVolumeFlags::FS_IS_READONLY)) {
                PERROR_THROW_CODE(PErrorCode::ROFS);
            }
            kcheck_inode_access_trw(parent, credentials, W_OK | X_OK);
            KFileCreateResult result = parent->m_Filesystem->CreateFile(parent->m_Volume, parent, name, nameLength, openFlags, permissions);
            if (!result.Created && (openFlags & O_EXCL) == 0) {
                result.Inode = kresolve_inode_for_lookup_trw(locateFlags, parent, result.Inode, &credentials);
            }
            return result;
        }
    ));
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

int kopen_trw(int baseFolderFD, const char* path, int openFlags, int permissions)
{
    openFlags = knormalize_open_flags_trw(openFlags);

    const KFileAccessCredentials    credentials     = kget_current_process().GetFileAccessCredentials(true);
    const KLocateFlags              locateFlags     = (openFlags & O_KERNEL) ? KLocateFlag::KernelCtx : KLocateFlag::None;
    const bool                      exclusiveCreate = (openFlags & (O_CREAT | O_EXCL)) == (O_CREAT | O_EXCL);
    const int                       handle          = kallocate_filehandle_trw(locateFlags);

    PScopeFail handleGuard([handle]() { kfree_filehandle(handle); });

    Ptr<KInode> baseInode;
    if (path[0] != '/' && baseFolderFD != AT_FDCWD)
    {
        Ptr<KFileTableNode> baseFolderFile = kget_file_table_node_trw(baseFolderFD);
        if (!baseFolderFile->IsDirectory()) {
            PERROR_THROW_CODE(PErrorCode::NOTDIR);
        }
        baseInode = baseFolderFile->GetInode();
    }

    const size_t    pathLength  = strlen(path);
    const char*     name;
    size_t          nameLength;
    Ptr<KInode>     parent      = klocate_parent_inode_trw(locateFlags, baseInode, path, pathLength, &name, &nameLength, &credentials);

    KLocateFlags flags = locateFlags | KLocateFlag::CrossMount;
    if ((openFlags & O_NOFOLLOW) == 0 && !exclusiveCreate) {
        flags.SetFlag(KLocateFlag::FollowSymlinks);
    }
    const KFileCreateResult result = klocate_or_create_open_inode_trw(flags, parent, name, nameLength, openFlags, permissions, credentials);
    if (exclusiveCreate && !result.Created) {
        PERROR_THROW_CODE(PErrorCode::EXIST);
    }
    kset_filehandle(handle, kopen_inode_trw(result.Inode, openFlags, credentials, result.Created));
    return handle;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

int kopen_trw(const char* path, int openFlags, int permissions)
{
    return kopen_trw(AT_FDCWD, path, openFlags, permissions);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

int kreopen_file_trw(int oldHandle, int openFlags)
{
    Ptr<KFileTableNode> fileNode = kget_file_table_node_trw(oldHandle);
    return kopen_from_inode_trw(fileNode->GetInode(), openFlags);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

int kopen_from_inode_trw(Ptr<KInode> inode, int openFlags)
{
    openFlags = knormalize_open_flags_trw(openFlags);

    const KFileAccessCredentials    credentials = kget_current_process().GetFileAccessCredentials(true);
    const int                       handle      = kallocate_filehandle_trw((openFlags & O_KERNEL) ? KLocateFlag::KernelCtx : KLocateFlag::None);

    PScopeFail handleGuard([handle]() { kfree_filehandle(handle); });

    kset_filehandle(handle, kopen_inode_trw(inode, openFlags, credentials, false));
    return handle;
}

} // namespace kernel
