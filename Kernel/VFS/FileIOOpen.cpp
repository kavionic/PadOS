// This file is part of PadOS.
//
// Copyright (c) 2026 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////

#include <fcntl.h>
#include <string.h>

#include <Kernel/VFS/FileIO.h>
#include <Kernel/VFS/KFSVolume.h>
#include <Kernel/VFS/KFileHandle.h>
#include <Kernel/VFS/KFilesystem.h>
#include <Kernel/VFS/KInode.h>
#include <System/ExceptionHandling.h>

#include "FileIOPrivate.h"

namespace kernel
{

static void ValidateOpenFlagsForInode(const KInode& inode, int openFlags)
{
    const bool isDirectory = inode.IsDirectory();
    const bool pathOnly = (openFlags & O_PATH) != 0;
    const bool writeAccessRequested = (openFlags & O_ACCMODE) != O_RDONLY;
    const bool truncateRequested = (openFlags & O_TRUNC) != 0;

    if (!pathOnly && (openFlags & O_NOFOLLOW) != 0 && S_ISLNK(inode.m_FileMode)) {
        PERROR_THROW_CODE(PErrorCode::LOOP);
    }
    if ((openFlags & O_DIRECTORY) != 0 && !isDirectory) {
        PERROR_THROW_CODE(PErrorCode::NOTDIR);
    }
    if (isDirectory && !pathOnly && (writeAccessRequested || truncateRequested)) {
        PERROR_THROW_CODE(PErrorCode::ISDIR);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

int kopen_trw(int baseFolderFD, const char* path, int openFlags, int permissions)
{
    const KLocateFlags locateFlags = (openFlags & O_KERNEL) ? KLocateFlag::KernelCtx : KLocateFlag::None;
    const bool isExclusiveCreate = (openFlags & (O_CREAT | O_EXCL)) == (O_CREAT | O_EXCL);
    int handle = kallocate_filehandle_trw(locateFlags);

    PScopeFail handleGuard([handle]() { kfree_filehandle(handle); });

    Ptr<KInode> baseInode;
    if (baseFolderFD != AT_FDCWD)
    {
        Ptr<KFileTableNode> baseFolderFile = kget_file_table_node_trw(baseFolderFD);
        if (!baseFolderFile->IsDirectory()) {
            PERROR_THROW_CODE(PErrorCode::NOTDIR);
        }
        baseInode = baseFolderFile->GetInode();
    }

    size_t      pathLength = strlen(path);
    const char* name;
    size_t      nameLength;
    Ptr<KInode> parent = klocate_parent_inode_trw(locateFlags, baseInode, path, pathLength, &name, &nameLength);
        
    Ptr<KInode> inode;
    try
    {
        KLocateFlags flags(locateFlags | KLocateFlag::CrossMount);
        if ((openFlags & O_NOFOLLOW) == 0 && !isExclusiveCreate) {
            flags.SetFlag(KLocateFlag::FollowSymlinks);
        }
        inode = klocate_inode_by_name_trw(flags, parent, name, nameLength);
    }
    PERROR_CATCH_RET(([handle, &parent, name, nameLength, openFlags, permissions](const std::exception& exc, PErrorCode error)
        {
            if (error == PErrorCode::NOENT && (openFlags & O_CREAT))
            {
                if ((openFlags & O_DIRECTORY) != 0) {
                    PERROR_THROW_CODE(PErrorCode::NOTDIR);
                }
                const Ptr<KFileTableNode> file = parent->m_Filesystem->CreateFile(parent->m_Volume, parent, name, nameLength, openFlags, permissions);
                kset_filehandle(handle, file);
                return handle;
            }
            else
            {
                throw;
            }
        }
    ));

    if (isExclusiveCreate) {
        PERROR_THROW_CODE(PErrorCode::EXIST);
    }
    RequireActiveInode(inode);
    ValidateOpenFlagsForInode(*inode, openFlags);

    Ptr<KFileTableNode> file;
    if (openFlags & O_PATH)
    {
        file = ptr_new<KFileTableNode>(openFlags);
    }
    else
    {
        if (inode->IsDirectory()) {
            file = inode->m_FileOps->OpenDirectory(inode->m_Volume, inode, openFlags);
        } else {
            file = inode->m_FileOps->OpenFile(inode->m_Volume, inode, (openFlags & ~O_CREAT));
        }
    }
    file->SetInode(inode);
    kset_filehandle(handle, file);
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
    int handle = kallocate_filehandle_trw((openFlags & O_KERNEL) ? KLocateFlag::KernelCtx : KLocateFlag::None);

    PScopeFail handleGuard([handle]() { kfree_filehandle(handle); });

    RequireActiveInode(inode);
    ValidateOpenFlagsForInode(*inode, openFlags);

    Ptr<KFileTableNode> file;
    if (openFlags & O_PATH)
    {
        file = ptr_new<KFileTableNode>(openFlags);
    }
    else
    {
        if (inode->IsDirectory()) {
            file = inode->m_FileOps->OpenDirectory(inode->m_Volume, inode, openFlags);
        } else {
            file = inode->m_FileOps->OpenFile(inode->m_Volume, inode, (openFlags & ~O_CREAT));
        }
    }
    file->SetInode(inode);

    kset_filehandle(handle, file);
    return handle;
}

} // namespace kernel
