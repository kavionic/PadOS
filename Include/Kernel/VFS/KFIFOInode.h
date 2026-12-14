// This file is part of PadOS.
//
// Copyright (c) 2026 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////

#pragma once

#include <sys/syslimits.h>
#include <sys/uio.h>

#include <Kernel/KConditionVariable.h>
#include <Kernel/KMutex.h>
#include <Kernel/VFS/KInode.h>

namespace kernel
{

class KFileNode;

class KFIFOInode : public KInode
{
public:
    KFIFOInode(Ptr<KFilesystem> filesystem, Ptr<KFSVolume> volume, KFilesystemFileOps* fileOps, int permission);

    virtual bool    AddListener(KThreadWaitNode* waitNode, ObjectWaitMode mode) override;
    size_t          Read(const KFileNode& file, const iovec* segments, size_t segmentCount);
    size_t          Write(const KFileNode& file, const iovec* segments, size_t segmentCount);
    void            ReadStat(struct stat* statBuf);

    static constexpr size_t PIPE_BUF_SIZE = PIPE_BUF; // Must be a power of two.
    static_assert(PIPE_BUF_SIZE > 0 && (PIPE_BUF_SIZE & (PIPE_BUF_SIZE - 1)) == 0, "PIPE_BUF must be a power of two");

    KMutex              m_Mutex;
    KConditionVariable  m_ReadCondition;
    KConditionVariable  m_WriteCondition;
    KConditionVariable  m_WriteReadyCondition;

    uint8_t m_Buffer[PIPE_BUF_SIZE];
    size_t  m_ReadPos           = 0;
    size_t  m_WritePos          = 0;
    size_t  m_BytesAvailable    = 0;

    // Counts include open file descriptions waiting for a peer.
    int m_ReaderCount   = 0;
    int m_WriterCount   = 0;
};

} // namespace kernel
