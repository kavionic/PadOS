// This file is part of PadOS.
//
// Copyright (c) 2026 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////

#pragma once

#include <Kernel/VFS/KFilesystem.h>

namespace kernel
{

class KFIFOInode;

class KVirtualFSFIFOFileOps : public KFilesystemFileOps
{
public:
    virtual Ptr<KFileNode>  OpenFile(Ptr<KFSVolume> volume, Ptr<KInode> inode, int openFlags, bool newlyCreated) override;
    virtual void            CloseFile(Ptr<KFSVolume> volume, KFileNode* file) override;
    virtual size_t          Read(Ptr<KFileNode> file, const iovec_t* segments, size_t segmentCount, off64_t position) override;
    virtual size_t          Write(Ptr<KFileNode> file, const iovec_t* segments, size_t segmentCount, off64_t position) override;
    virtual void            ReadStat(Ptr<KFSVolume> volume, Ptr<KInode> inode, struct stat* statBuf) override;

private:
    static void CloseFile_pl(KFIFOInode& inode, const KFileNode& file);
};

} // namespace kernel
