// This file is part of PadOS.
//
// Copyright (c) 2018-2026 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////

#include <fcntl.h>
#include <string.h>
#include <sys/stat.h>

#include <Kernel/VFS/FileIO.h>
#include <Kernel/VFS/KFSVolume.h>
#include <Kernel/VFS/KFileHandle.h>
#include <Kernel/VFS/KFilesystem.h>
#include <Kernel/VFS/KInode.h>
#include <System/ExceptionHandling.h>

namespace kernel
{

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ksymlink_trw(KLocateFlags locateFlags, const char* target, const char* linkPath)
{
    ksymlink_trw(locateFlags, target, AT_FDCWD, linkPath);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ksymlink_trw(KLocateFlags locateFlags, const char* target, int baseFolderFD, const char* linkPath)
{
    Ptr<KInode> baseInode;
    if (baseFolderFD != AT_FDCWD)
    {
        Ptr<KFileTableNode> baseFolderFile = kget_file_table_node_trw(baseFolderFD);
        if (!baseFolderFile->IsDirectory()) {
            PERROR_THROW_CODE(PErrorCode::NOTDIR);
        }
        baseInode = baseFolderFile->GetInode();
    }

    int         pathLength = strlen(linkPath);
    const char* name;
    size_t      nameLength;

    Ptr<KInode> parent = klocate_parent_inode_trw(locateFlags, baseInode, linkPath, pathLength, &name, &nameLength);
    parent->m_Filesystem->CreateSymlink(parent->m_Volume, parent, name, nameLength, target);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

size_t kreadlink_trw(KLocateFlags locateFlags, int baseFolderFD, const char* path, char* buffer, size_t bufferSize)
{
    const size_t pathLength = strlen(path);
    Ptr<KInode>  baseInode;

    if (baseFolderFD != AT_FDCWD)
    {
        const Ptr<KFileTableNode> baseFolderFile = kget_file_table_node_trw(baseFolderFD);
        if (pathLength != 0 && !baseFolderFile->IsDirectory()) {
            PERROR_THROW_CODE(PErrorCode::NOTDIR);
        }
        baseInode = baseFolderFile->GetInode();
    }
    Ptr<KInode>  inode = klocate_inode_by_path_trw(locateFlags, baseInode, path, pathLength);
    if (!S_ISLNK(inode->m_FileMode)) {
        PERROR_THROW_CODE(PErrorCode::INVAL);
    }
    return inode->m_FileOps->ReadLink(inode->m_Volume, inode, buffer, bufferSize);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PErrorCode ksymlink(KLocateFlags locateFlags, const char* target, const char* linkPath) noexcept
{
    try
    {
        ksymlink_trw(locateFlags, target, linkPath);
        return PErrorCode::Success;
    }
    PERROR_CATCH_RET_CODE;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PErrorCode ksymlink(KLocateFlags locateFlags, const char* target, int baseFolderFD, const char* linkPath) noexcept
{
    try
    {
        ksymlink_trw(locateFlags, target, baseFolderFD, linkPath);
        return PErrorCode::Success;
    }
    PERROR_CATCH_RET_CODE;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PErrorCode kreadLink(KLocateFlags locateFlags, int dirfd, const char* path, char* buffer, size_t bufferSize, size_t* outResultLength) noexcept
{
    try
    {
        *outResultLength = kreadlink_trw(locateFlags, dirfd, path, buffer, bufferSize);
        return PErrorCode::Success;
    }
    PERROR_CATCH_RET_CODE;

}

} // namespace kernel
