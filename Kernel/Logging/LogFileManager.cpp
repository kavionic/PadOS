// This file is part of PadOS.
//
// Copyright (c) 2026 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////

#include <algorithm>
#include <exception>
#include <string_view>

#include <fcntl.h>
#include <time.h>

#include <Kernel/KLogging.h>
#include <Kernel/Logging/LogFileManager.h>
#include <Kernel/VFS/FileIO.h>
#include <Storage/DirectoryEntry.h>
#include <System/ExceptionHandling.h>

namespace kernel
{

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

KLogFileManager::KLogFileManager() : KThread("log_rotation"), m_Mutex("log_files", PEMutexRecursionMode_RaiseError), m_WorkAvailable("log_rotation")
{
    SetDeleteOnExit(false);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void KLogFileManager::Setup(int threadPriority, const char* path, size_t maxFileSize, int maxFiles)
{
    kassert(maxFiles > 0);
    CRITICAL_SCOPE(m_Mutex);
    try
    {
        m_Path = path;
        m_MaxFileSize = maxFileSize;
        m_Index.Initialize(size_t(maxFiles));
        ScanDirectory_pl();
        m_RotationRequested = m_Index.HasPending();
        Start_trw(KSpawnThreadFlag::None, PThreadDetachState_Detached, threadPriority);
        OpenFile_pl();
        if (m_CurrentFileSize >= m_MaxFileSize) {
            Rotate_pl();
        }
    }
    catch (const std::exception& error)
    {
        kernel_log<PLogSeverity::ERROR>(LogCatKernel_General, "Unable to start disk logging: {}", error.what());
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void* KLogFileManager::Run()
{
    for (;;)
    {
        try
        {
            RunBatch();
        }
        catch (const std::exception& error)
        {
            // Leave the failed move and all newer files in place. A new
            // rollover will request a fresh pass over the remaining slots.
            kernel_log<PLogSeverity::ERROR>(LogCatKernel_General, "Unable to rotate log archives: {}", error.what());
        }
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void KLogFileManager::WriteEntry(int64_t timestamp, const PString& categoryName, const char* severityName, const PString& message)
{
    const int handle = m_FileHandle.load(std::memory_order_acquire);
    if (handle < 0) {
        return;
    }
    const time_t    seconds         = time_t(timestamp / 1'000'000'000LL);
    const int       centiseconds    = int((timestamp % 1'000'000'000LL) / 10'000'000LL);
    const tm*       timeInfo        = gmtime(&seconds);

    const PString humanTS = PString::format_string(
        "{:04}{:02}{:02}.{:02}:{:02}:{:02}.{:02}",
        timeInfo->tm_year + 1900,
        timeInfo->tm_mon + 1,
        timeInfo->tm_mday,
        timeInfo->tm_hour,
        timeInfo->tm_min,
        timeInfo->tm_sec,
        centiseconds);

    PString escaped;
    escaped.reserve(message.size());
    for (const char character : message)
    {
        if (character == '\\') {
            escaped += "\\\\";
        } else if (character == '\n') {
            escaped += "\\n";
        } else if (character == '"') {
            escaped += "\\\"";
        } else {
            escaped += character;
        }
    }

    const PString   line    = PString::format_string("{} {} {} {} \"{}\"\n", humanTS, timestamp, categoryName, severityName, escaped);
    size_t          written = 0;
    kwrite(handle, line.data(), line.size(), written);
    m_CurrentFileSize += written;

    if (m_CurrentFileSize >= m_MaxFileSize)
    {
        CRITICAL_SCOPE(m_Mutex);
        try
        {
            Rotate_pl();
        }
        catch (const std::exception& error)
        {
            kernel_log<PLogSeverity::ERROR>(LogCatKernel_General, "Unable to archive active log: {}", error.what());
        }
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

KLogArchiveIndex::Range KLogFileManager::GetHistoryRange()
{
    CRITICAL_SCOPE(m_Mutex);
    return m_Index.GetRange();
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

int KLogFileManager::OpenHistoryFile(int64_t sequence)
{
    CRITICAL_SCOPE(m_Mutex);
    const KLogArchiveIndex::Range range = m_Index.GetRange();
    if (sequence < range.Oldest || sequence > range.Current) {
        PERROR_THROW_CODE(PErrorCode::NOENT);
    }
    // The open handle retains the inode even if the worker subsequently
    // renames the file or expires it while a page is being read.
    if (sequence == range.Current) {
        return kopen_trw(m_Path.c_str(), O_RDONLY | O_KERNEL);
    } else {
        return kopen_trw(GetArchivePath(m_Index.GetSlot(sequence)).c_str(), O_RDONLY | O_KERNEL);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void KLogFileManager::ScanDirectory_pl()
{
    kassert(m_Mutex.IsLocked());
    const size_t    separator   = m_Path.rfind('/');
    const PString   directory   = (separator == PString::npos) ? "." : m_Path.substr(0, std::max(size_t(1), separator));
    const PString   prefix      = m_Path.substr((separator == PString::npos) ? 0 : separator + 1) + ".";
    const int       handle      = kopen_trw(directory.c_str(), O_RDONLY | O_DIRECTORY | O_KERNEL);
    PScopeExit closeDirectory([handle]() { kclose(handle); });

    PDirEntryBuffer buffer;
    for (;;)
    {
        const size_t length = kread_directory_trw(handle, buffer.GetBuffer(), buffer.GetSize());
        if (length == 0) {
            break;
        }
        for (PDirEntryIterator iterator(buffer.GetBuffer(), length); iterator; ++iterator)
        {
            const std::string_view name(iterator->d_name, iterator->d_namlen);
            if (iterator->d_type == DT_REG && name.starts_with(prefix)) {
                m_Index.AddSuffix(name.substr(prefix.size()));
            }
        }
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PString KLogFileManager::GetArchivePath(int slot) const
{
    if (slot < 0) {
        return PString::format_string("{}.0{}", m_Path, char(KLogArchiveIndex::FIRST_LETTER - slot - 1));
    } else {
        return PString::format_string("{}.{}", m_Path, slot);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void KLogFileManager::OpenFile_pl()
{
    kassert(m_Mutex.IsLocked());
    const int handle = kopen_trw(m_Path.c_str(), O_WRONLY | O_CREAT | O_APPEND | O_KERNEL);
    PScopeFail closeFile([handle]() { kclose(handle); });
    struct stat fileStats;
    kread_stat_trw(handle, &fileStats);
    m_CurrentFileSize = size_t(fileStats.st_size);
    m_FileHandle.store(handle, std::memory_order_release);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void KLogFileManager::Rotate_pl()
{
    kassert(m_Mutex.IsLocked());
    const int handle = m_FileHandle.exchange(-1);
    if (handle >= 0) {
        kclose(handle);
    }

    const std::optional<int> slot = m_Index.NextSlot();
    if (!slot)
    {
        m_Paused = true;
        m_RotationRequested = true;
        m_WorkAvailable.WakeupOne();
        return;
    }

    krename_trw(KLocateFlag::KernelCtx, m_Path.c_str(), GetArchivePath(*slot).c_str());
    m_Index.ArchiveCurrent(*slot);
    if (m_Index.HasPending())
    {
        m_RotationRequested = true;
        m_WorkAvailable.WakeupOne();
    }
    OpenFile_pl();
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void KLogFileManager::RunBatch()
{
    std::vector<KLogArchiveIndex::Move> moves;
    {
        CRITICAL_SCOPE(m_Mutex);
        while (!m_RotationRequested) {
            m_WorkAvailable.Wait(m_Mutex);
        }
        m_RotationRequested = false;
        moves = m_Index.PlanRotation();
    }

    // Keep the displacement fixed for this pass. New arrivals prepend higher
    // letters and request another pass without changing these destinations.
    for (const KLogArchiveIndex::Move& move : moves)
    {
        CRITICAL_SCOPE(m_Mutex);
        const PString source = GetArchivePath(move.Source);
        if (move.Destination) {
            krename_trw(KLocateFlag::KernelCtx, source.c_str(), GetArchivePath(*move.Destination).c_str());
        } else {
            kunlink_trw(KLocateFlag::KernelCtx, source.c_str());
        }
        m_Index.Apply(move);
    }

    CRITICAL_SCOPE(m_Mutex);
    if (m_Paused && !m_Index.HasPending())
    {
        m_Paused = false;
        Rotate_pl();
    }
}

} // namespace kernel
