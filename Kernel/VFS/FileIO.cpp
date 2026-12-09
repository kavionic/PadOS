// This file is part of PadOS.
//
// Copyright (c) 2018-2025 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////
// Created: 08.05.2018 20:01:27


#include <fcntl.h>
#include <unistd.h>

#include <sys/uio.h>

#include <Kernel/KProcess.h>
#include <Kernel/VFS/FileIO.h>
#include <Kernel/VFS/KFSVolume.h>
#include <Kernel/VFS/KFileHandle.h>
#include <Kernel/VFS/KFilesystem.h>
#include <Kernel/VFS/KIOContext.h>
#include <Kernel/VFS/KInode.h>
#include <Kernel/VFS/KRootFilesystem.h>
#include <System/ExceptionHandling.h>

#include "FileIOPrivate.h"


namespace kernel
{

static Ptr<KRootFilesystem>                 kg_RootFilesystem;
Ptr<KFSVolume>                              kg_RootVolume;

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ksetup_rootfs_trw()
{
    kg_RootFilesystem = ptr_new<KRootFilesystem>();
    kg_RootVolume = kg_RootFilesystem->Mount(VOLID_ROOT, "", 0, nullptr, 0);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

KIOContext& kget_io_context(KLocateFlags locateFlags)
{
    return (locateFlags.Has(KLocateFlag::KernelCtx)) ? gk_KernelProcess->GetIOContext() : kget_current_process().GetIOContext();
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

Ptr<KFileTableNode> kget_file_table_node_trw(int handle)
{
    const KIOContext& ioContext = kget_io_context((handle & FD_KERNEL_FLAG) ? KLocateFlag::KernelCtx : KLocateFlag::None);
    return ioContext.GetFileNode(handle & FD_INDEX_MASK);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

Ptr<KFileNode> kget_file_node_trw(int handle)
{
    Ptr<KFileTableNode> node = kget_file_table_node_trw(handle);
    if (node->IsPathObject()) {
        PERROR_THROW_CODE(PErrorCode::BADF);
    } else if (node->IsDirectory()) {
        PERROR_THROW_CODE(PErrorCode::ISDIR);
    }
    return ptr_static_cast<KFileNode>(node);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

Ptr<KFileNode> kget_file_node_trw(int handle, Ptr<KInode>& outInode)
{
    Ptr<KFileNode> file = kget_file_node_trw(handle);
    Ptr<KInode> inode = file->GetInode();
    krequire_active_inode_trw(inode);
    outInode = inode;
    return file;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

static Ptr<KFileNode> kget_readable_file_node_trw(int handle, Ptr<KInode>& outInode)
{
    Ptr<KFileNode> file = kget_file_node_trw(handle, outInode);
    if (!file->HasReadAccess()) {
        PERROR_THROW_CODE(PErrorCode::BADF);
    }
    return file;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

static Ptr<KFileNode> kget_writable_file_node_trw(int handle, Ptr<KInode>& outInode)
{
    Ptr<KFileNode> file = kget_file_node_trw(handle, outInode);
    if (!file->HasWriteAccess()) {
        PERROR_THROW_CODE(PErrorCode::BADF);
    }
    return file;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

Ptr<KDirectoryNode> kget_directory_node_trw(int handle)
{
    Ptr<KFileTableNode> node = kget_file_table_node_trw(handle);
    if (node->IsPathObject()) {
        PERROR_THROW_CODE(PErrorCode::BADF);
    } else if (!node->IsDirectory()) {
        PERROR_THROW_CODE(PErrorCode::NOTDIR);
    }
    return ptr_static_cast<KDirectoryNode>(node);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

int kdupe_trw(int oldHandle, int newHandle)
{
    const bool isOldKernel = oldHandle != -1 && (oldHandle & FD_KERNEL_FLAG);
    const bool isNewKernel = newHandle != -1 && (newHandle & FD_KERNEL_FLAG);

    KIOContext& ioContextOld = kget_io_context(isOldKernel ? KLocateFlag::KernelCtx : KLocateFlag::None);
    KIOContext& ioContextNew = kget_io_context(isNewKernel ? KLocateFlag::KernelCtx : KLocateFlag::None);

    if (isOldKernel) oldHandle &= FD_INDEX_MASK;
    if (isNewKernel) newHandle &= FD_INDEX_MASK;

    newHandle = ioContextNew.DupeFileHandle(ioContextOld, oldHandle, newHandle);

    if (newHandle != -1 && isNewKernel) {
        newHandle |= FD_KERNEL_FLAG;
    }
    return newHandle;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PErrorCode kclose(int handle) noexcept
{
    try
    {
        Ptr<KFileTableNode> file = kget_file_table_node_trw(handle);
        kfree_filehandle(handle);
        return PErrorCode::Success;
    }
    PERROR_CATCH_RET_CODE;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

int kget_file_flags_trw(int handle)
{
    Ptr<KFileTableNode> file = kget_file_table_node_trw(handle);
    return file->GetOpenFlags();
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

size_t kread_trw(int handle, void* buffer, size_t length)
{
    iovec_t segment;
    segment.iov_base = buffer;
    segment.iov_len = length;
    return kreadv_trw(handle, &segment, 1);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

size_t kpread_trw(int handle, void* buffer, size_t length, off_t position)
{
    iovec_t segment;
    segment.iov_base = buffer;
    segment.iov_len = length;
    return kpreadv_trw(handle, &segment, 1, position);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

size_t kreadv_trw(int handle, const iovec_t* segments, size_t segmentCount)
{
    Ptr<KInode> inode;
    Ptr<KFileNode> file = kget_readable_file_node_trw(handle, inode);
    const size_t bytesRead = inode->m_FileOps->Read(file, segments, segmentCount, file->m_Position);
    file->m_Position += bytesRead;
    return bytesRead;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

size_t kpreadv_trw(int handle, const iovec_t* segments, size_t segmentCount, off_t position)
{
    Ptr<KInode> inode;
    Ptr<KFileNode> file = kget_readable_file_node_trw(handle, inode);
    return inode->m_FileOps->Read(file, segments, segmentCount, position);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PErrorCode kread(int handle, void* buffer, size_t length)
{
    size_t bytesRead = 0;
    const PErrorCode result = kread(handle, buffer, length, bytesRead);
    if (result != PErrorCode::Success) return result;
    return (bytesRead == length) ? PErrorCode::Success : PErrorCode::IO;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PErrorCode kpread(int handle, void* buffer, size_t length, off_t position)
{
    size_t bytesRead = 0;
    const PErrorCode result = kpread(handle, buffer, length, position, bytesRead);
    if (result != PErrorCode::Success) return result;
    return (bytesRead == length) ? PErrorCode::Success : PErrorCode::IO;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PErrorCode kread(int handle, void* buffer, size_t length, size_t& outLength)
{
    try
    {
        outLength = kread_trw(handle, buffer, length);
        return PErrorCode::Success;
    }
    PERROR_CATCH_RET_CODE;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PErrorCode kpread(int handle, void* buffer, size_t length, off_t position, size_t& outLength)
{
    try
    {
        outLength = kpread_trw(handle, buffer, length, position);
        return PErrorCode::Success;
    }
    PERROR_CATCH_RET_CODE;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

size_t kwrite_trw(int handle, const void* buffer, size_t length)
{
    iovec_t segment;
    segment.iov_base = const_cast<void*>(buffer);
    segment.iov_len = length;
    return kwritev_trw(handle, &segment, 1);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

size_t kpwrite_trw(int handle, const void* buffer, size_t length, off_t position)
{
    iovec_t segment;
    segment.iov_base = const_cast<void*>(buffer);
    segment.iov_len = length;
    return kpwritev_trw(handle, &segment, 1, position);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

size_t kwritev_trw(int handle, const iovec_t* segments, size_t segmentCount)
{
    Ptr<KInode> inode;
    Ptr<KFileNode> file = kget_writable_file_node_trw(handle, inode);
    ssize_t bytesWritten = inode->m_FileOps->Write(file, segments, segmentCount, file->m_Position);
    file->m_Position += bytesWritten;
    return bytesWritten;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

size_t kpwritev_trw(int handle, const iovec_t* segments, size_t segmentCount, off_t position)
{
    Ptr<KInode> inode;
    Ptr<KFileNode> file = kget_writable_file_node_trw(handle, inode);
    return inode->m_FileOps->Write(file, segments, segmentCount, position);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PErrorCode kwrite(int handle, const void* buffer, size_t length)
{
    size_t bytesWritten = 0;
    const PErrorCode result = kwrite(handle, buffer, length, bytesWritten);
    if (result != PErrorCode::Success) return result;
    return (bytesWritten == length) ? PErrorCode::Success : PErrorCode::IO;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PErrorCode kpwrite(int handle, const void* buffer, size_t length, off_t position)
{
    size_t bytesWritten = 0;
    const PErrorCode result = kpwrite(handle, buffer, length, position, bytesWritten);
    if (result != PErrorCode::Success) return result;
    return (bytesWritten == length) ? PErrorCode::Success : PErrorCode::IO;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PErrorCode kwrite(int handle, const void* buffer, size_t length, size_t& outLength)
{
    try
    {
        outLength = kwrite_trw(handle, buffer, length);
        return PErrorCode::Success;
    }
    PERROR_CATCH_RET_CODE;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PErrorCode kpwrite(int handle, const void* buffer, size_t length, off_t position, size_t& outLength)
{
    try
    {
        outLength = kpwrite_trw(handle, buffer, length, position);
        return PErrorCode::Success;
    }
    PERROR_CATCH_RET_CODE;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

off_t klseek_trw(int handle, off_t offset, int mode)
{
    Ptr<KInode> inode;
    Ptr<KFileNode> file = kget_file_node_trw(handle, inode);
    if (S_ISFIFO(inode->m_FileMode)) {
        PERROR_THROW_CODE(PErrorCode::SPIPE);
    }
    switch (mode)
    {
        case SEEK_SET:
            if (offset < 0) {
                PERROR_THROW_CODE(PErrorCode::INVAL);
            }
            file->m_Position = offset;
            return file->m_Position;
        case SEEK_CUR:
            if (file->m_Position + offset < 0) {
                PERROR_THROW_CODE(PErrorCode::INVAL);
            }
            file->m_Position += offset;
            return file->m_Position;
        case SEEK_END:
        {
            struct stat fileStats;
            inode->m_FileOps->ReadStat(inode->m_Volume, inode, &fileStats);
            off_t size = fileStats.st_size;
            if (size + offset < 0) {
                PERROR_THROW_CODE(PErrorCode::INVAL);
            }
            file->m_Position = size + offset;
            return file->m_Position;
        }
        default:
            PERROR_THROW_CODE(PErrorCode::INVAL);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void kfsync_trw(int handle)
{
    Ptr<KInode> inode;
    Ptr<KFileNode> file = kget_file_node_trw(handle, inode);
    inode->m_FileOps->Sync(file);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void kdevice_control_trw(int handle, int request, const void* inData, size_t inDataLength, void* outData, size_t outDataLength)
{
    Ptr<KInode> inode;
    Ptr<KFileNode> file = kget_file_node_trw(handle, inode);
    inode->m_FileOps->DeviceControl(file, request, inData, inDataLength, outData, outDataLength);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

off_t klseek(int handle, off_t offset, int mode) noexcept
{
    try
    {
        return klseek_trw(handle, offset, mode);
    }
    PERROR_CATCH_SET_ERRNO(-1);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

int kfsync(int handle) noexcept
{
    try
    {
        kfsync_trw(handle);
        return 0;
    }
    PERROR_CATCH_SET_ERRNO(-1);

}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PErrorCode kdevice_control(int handle, int request, const void* inData, size_t inDataLength, void* outData, size_t outDataLength) noexcept
{
    try
    {
        kdevice_control_trw(handle, request, inData, inDataLength, outData, outDataLength);
        return PErrorCode::Success;
    }
    PERROR_CATCH_RET_CODE;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

Ptr<KRootFilesystem> kget_rootfs_trw()
{
    Ptr<KRootFilesystem> filesystem = kget_rootfs();
    if (filesystem == nullptr) {
        PERROR_THROW_CODE(PErrorCode::NOSYS);
    }
    return filesystem;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

Ptr<KRootFilesystem> kget_rootfs() noexcept
{
    return kg_RootFilesystem;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

int kallocate_filehandle_trw(KLocateFlags locateFlags)
{
    KIOContext& ioContext = kget_io_context(locateFlags);

    int handle = ioContext.AllocFileHandle();

    if (locateFlags.Has(KLocateFlag::KernelCtx)) {
        handle |= FD_KERNEL_FLAG;
    }

    return handle;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void kfree_filehandle(int handle) noexcept
{
    KIOContext& ioContext = kget_io_context((handle & FD_KERNEL_FLAG) ? KLocateFlag::KernelCtx : KLocateFlag::None);
    ioContext.FreeFileHandle(handle & FD_INDEX_MASK);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void kset_filehandle(int handle, Ptr<KFileTableNode> file) noexcept
{
    KIOContext& ioContext = kget_io_context((handle & FD_KERNEL_FLAG) ? KLocateFlag::KernelCtx : KLocateFlag::None);

    ioContext.SetFileNode(handle & FD_INDEX_MASK, file);
}

} // namespace kernel
