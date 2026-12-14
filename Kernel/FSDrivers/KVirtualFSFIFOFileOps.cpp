// This file is part of PadOS.
//
// Copyright (c) 2026 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////

#include <errno.h>
#include <fcntl.h>

#include <Kernel/FSDrivers/KVirtualFSFIFOFileOps.h>
#include <Kernel/KLogging.h>
#include <Kernel/VFS/KFIFOInode.h>
#include <Kernel/VFS/KFSVolume.h>
#include <Kernel/VFS/KFileHandle.h>
#include <System/ExceptionHandling.h>

namespace kernel
{

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

Ptr<KFileNode> KVirtualFSFIFOFileOps::OpenFile(Ptr<KFSVolume> volume, Ptr<KInode> inode, int openFlags, bool newlyCreated)
{
    Ptr<KFIFOInode> fifoInode   = ptr_static_cast<KFIFOInode>(inode);
    Ptr<KFileNode>  fileNode    = ptr_new<KFileNode>(openFlags);
    KScopedLock     lock(fifoInode->m_Mutex);

    const bool  nonBlocking = (openFlags & O_NONBLOCK) != 0;
    const bool  readAccess  = fileNode->HasReadAccess();
    const bool  writeAccess = fileNode->HasWriteAccess();

    if (nonBlocking && writeAccess && !readAccess && fifoInode->m_ReaderCount == 0) {
        PERROR_THROW_CODE(PErrorCode(ENXIO));
    }

    if (readAccess) {
        fifoInode->m_ReaderCount++;
    }
    if (writeAccess) {
        fifoInode->m_WriterCount++;
    }
    PScopeFail openGuard([&fifoInode, &fileNode]() { CloseFile_pl(*fifoInode, *fileNode); });

    if (readAccess) {
        fifoInode->m_WriteCondition.WakeupAll();
    }
    if (writeAccess) {
        fifoInode->m_ReadCondition.WakeupAll();
    }

    // A successful condition wait records a peer's arrival even if it closes before
    // this thread reacquires the mutex. KConditionVariable suppresses unrelated wakeups.
    if (!nonBlocking)
    {
        if (readAccess && fifoInode->m_WriterCount == 0) {
            PERROR_ERRORCODE_THROW_ON_FAIL(fifoInode->m_ReadCondition.WaitCancelable(fifoInode->m_Mutex));
        } else if (writeAccess && fifoInode->m_ReaderCount == 0) {
            PERROR_ERRORCODE_THROW_ON_FAIL(fifoInode->m_WriteCondition.WaitCancelable(fifoInode->m_Mutex));
        }
    }
    return fileNode;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void KVirtualFSFIFOFileOps::CloseFile(Ptr<KFSVolume> volume, KFileNode* file)
{
    Ptr<KFIFOInode> fifoInode = ptr_static_cast<KFIFOInode>(file->GetInode());
    KScopedLock     lock(fifoInode->m_Mutex);
    CloseFile_pl(*fifoInode, *file);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

size_t KVirtualFSFIFOFileOps::Read(Ptr<KFileNode> file, const iovec_t* segments, size_t segmentCount, off64_t /*position*/)
{
    Ptr<KFIFOInode> fifoInode = ptr_static_cast<KFIFOInode>(file->GetInode());
    return fifoInode->Read(*file, segments, segmentCount);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

size_t KVirtualFSFIFOFileOps::Write(Ptr<KFileNode> file, const iovec_t* segments, size_t segmentCount, off64_t /*position*/)
{
    Ptr<KFIFOInode> fifoInode = ptr_static_cast<KFIFOInode>(file->GetInode());
    return fifoInode->Write(*file, segments, segmentCount);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void KVirtualFSFIFOFileOps::ReadStat(Ptr<KFSVolume> volume, Ptr<KInode> inode, struct stat* statBuf)
{
    KFilesystemFileOps::ReadStat(volume, inode, statBuf);
    Ptr<KFIFOInode> fifoInode = ptr_static_cast<KFIFOInode>(inode);
    fifoInode->ReadStat(statBuf);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void KVirtualFSFIFOFileOps::CloseFile_pl(KFIFOInode& inode, const KFileNode& file)
{
    kassert(inode.m_Mutex.IsLocked());

    if (file.HasReadAccess())
    {
        inode.m_ReaderCount--;
        if (inode.m_ReaderCount == 0)
        {
            inode.m_WriteCondition.WakeupAll();
            inode.m_WriteReadyCondition.WakeupAll();
        }
    }
    if (file.HasWriteAccess())
    {
        inode.m_WriterCount--;
        if (inode.m_WriterCount == 0) {
            inode.m_ReadCondition.WakeupAll();
        }
    }
    if (inode.m_ReaderCount == 0 && inode.m_WriterCount == 0)
    {
        inode.m_ReadPos = 0;
        inode.m_WritePos = 0;
        inode.m_BytesAvailable = 0;
    }
}

} // namespace kernel
