// This file is part of PadOS.
//
// Copyright (c) 2026 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////

#include <algorithm>
#include <limits>

#include <fcntl.h>
#include <signal.h>
#include <string.h>

#include <Kernel/KLogging.h>
#include <Kernel/KPosixSignals.h>
#include <Kernel/Scheduler.h>
#include <Kernel/VFS/KFIFOInode.h>
#include <Kernel/VFS/KFSVolume.h>
#include <Kernel/VFS/KFileHandle.h>
#include <Kernel/VFS/KFilesystem.h>
#include <System/ExceptionHandling.h>

namespace kernel
{

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

KFIFOInode::KFIFOInode(Ptr<KFilesystem> filesystem, Ptr<KFSVolume> volume, KFilesystemFileOps* fileOps, int permission)
    : KInode(filesystem, volume, fileOps, S_IFIFO | (permission & ~S_IFMT))
    , m_Mutex("pipebuf", PEMutexRecursionMode_RaiseError)
    , m_ReadCondition("piperead")
    , m_WriteCondition("pipewrite")
    , m_WriteReadyCondition("pipewrite_ready")
{
    SetDontCache(true);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

bool KFIFOInode::AddListener(KThreadWaitNode* waitNode, ObjectWaitMode mode)
{
    kassert(!m_Mutex.IsLocked());
    CRITICAL_SCOPE(m_Mutex);

    switch (mode)
    {
        case ObjectWaitMode::Read:
            if (m_BytesAvailable == 0 && m_WriterCount != 0) {
                return m_ReadCondition.AddListener(waitNode, ObjectWaitMode::Read);
            } else {
                return false;
            }
        case ObjectWaitMode::Write:
            // Require enough space for any atomic write before reporting write readiness.
            if (m_ReaderCount != 0 && PIPE_BUF_SIZE - m_BytesAvailable < PIPE_BUF) {
                return m_WriteReadyCondition.AddListener(waitNode, ObjectWaitMode::Read);
            } else {
                return false;
            }
        case ObjectWaitMode::ReadWrite:
            // Buffered data permits a read; an empty buffer cannot block a write.
            return false;
        default:
            return false;
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

size_t KFIFOInode::Read(const KFileNode& file, const iovec* segments, size_t segmentCount)
{
    size_t length = 0;
    for (size_t i = 0; i < segmentCount; ++i)
    {
        if (segments[i].iov_len > std::numeric_limits<size_t>::max() - length) {
            PERROR_THROW_CODE(PErrorCode::OVERFLOW);
        }
        length += segments[i].iov_len;
    }
    if (length == 0) {
        return 0;
    }

    KScopedLock lock(m_Mutex);

    while (m_BytesAvailable == 0)
    {
        if (m_WriterCount == 0) {
            return 0;  // EOF
        }
        if (file.GetOpenFlags() & O_NONBLOCK) {
            PERROR_THROW_CODE(PErrorCode::WOULDBLOCK);
        }
        const PErrorCode result = m_ReadCondition.WaitCancelable(m_Mutex);
        if (result == PErrorCode::INTR) {
            PERROR_THROW_CODE(PErrorCode::INTR);
        }
    }

    size_t          bytesRead       = 0;
    size_t          segmentIndex    = 0;
    size_t          segmentOffset   = 0;
    const size_t    toRead          = std::min(length, m_BytesAvailable);

    // Return the available data without waiting again at segment boundaries.
    while (bytesRead < toRead)
    {
        while (segmentOffset == segments[segmentIndex].iov_len)
        {
            ++segmentIndex;
            segmentOffset = 0;
        }
        const iovec&    segment     = segments[segmentIndex];
        const size_t    contiguous  = std::min({toRead - bytesRead, segment.iov_len - segmentOffset, PIPE_BUF_SIZE - m_ReadPos});
        memcpy(static_cast<uint8_t*>(segment.iov_base) + segmentOffset, m_Buffer + m_ReadPos, contiguous);
        m_ReadPos = (m_ReadPos + contiguous) & (PIPE_BUF_SIZE - 1);
        bytesRead += contiguous;
        segmentOffset += contiguous;
    }
    m_BytesAvailable -= bytesRead;

    // Blocked writes can need less space than write-readiness listeners require.
    m_WriteCondition.WakeupAll();
    if (PIPE_BUF_SIZE - m_BytesAvailable >= PIPE_BUF) {
        m_WriteReadyCondition.WakeupAll();
    }
    return bytesRead;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

size_t KFIFOInode::Write(const KFileNode& file, const iovec* segments, size_t segmentCount)
{
    size_t length = 0;
    for (size_t i = 0; i < segmentCount; ++i)
    {
        if (segments[i].iov_len > std::numeric_limits<size_t>::max() - length) {
            PERROR_THROW_CODE(PErrorCode::OVERFLOW);
        }
        length += segments[i].iov_len;
    }
    if (length == 0) {
        return 0;
    }

    KScopedLock lock(m_Mutex);

    // Atomicity applies to the combined length of all segments.
    const bool  atomic          = (length <= PIPE_BUF_SIZE);
    size_t      written         = 0;
    size_t      segmentIndex    = 0;
    size_t      segmentOffset   = 0;

    while (written < length)
    {
        const size_t needed = (atomic && written == 0) ? length : 1;

        // Wait until enough free space is available.
        for (;;)
        {
            if (m_ReaderCount == 0)
            {
#ifdef PADOS_MODULE_POSIX_SIGNALS
                if ((file.GetOpenFlags() & O_NOSIGPIPE) == 0) {
                    ksend_signal_to_thread(kget_current_thread(), SIGPIPE);
                }
#endif
                if (written != 0) {
                    return written;
                }
                PERROR_THROW_CODE(PErrorCode::PIPE);
            }
            const size_t freeSpace = PIPE_BUF_SIZE - m_BytesAvailable;
            if (freeSpace >= needed) {
                break;
            }
            if (file.GetOpenFlags() & O_NONBLOCK)
            {
                if (written != 0) {
                    return written;
                }
                PERROR_THROW_CODE(PErrorCode::WOULDBLOCK);
            }
            const PErrorCode result = m_WriteCondition.WaitCancelable(m_Mutex);
            if (result == PErrorCode::INTR) {
                PERROR_THROW_CODE(PErrorCode::INTR);
            }
        }

        const size_t    currentFree = PIPE_BUF_SIZE - m_BytesAvailable;
        const size_t    toCopy      = std::min(length - written, currentFree);

        // Fill the available chunk across segment boundaries before waking readers.
        size_t copied = 0;
        while (copied < toCopy)
        {
            while (segmentOffset == segments[segmentIndex].iov_len)
            {
                ++segmentIndex;
                segmentOffset = 0;
            }
            const iovec&    segment     = segments[segmentIndex];
            const size_t    contiguous  = std::min({toCopy - copied, segment.iov_len - segmentOffset, PIPE_BUF_SIZE - m_WritePos});
            memcpy(m_Buffer + m_WritePos, static_cast<const uint8_t*>(segment.iov_base) + segmentOffset, contiguous);
            m_WritePos = (m_WritePos + contiguous) & (PIPE_BUF_SIZE - 1);
            copied += contiguous;
            segmentOffset += contiguous;
        }
        m_BytesAvailable += toCopy;
        written += toCopy;

        m_ReadCondition.WakeupAll();

        if (atomic) {
            break;  // Atomic write done in one pass.
        }
    }
    return written;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void KFIFOInode::ReadStat(struct stat* statBuf)
{
    KScopedLock lock(m_Mutex);
    statBuf->st_size = static_cast<off_t>(m_BytesAvailable);
}

} // namespace kernel
