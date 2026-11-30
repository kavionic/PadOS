// This file is part of PadOS.
//
// Copyright (c) 2026 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////

#include <vector>

#include <fcntl.h>
#include <string.h>
#include <unistd.h>

#include <Kernel/KProcess.h>
#include <Kernel/KThreadCB.h>
#include <Kernel/Scheduler.h>
#include <Kernel/VFS/FileIO.h>
#include <Kernel/VFS/KFSVolume.h>
#include <Kernel/VFS/KFileHandle.h>
#include <Kernel/VFS/KFilesystem.h>
#include <Kernel/VFS/KIOContext.h>
#include <Kernel/VFS/KInode.h>
#include <System/ExceptionHandling.h>
#include <Utils/String.h>

#include "FileIOPrivate.h"

namespace kernel
{

// Maximum recursion depth if a filesystem driver trigger nested symlink resolving.
static constexpr int MAX_SYMLINK_RECURSIONS = 5;

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

static void CheckInodeAccess(Ptr<KInode> inode, const KFileAccessCredentials& credentials, int mode)
{
    RequireActiveInode(inode);
    if (mode != F_OK)
    {
        if ((mode & W_OK) != 0 && inode->m_Volume->HasFlag(FSVolumeFlags::FS_IS_READONLY)) {
            PERROR_THROW_CODE(PErrorCode::ROFS);
        }
        struct stat fileStats;
        kread_stat_trw(inode, &fileStats);
        if (!credentials.HasAccess(fileStats, mode)) {
            PERROR_THROW_CODE(PErrorCode::ACCES);
        }
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void kfaccessat_trw(int baseFolderFD, const char* path, int mode, int flags)
{
    if ((mode & ~(R_OK | W_OK | X_OK)) != 0 || (flags & ~(AT_EACCESS | AT_SYMLINK_NOFOLLOW)) != 0) {
        PERROR_THROW_CODE(PErrorCode::INVAL);
    }
    const size_t pathLength = strlen(path);
    if (pathLength == 0) {
        PERROR_THROW_CODE(PErrorCode::NOENT);
    }
    if (pathLength >= PATH_MAX) {
        PERROR_THROW_CODE(PErrorCode::NAMETOOLONG);
    }

    Ptr<KInode> baseInode;
    if (path[0] != '/' && baseFolderFD != AT_FDCWD)
    {
        if (baseFolderFD < 0) {
            PERROR_THROW_CODE(PErrorCode::BADF);
        }
        const Ptr<KFileTableNode> baseDirectory = kget_file_table_node_trw(baseFolderFD);
        if (!baseDirectory->IsDirectory()) {
            PERROR_THROW_CODE(PErrorCode::NOTDIR);
        }
        baseInode = baseDirectory->GetInode();
    }

    const KFileAccessCredentials credentials = kget_current_process().GetFileAccessCredentials((flags & AT_EACCESS) != 0);
    KLocateFlags locateFlags = KLocateFlag::CrossMount;
    if ((flags & AT_SYMLINK_NOFOLLOW) == 0) {
        locateFlags.SetFlag(KLocateFlag::FollowSymlinks);
    }
    const Ptr<KInode> inode = klocate_inode_by_path_trw(locateFlags, baseInode, path, int(pathLength), &credentials);
    CheckInodeAccess(inode, credentials, mode);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

static Ptr<KInode> kfollow_sym_link_trw(
    KLocateFlags locateFlags,
    Ptr<KInode> parent,
    Ptr<KInode> inode,
    const KFileAccessCredentials* accessCredentials)
{
    RequireActiveInode(parent);
    RequireActiveInode(inode);

    if (gk_CurrentThread->m_SymlinkDepth >= MAX_SYMLINK_RECURSIONS) {
        PERROR_THROW_CODE(PErrorCode::LOOP);
    }

    struct stat statBuf;

    inode->m_FileOps->ReadStat(inode->m_Volume, inode, &statBuf);

    gk_CurrentThread->m_SymlinkDepth++;
    PScopeExit scopeExit([]() { gk_CurrentThread->m_SymlinkDepth--; });

    int nestCount = 0;
    while (S_ISLNK(statBuf.st_mode))
    {
        if (nestCount++ >= SYMLOOP_MAX) {
            PERROR_THROW_CODE(PErrorCode::LOOP);
        }
        if (statBuf.st_size > SYMLINK_MAX) {
            PERROR_THROW_CODE(PErrorCode::NAMETOOLONG);
        }
        if (accessCredentials != nullptr && statBuf.st_size == 0) {
            PERROR_THROW_CODE(PErrorCode::NOENT);
        }
        std::vector<char> linkBuffer;
        linkBuffer.resize(size_t(statBuf.st_size));
        if (inode->m_FileOps->ReadLink(inode->m_Volume, inode, linkBuffer.data(), linkBuffer.size()) != linkBuffer.size()) {
            PERROR_THROW_CODE(PErrorCode::IO);
        }

        const char* name;
        size_t nameLen;
        parent = klocate_parent_inode_trw(
            locateFlags,
            parent,
            linkBuffer.data(),
            linkBuffer.size(),
            &name,
            &nameLen,
            accessCredentials);

        if (nameLen != 0 && !PString::is_dot(name, nameLen))
        {
            inode = klocate_inode_by_name_trw(locateFlags | KLocateFlag::CrossMount, parent, name, nameLen, accessCredentials);
        }
        else
        {
            if (accessCredentials != nullptr && nameLen != 0) {
                CheckInodeAccess(parent, *accessCredentials, X_OK);
            }
            inode = parent;
        }
        inode->m_FileOps->ReadStat(inode->m_Volume, inode, &statBuf);
    }
    return inode;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

Ptr<KInode> klocate_inode_by_name_trw(
    KLocateFlags locateFlags,
    Ptr<KInode> parent,
    const char* name,
    int nameLength,
    const KFileAccessCredentials* accessCredentials)
{
    RequireActiveInode(parent);

    if (nameLength == 0) {
        return parent;
    }
    if (accessCredentials != nullptr) {
        CheckInodeAccess(parent, *accessCredentials, X_OK);
    }
    if (PString::is_dot_dot(name, nameLength) && parent == parent->m_Volume->m_RootNode)
    {
        if (parent != kg_RootVolume->m_RootNode)
        {
            parent = parent->m_Volume->m_MountPoint;
            RequireActiveInode(parent);
        }
        else
        {
            return parent;
        }
    }
    Ptr<KInode> inode = parent->m_Filesystem->LocateInode(parent->m_Volume, parent, name, nameLength);
    RequireActiveInode(inode);
    if (locateFlags.Has(KLocateFlag::CrossMount) && inode->m_MountRoot != nullptr) {
        inode = inode->m_MountRoot;
    } else if (locateFlags.Has(KLocateFlag::FollowSymlinks)) {
        inode = kfollow_sym_link_trw(locateFlags, parent, inode, accessCredentials);
    }
    RequireActiveInode(inode);
    return inode;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

Ptr<KInode> klocate_inode_by_path_trw(
    KLocateFlags locateFlags,
    Ptr<KInode> parent,
    const char* path,
    int pathLength,
    const KFileAccessCredentials* accessCredentials)
{
    const char* name;
    size_t      nameLength;
    parent = klocate_parent_inode_trw(locateFlags, parent, path, pathLength, &name, &nameLength, accessCredentials);
    return klocate_inode_by_name_trw(KLocateFlag::CrossMount | locateFlags, parent, name, nameLength, accessCredentials);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

Ptr<KInode> klocate_parent_inode_trw(
    KLocateFlags locateFlags,
    Ptr<KInode> parent,
    const char* path,
    int pathLength,
    const char** outName,
    size_t* outNameLength,
    const KFileAccessCredentials* accessCredentials)
{
    const KIOContext& ioContext = kget_io_context(locateFlags);
    Ptr<KInode> current = parent;

    int i = 0;
    if (pathLength != 0 && path[0] == '/')
    {
        current = kg_RootVolume->m_RootNode;
        ++i;
    }
    else if (current == nullptr)
    {
        current = ioContext.GetCurrentDirectory();
    }
    if (current == nullptr) {
        PERROR_THROW_CODE(PErrorCode::NOENT);
    }
    RequireActiveInode(current);
    if (pathLength != 0 && !current->IsDirectory()) {
        PERROR_THROW_CODE(PErrorCode::NOTDIR);
    }
    int nameStart = i;
    bool resolvedDirectory = false;

    for (;; ++i)
    {
        if (i == pathLength)
        {
            if (accessCredentials != nullptr && resolvedDirectory && nameStart == pathLength) {
                CheckInodeAccess(current, *accessCredentials, X_OK);
            }
            *outName = path + nameStart;
            *outNameLength = pathLength - nameStart;
            return current;
        }
        if (path[i] == '/')
        {
            if (i == nameStart)
            {
                nameStart = i + 1;
                continue;
            }
            current = klocate_inode_by_name_trw(
                { KLocateFlag::CrossMount, KLocateFlag::FollowSymlinks },
                current,
                path + nameStart,
                i - nameStart,
                accessCredentials);
            if (!current->IsDirectory()) {
                PERROR_THROW_CODE(PErrorCode::NOTDIR);
            }
            nameStart = i + 1;
            resolvedDirectory = true;
        }
    }
    PERROR_THROW_CODE(PErrorCode::NOENT);
}

} // namespace kernel
