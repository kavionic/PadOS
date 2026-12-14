// This file is part of PadOS.
//
// Copyright (c) 2026 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////
// Created: 19.04.2026 22:00

#pragma once

#include <map>

#include <Kernel/KMutex.h>
#include <Kernel/VFS/KFIFOInode.h>
#include <Kernel/VFS/KFSVolume.h>
#include <Kernel/VFS/KFileHandle.h>
#include <Kernel/VFS/KFilesystem.h>

namespace kernel
{


class KPipeVolume : public KFSVolume
{
public:
    KPipeVolume(fs_id volumeID, const PString& devicePath);

    KMutex                              m_Mutex;        // "pipevol"
    std::map<ino_t, Ptr<KFIFOInode>>    m_PipeInodes;   // keeps anonymous pipes alive until all FDs closed
    ino_t                               m_NextInodeID = 1;
};


class KPipeFilesystem : public KFilesystem, public KFilesystemFileOps
{
public:
    static KPipeFilesystem& Instance();
    static Ptr<KPipeVolume> GetVolume();

    // KFilesystem:
    virtual Ptr<KFSVolume>  Mount(fs_id volumeID, const char* devicePath, uint32_t flags, const char* args, size_t argLength) override;
    virtual Ptr<KInode>     LoadInode(Ptr<KFSVolume> volume, ino_t inodeID) override;

    // KFilesystemFileOps:
    virtual Ptr<KFileNode>  OpenFile(Ptr<KFSVolume> volume, Ptr<KInode> inode, int openFlags, bool newlyCreated) override;
    virtual void            CloseFile(Ptr<KFSVolume> volume, KFileNode* file) override;
    virtual size_t          Read(Ptr<KFileNode> file, const iovec_t* segments, size_t segmentCount, off64_t position) override;
    virtual size_t          Write(Ptr<KFileNode> file, const iovec_t* segments, size_t segmentCount, off64_t position) override;
    virtual void            ReadStat(Ptr<KFSVolume> volume, Ptr<KInode> inode, struct stat* statBuf) override;

private:
    static Ptr<KPipeVolume> s_Volume;
};

void kpipe_trw(int pipefd[2]);

} // namespace kernel
