// This file is part of PadOS.
//
// Copyright (c) 2026 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////
// Created: 19.04.2026 22:00

#include <fcntl.h>
#include <sys/stat.h>

#include <Kernel/KLogging.h>
#include <Kernel/KProcess.h>
#include <Kernel/VFS/FileIO.h>
#include <Kernel/VFS/KFIFOInode.h>
#include <Kernel/VFS/KFSVolume.h>
#include <Kernel/VFS/KFileHandle.h>
#include <Kernel/VFS/KPipeFilesystem.h>
#include <System/ExceptionHandling.h>


namespace kernel
{

Ptr<KPipeVolume> KPipeFilesystem::s_Volume;


///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

KPipeVolume::KPipeVolume(fs_id volumeID, const PString& devicePath)
    : KFSVolume(volumeID, devicePath)
    , m_Mutex("pipevol", PEMutexRecursionMode_RaiseError)
{
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

KPipeFilesystem& KPipeFilesystem::Instance()
{
    static KPipeFilesystem instance;
    return instance;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

Ptr<KPipeVolume> KPipeFilesystem::GetVolume()
{
    return s_Volume;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

Ptr<KFSVolume> KPipeFilesystem::Mount(fs_id volumeID, const char* devicePath, uint32_t flags, const char* args, size_t argLength)
{
    kassert(s_Volume == nullptr);

    Ptr<KPipeFilesystem> self = ptr_tmp_cast(this);

    s_Volume = ptr_new<KPipeVolume>(volumeID, devicePath);

    // Create a minimal root directory inode to satisfy the VFS mount mechanism.
    s_Volume->m_RootNode = ptr_new<KInode>(self, s_Volume, this, S_IFDIR | 0555);
    s_Volume->m_RootNode->m_InodeID = 1;

    return s_Volume;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

Ptr<KInode> KPipeFilesystem::LoadInode(Ptr<KFSVolume> volume, ino_t inodeID)
{
    Ptr<KPipeVolume> pipeVolume = ptr_static_cast<KPipeVolume>(volume);
    KScopedLock lock(pipeVolume->m_Mutex);

    auto i = pipeVolume->m_PipeInodes.find(inodeID);
    if (i == pipeVolume->m_PipeInodes.end()) {
        PERROR_THROW_CODE(PErrorCode::NOENT);
    }
    return i->second;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

Ptr<KFileNode> KPipeFilesystem::OpenFile(Ptr<KFSVolume> volume, Ptr<KInode> inode, int openFlags, bool newlyCreated)
{
    if (!S_ISFIFO(inode->m_FileMode)) {
        return KFilesystemFileOps::OpenFile(volume, inode, openFlags, newlyCreated);
    }

    Ptr<KFIFOInode> pipeInode = ptr_static_cast<KFIFOInode>(inode);
    KScopedLock     lock(pipeInode->m_Mutex);

    Ptr<KFileNode> fileNode = ptr_new<KFileNode>(openFlags);
    if (fileNode->HasWriteAccess()) {
        pipeInode->m_WriterCount++;
    } else {
        pipeInode->m_ReaderCount++;
    }

    return fileNode;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void KPipeFilesystem::CloseFile(Ptr<KFSVolume> volume, KFileNode* file)
{
    if (!S_ISFIFO(file->GetInode()->m_FileMode)) {
        return;
    }

    Ptr<KPipeVolume>    pipeVolume  = ptr_static_cast<KPipeVolume>(volume);
    Ptr<KFIFOInode>     pipeInode   = ptr_static_cast<KFIFOInode>(file->GetInode());

    bool  shouldErase = false;
    ino_t inodeID     = 0;
    {
        KScopedLock lock(pipeInode->m_Mutex);

        if (file->HasWriteAccess())
        {
            pipeInode->m_WriterCount--;
            if (pipeInode->m_WriterCount == 0) {
                pipeInode->m_ReadCondition.WakeupAll();  // Wake EOF readers.
            }
        }
        else
        {
            pipeInode->m_ReaderCount--;
            if (pipeInode->m_ReaderCount == 0)
            {
                pipeInode->m_WriteCondition.WakeupAll();
                pipeInode->m_WriteReadyCondition.WakeupAll();
            }
        }

        if (pipeInode->m_ReaderCount == 0 && pipeInode->m_WriterCount == 0)
        {
            shouldErase = true;
            inodeID     = pipeInode->m_InodeID;
        }
    }  // Pipe mutex released before acquiring volume mutex (lock-order rule).

    if (shouldErase)
    {
        KScopedLock volLock(pipeVolume->m_Mutex);
        pipeVolume->m_PipeInodes.erase(inodeID);
        // Ptr<KFIFOInode> in map destroyed — ref count decremented.
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

size_t KPipeFilesystem::Read(Ptr<KFileNode> file, const iovec_t* segments, size_t segmentCount, off64_t /*position*/)
{
    Ptr<KFIFOInode> fifoInode = ptr_static_cast<KFIFOInode>(file->GetInode());
    return fifoInode->Read(*file, segments, segmentCount);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

size_t KPipeFilesystem::Write(Ptr<KFileNode> file, const iovec_t* segments, size_t segmentCount, off64_t /*position*/)
{
    Ptr<KFIFOInode> fifoInode = ptr_static_cast<KFIFOInode>(file->GetInode());
    return fifoInode->Write(*file, segments, segmentCount);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void KPipeFilesystem::ReadStat(Ptr<KFSVolume> volume, Ptr<KInode> inode, struct stat* statBuf)
{
    KFilesystemFileOps::ReadStat(volume, inode, statBuf);

    if (S_ISFIFO(inode->m_FileMode))
    {
        Ptr<KFIFOInode> pipeInode = ptr_static_cast<KFIFOInode>(inode);
        pipeInode->ReadStat(statBuf);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void kpipe_trw(int pipefd[2])
{
    Ptr<KPipeVolume> volume = KPipeFilesystem::GetVolume();
    if (volume == nullptr) {
        PERROR_THROW_CODE(PErrorCode::NOENT);
    }

    const KFileAccessCredentials credentials = kget_current_process().GetFileAccessCredentials(true);

    ino_t           inodeID;
    Ptr<KFIFOInode> pipeInode;
    {
        KScopedLock lock(volume->m_Mutex);
        inodeID   = volume->m_NextInodeID++;
        pipeInode = ptr_new<KFIFOInode>(ptr_tmp_cast(&KPipeFilesystem::Instance()), volume, &KPipeFilesystem::Instance(), S_IRUSR | S_IWUSR);
        pipeInode->m_InodeID = inodeID;
        pipeInode->m_UserID = credentials.UserID;
        pipeInode->m_GroupID = credentials.GroupID;
        volume->m_PipeInodes[inodeID] = pipeInode;
    }

    // On exception: remove from map so the inode can be freed.
    PScopeFail inodeGuard([&]()
        {
            KScopedLock lock(volume->m_Mutex);
            volume->m_PipeInodes.erase(inodeID);
        }
    );

    pipefd[0] = kopen_from_inode_trw(pipeInode, O_RDONLY);

    // If write-end open throws, close the read end.
    PScopeFail readGuard([&]() { kclose(pipefd[0]); });

    pipefd[1] = kopen_from_inode_trw(pipeInode, O_WRONLY);
}


} // namespace kernel
