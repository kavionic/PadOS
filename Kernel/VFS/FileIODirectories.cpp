// This file is part of PadOS.
//
// Copyright (c) 2018-2026 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////

#include <fcntl.h>
#include <string.h>

#include <Kernel/VFS/FileIO.h>
#include <Kernel/VFS/KFSVolume.h>
#include <Kernel/VFS/KFileHandle.h>
#include <Kernel/VFS/KFilesystem.h>
#include <Kernel/VFS/KIOContext.h>
#include <Kernel/VFS/KInode.h>
#include <Storage/DirectoryEntry.h>
#include <System/ExceptionHandling.h>

#include "FileIOPrivate.h"

namespace kernel
{

///////////////////////////////////////////////////////////////////////////////
/// Prepends a new name in front of a path.
///
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

static int PrependNameToPath(char* buffer, size_t currentPathLength, const char* name, size_t nameLength)
{
    if (currentPathLength > 0) {
        memmove(buffer + nameLength + 1, buffer, currentPathLength);
    }
    buffer[0] = '/';
    memcpy(buffer + 1, name, nameLength);
    return currentPathLength + nameLength + 1;
}

///////////////////////////////////////////////////////////////////////////////
/// Some operations need to remove trailing slashes for POSIX.1 conformance.
/// For rename we also need to change the behavior depending on whether we
/// had a trailing slash or not.. (we cannot rename normal files with
/// trailing slashes, only directories)
///
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

static bool RemoveTrailingSlashes(PString* name)
{
    bool slashesRemoved = false;
    while (name->size() > 1 && (*name)[name->size() - 1] == '/')
    {
        name->resize(name->size() - 1);
        slashesRemoved = true;
    }
    return slashesRemoved;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

size_t kread_directory_trw(int handle, void* buffer, size_t bufferSize)
{
    Ptr<KDirectoryNode> dir = kget_directory_node_trw(handle);
    return dir->ReadDirectory(buffer, bufferSize);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void krewind_directory_trw(int handle)
{
    Ptr<KDirectoryNode> dir = kget_directory_node_trw(handle);
    dir->RewindDirectory();
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void kcreate_directory_trw(KLocateFlags locateFlags, const char* name, int permission)
{
    return kcreate_directory_trw(locateFlags, AT_FDCWD, name, permission);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void kcreate_directory_trw(KLocateFlags locateFlags, int baseFolderFD, const char* path, int permission)
{
    int         pathLength = strlen(path);
    const char* name;
    size_t      nameLength;

    Ptr<KInode> baseInode;
    if (baseFolderFD != AT_FDCWD)
    {
        Ptr<KFileTableNode> baseFolderFile = kget_file_table_node_trw(baseFolderFD);
        if (!baseFolderFile->IsDirectory()) {
            PERROR_THROW_CODE(PErrorCode::NOTDIR);
        }
        baseInode = baseFolderFile->GetInode();
    }

    Ptr<KInode> parent = klocate_parent_inode_trw(locateFlags, baseInode, path, pathLength, &name, &nameLength);
    parent->m_Filesystem->CreateDirectory(parent->m_Volume, parent, name, nameLength, permission);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void kmake_fifo_trw(KLocateFlags locateFlags, int baseFolderFD, const char* path, int permission)
{
    const size_t pathLength = strlen(path);
    if (pathLength == 0) {
        PERROR_THROW_CODE(PErrorCode::NOENT);
    }

    Ptr<KInode> baseInode;
    if (path[0] != '/' && baseFolderFD != AT_FDCWD)
    {
        Ptr<KFileTableNode> baseFolderFile = kget_file_table_node_trw(baseFolderFD);
        if (!baseFolderFile->IsDirectory()) {
            PERROR_THROW_CODE(PErrorCode::NOTDIR);
        }
        baseInode = baseFolderFile->GetInode();
    }

    const char* name;
    size_t      nameLength;
    Ptr<KInode> parent = klocate_parent_inode_trw(locateFlags, baseInode, path, pathLength, &name, &nameLength);
    if (nameLength == 0 || PString::is_dot_or_dot_dot(name, nameLength)) {
        PERROR_THROW_CODE(PErrorCode::EXIST);
    }
    parent->m_Filesystem->MakeFIFO(parent->m_Volume, parent, name, nameLength, permission);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void krename_trw(KLocateFlags locateFlags, const char* inOldPath, const char* inNewPath)
{
    if (inOldPath == nullptr || inNewPath == nullptr) {
        PERROR_THROW_CODE(PErrorCode::INVAL);
    }
    PString oldPath(inOldPath);
    PString newPath(inNewPath);

    bool mustBeDir = RemoveTrailingSlashes(&oldPath);
    mustBeDir = RemoveTrailingSlashes(&newPath) || mustBeDir;

    const char* oldName;
    size_t      oldNameLength;
    Ptr<KInode> oldParent = klocate_parent_inode_trw(locateFlags, nullptr, oldPath.c_str(), oldPath.size(), &oldName, &oldNameLength);

    const char* newName;
    size_t      newNameLength;
    Ptr<KInode> newParent = klocate_parent_inode_trw(locateFlags, nullptr, newPath.c_str(), newPath.size(), &newName, &newNameLength);

    if (oldParent->m_Volume->m_VolumeID != newParent->m_Volume->m_VolumeID) {
        PERROR_THROW_CODE(PErrorCode::XDEV);
    }
    oldParent->m_Filesystem->Rename(oldParent->m_Volume, oldParent, oldName, oldNameLength, newParent, newName, newNameLength, mustBeDir);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void kunlink_trw(KLocateFlags locateFlags, const char* path)
{
    kunlink_trw(locateFlags, AT_FDCWD, path);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void kunlink_trw(KLocateFlags locateFlags, int baseFolderFD, const char* inPath)
{
    if (inPath == nullptr) {
        PERROR_THROW_CODE(PErrorCode::INVAL);
    }
    PString path(inPath);

    Ptr<KInode> baseInode;
    if (baseFolderFD != AT_FDCWD)
    {
        Ptr<KFileTableNode> baseFolderFile = kget_file_table_node_trw(baseFolderFD);
        if (!baseFolderFile->IsDirectory()) {
            PERROR_THROW_CODE(PErrorCode::NOTDIR);
        }
        baseInode = baseFolderFile->GetInode();
    }

    const char* name;
    size_t      nameLength;

    Ptr<KInode> parent = klocate_parent_inode_trw(locateFlags, baseInode, path.c_str(), path.size(), &name, &nameLength);
    parent->m_Filesystem->Unlink(parent->m_Volume, parent, name, nameLength);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void kremove_directory_trw(KLocateFlags locateFlags, const char* path)
{
    kremove_directory_trw(locateFlags, AT_FDCWD, path);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void kremove_directory_trw(KLocateFlags locateFlags, int baseFolderFD, const char* inPath)
{
    if (inPath == nullptr) {
        PERROR_THROW_CODE(PErrorCode::INVAL);
    }
    PString path(inPath);

    const char* name;
    size_t      nameLength;

    Ptr<KInode> baseInode;
    if (baseFolderFD != AT_FDCWD)
    {
        Ptr<KFileTableNode> baseFolderFile = kget_file_table_node_trw(baseFolderFD);
        if (!baseFolderFile->IsDirectory()) {
            PERROR_THROW_CODE(PErrorCode::NOTDIR);
        }
        baseInode = baseFolderFile->GetInode();
    }

    Ptr<KInode> parent = klocate_parent_inode_trw(locateFlags, baseInode, path.c_str(), path.size(), &name, &nameLength);
    parent->m_Filesystem->RemoveDirectory(parent->m_Volume, parent, name, nameLength);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void kget_directory_path_trw(int handle, char* buffer, size_t bufferSize)
{
    Ptr<KFileTableNode> dirNode = kget_file_table_node_trw(handle);
    if (!dirNode->IsDirectory()) {
        PERROR_THROW_CODE(PErrorCode::NOTDIR);
    }
    Ptr<KInode> inode = dirNode->GetInode();
    krequire_active_inode_trw(inode);
    kget_directory_name_trw(inode, buffer, bufferSize);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void kget_directory_name_trw(Ptr<KInode> inode, char* path, size_t bufferSize)
{
    krequire_active_inode_trw(inode);

    int         pathLength = 0;

    if (inode == kg_RootVolume->m_RootNode)
    {
        if (bufferSize < 2) {
            PERROR_THROW_CODE(PErrorCode::NAMETOOLONG);
        }
        path[0] = '/';
        path[1] = '\0';
        return;
    }

    PDirEntryBuffer directoryEntryBuffer;
    for (;;)
    {
        int         directoryHandle;

        Ptr<KInode> parent = klocate_inode_by_name_trw(KLocateFlag::CrossMount, inode, "..", 2);
        directoryHandle = kopen_from_inode_trw(parent, O_RDONLY);
        PScopeExit handleGuard([directoryHandle]() { kclose(directoryHandle); });

        bool isMountPoint = (inode->m_Volume != parent->m_Volume);
        bool foundInParent = false;
        for (;;)
        {
            const ssize_t readResult = kread_directory(
                directoryHandle,
                directoryEntryBuffer.GetBuffer(),
                directoryEntryBuffer.GetSize());
            if (readResult <= 0) {
                break;
            }

            for (PDirEntryIterator iterator(directoryEntryBuffer.GetBuffer(), size_t(readResult)); iterator; ++iterator)
            {
                const dirent_t& dirEntry = *iterator;
                if (PString::is_dot_or_dot_dot(dirEntry.d_name, dirEntry.d_namlen)) {
                    continue;
                }
                if (isMountPoint)
                {
                    Ptr<KInode> entryInode = klocate_inode_by_name_trw(KLocateFlag::None, parent, dirEntry.d_name, dirEntry.d_namlen);
                    if (entryInode->m_MountRoot == inode)
                    {
                        if (pathLength + dirEntry.d_namlen + 1 > bufferSize) {
                            PERROR_THROW_CODE(PErrorCode::NAMETOOLONG);
                        }
                        pathLength = PrependNameToPath(path, pathLength, dirEntry.d_name, dirEntry.d_namlen);
                        foundInParent = true;
                        break;
                    }
                }
                else if (dirEntry.d_ino == inode->m_InodeID)
                {
                    if (pathLength + dirEntry.d_namlen + 1 > bufferSize) {
                        PERROR_THROW_CODE(PErrorCode::NAMETOOLONG);
                    }
                    pathLength = PrependNameToPath(path, pathLength, dirEntry.d_name, dirEntry.d_namlen);
                    foundInParent = true;
                    break;
                }
            }
            if (foundInParent) {
                break;
            }
        }
        if (!foundInParent) {
            PERROR_THROW_CODE(PErrorCode::NOENT);
        }
        inode = parent;
        if (inode == kg_RootVolume->m_RootNode)
        {
            if (pathLength >= bufferSize) {
                PERROR_THROW_CODE(PErrorCode::NAMETOOLONG);
            }
            path[pathLength] = '\0';
            return;
        }
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

ssize_t kread_directory(int handle, void* buffer, size_t bufferSize) noexcept
{
    try
    {
        return kread_directory_trw(handle, buffer, bufferSize);
    }
    PERROR_CATCH_SET_ERRNO(-1);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PErrorCode krewind_directory(int handle) noexcept
{
    try
    {
        krewind_directory_trw(handle);
        return PErrorCode::Success;
    }
    PERROR_CATCH_RET_CODE;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

int kcreate_directory(KLocateFlags locateFlags, const char* name, int permission) noexcept
{
    try
    {
        kcreate_directory_trw(locateFlags, name, permission);
        return 0;
    }
    PERROR_CATCH_SET_ERRNO(-1);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

int kcreate_directory(KLocateFlags locateFlags, int baseFolderFD, const char* name, int permission) noexcept
{
    try
    {
        kcreate_directory_trw(locateFlags, baseFolderFD, name, permission);
        return 0;
    }
    PERROR_CATCH_SET_ERRNO(-1);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

int krename(KLocateFlags locateFlags, const char* inOldPath, const char* inNewPath) noexcept
{
    try
    {
        krename_trw(locateFlags, inOldPath, inNewPath);
        return 0;
    }
    PERROR_CATCH_SET_ERRNO(-1);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

int kunlink(KLocateFlags locateFlags, const char* path) noexcept
{
    try
    {
        kunlink_trw(locateFlags, path);
        return 0;
    }
    PERROR_CATCH_SET_ERRNO(-1);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

int kunlink(KLocateFlags locateFlags, int baseFolderFD, const char* inPath) noexcept
{
    try
    {
        kunlink_trw(locateFlags, baseFolderFD, inPath);
        return 0;
    }
    PERROR_CATCH_SET_ERRNO(-1);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

int kremove_directory(KLocateFlags locateFlags, const char* inPath) noexcept
{
    try
    {
        kremove_directory_trw(locateFlags, inPath);
        return 0;
    }
    PERROR_CATCH_SET_ERRNO(-1);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

int kremove_directory(KLocateFlags locateFlags, int baseFolderFD, const char* inPath) noexcept
{
    try
    {
        kremove_directory_trw(locateFlags, baseFolderFD, inPath);
        return 0;
    }
    PERROR_CATCH_SET_ERRNO(-1);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void kfchdir_trw(KLocateFlags locateFlags, int handle)
{
    KIOContext& ioContext = kget_io_context(locateFlags);

    const Ptr<KFileTableNode> dirNode = kget_file_table_node_trw(handle);
    if (!dirNode->IsDirectory()) {
        PERROR_THROW_CODE(PErrorCode::NOTDIR);
    }
    const Ptr<KInode> inode = dirNode->GetInode();

    struct stat stats;
    kread_stat_trw(inode, &stats);

    if (!S_ISDIR(stats.st_mode)) {
        PERROR_THROW_CODE(PErrorCode::NOTDIR);
    }

    ioContext.SetCurrentDirectory(inode);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void kchdir_trw(KLocateFlags locateFlags, const char* path)
{
    int openFlags = O_PATH | O_DIRECTORY;
    if (locateFlags.Has(KLocateFlag::KernelCtx)) openFlags |= O_KERNEL;

    int fd = kopen_trw(path, openFlags);

    PScopeExit cleanup([fd]() { kclose(fd); });

    kfchdir_trw(locateFlags, fd);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void kgetcwd_trw(KLocateFlags locateFlags, char* pathBuffer, size_t bufferSize)
{
    const KIOContext& ioContext = kget_io_context(locateFlags);

    const Ptr<KInode> inode = ioContext.GetCurrentDirectory();

    if (inode == nullptr) {
        PERROR_THROW_CODE(PErrorCode::NOENT);
    }

    kget_directory_name_trw(inode, pathBuffer, bufferSize);
}

} // namespace kernel
