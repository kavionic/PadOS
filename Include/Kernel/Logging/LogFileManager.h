// This file is part of PadOS.
//
// Copyright (c) 2026 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////

#pragma once

#include <atomic>

#include <Kernel/KConditionVariable.h>
#include <Kernel/KMutex.h>
#include <Kernel/KThread.h>
#include <Kernel/Logging/LogArchiveIndex.h>
#include <Utils/String.h>

namespace kernel
{

class KLogFileManager : public KThread
{
public:
    KLogFileManager();

    void            Setup(int threadPriority, const char* path, size_t maxFileSize, int maxFiles);
    virtual void*   Run() override;
    void            WriteEntry(int64_t timestamp, const PString& categoryName, const char* severityName, const PString& message);

    KLogArchiveIndex::Range GetHistoryRange();
    int                     OpenHistoryFile(int64_t sequence);

private:
    void    ScanDirectory_pl();
    PString GetArchivePath(int slot) const;
    void    OpenFile_pl();
    void    Rotate_pl();
    void    RunBatch();

    KMutex              m_Mutex;
    KConditionVariable  m_WorkAvailable;
    KLogArchiveIndex    m_Index;
    PString             m_Path;

    // Only the writer uses the active handle. The worker publishes a new
    // handle and size when it resumes disk logging after suffix exhaustion.
    std::atomic<int>    m_FileHandle        = -1;
    size_t              m_CurrentFileSize   = 0;
    size_t              m_MaxFileSize       = 0;
    bool                m_RotationRequested = false;
    bool                m_Paused            = false;
};

} // namespace kernel
