// This file is part of PadOS.
//
// Copyright (c) 2025-2026 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////
// Created: 08.11.2025 23:30

#include <algorithm>
#include <exception>
#include <vector>

#include <string.h>

#include <Kernel/KLogging.h>
#include <Kernel/Logging/LogManager.h>
#include <Kernel/VFS/FileIO.h>
#include <PadOS/Time.h>
#include <SerialConsole/SerialCommandHandler.h>
#include <SerialConsole/SerialProtocol.h>
#include <System/ExceptionHandling.h>

namespace kernel
{

const std::deque<KLogManager::LogEntry>* g_LogEntries;

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

KLogManager& KLogManager::Get()
{
    static KLogManager instance;
    return instance;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

KLogManager::KLogManager() : KThread("log_manager"), m_Mutex("log_manager", PEMutexRecursionMode_RaiseError), m_ConditionVar("log_manager")
{
    g_LogEntries = &m_LogEntries;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void KLogManager::Setup(int threadPriority, int rotatorThreadPriority,
                        const char* logFilePath, size_t maxLogFileSize, int maxLogFiles)
{
    if constexpr (PLogSeverity_Minimum != PLogSeverity::NONE)
    {
        kcreate_directory(KLocateFlags(KLocateFlag::KernelCtx), "/var/logs");
        m_LogFileManager.Setup(rotatorThreadPriority, logFilePath, maxLogFileSize, maxLogFiles);
        RegisterSerialHandlers();
        Start_trw(KSpawnThreadFlag::None, PThreadDetachState_Detached, threadPriority);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void* KLogManager::Run()
{
    if constexpr (PLogSeverity_Minimum != PLogSeverity::NONE)
    {
        CRITICAL_SCOPE(m_Mutex);

        for (;;)
        {
            while (m_LogEntries.empty()) {
                m_ConditionVar.Wait(m_Mutex);
            }
            while (!m_LogEntries.empty())
            {
                const LogEntry& entry = m_LogEntries.front();
                if (!IsCategoryActive_pl(entry.CategoryHash, entry.Severity))
                {
                    m_LogEntries.pop_front();
                    m_ConditionVar.WakeupAll();
                    continue;
                }
                const PLogChannel   channel      = GetCategoryChannel_pl(entry.CategoryHash);
                const int64_t       timestamp    = entry.Timestamp.AsNanoseconds();
                const uint32_t      categoryHash = entry.CategoryHash;
                const uint8_t       severity     = uint8_t(entry.Severity);
                const PString       categoryName = GetCategoryName_pl(entry.CategoryHash);
                const char*         severityName = GetLogSeverityName(entry.Severity);

                const PString message = entry.Message;
                m_LogEntries.pop_front();
                m_ConditionVar.WakeupAll();

                SerialProtocol::LogMessage msgHeader;
                msgHeader.InitMsg(msgHeader, timestamp, categoryHash, severity);
                msgHeader.PackageLength = sizeof(msgHeader) + message.size();

                m_Mutex.Unlock();


                if (channel == PLogChannel::SerialManager)
                {
                    m_LogFileManager.WriteEntry(timestamp, categoryName, severityName, message);
                    for (;;)
                    {
                        if (SerialCommandHandler::Get().SendSerialData(&msgHeader, sizeof(msgHeader), message.data(), message.size())) {
                            break;
                        } else {
                            snooze_ms(100);
                        }
                    }
                }
                else
                {
                    const PString text = PString::format_string("[{:<8}: {:<7.7}]: {}\n", GetCategoryDisplayName(categoryHash), severityName, message);
                    kwrite(1, text.data(), text.size());
                }
                m_Mutex.Lock();
            }
        }
    }
    return nullptr;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PErrorCode KLogManager::RegisterCategory(uint32_t categoryHash, PLogChannel channel, const char* categoryName, const char* displayName, PLogSeverity initialLogLevel)
{
    kassert(!m_Mutex.IsLocked());
    CRITICAL_SCOPE(m_Mutex);
    m_LogCategories.emplace(categoryHash, CategoryDesc(channel, initialLogLevel, categoryName, displayName));
    return PErrorCode::Success;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PErrorCode KLogManager::SetCategoryMinimumSeverity(uint32_t categoryHash, PLogSeverity logLevel)
{
    kassert(!m_Mutex.IsLocked());
    CRITICAL_SCOPE(m_Mutex);
    CategoryDesc* desc = FindCategoryDesc(categoryHash);

    if (desc != nullptr)
    {
        desc->MinSeverity = logLevel;
        return PErrorCode::Success;
    }
    else
    {
        kprintf("ERROR: kernel_log_set_category_log_level() called with unknown categoryHash %08x\n", categoryHash);
        return PErrorCode::NOENT;
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

bool KLogManager::IsCategoryActive(uint32_t categoryHash, PLogSeverity logLevel)
{
    kassert(!m_Mutex.IsLocked());
    CRITICAL_SCOPE(m_Mutex);
    return IsCategoryActive_pl(categoryHash, logLevel);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

bool KLogManager::IsCategoryActive_pl(uint32_t categoryHash, PLogSeverity logLevel)
{
    kassert(m_Mutex.IsLocked());
    const CategoryDesc& desc = GetCategoryDesc(categoryHash);
    return logLevel <= desc.MinSeverity;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PLogChannel KLogManager::GetCategoryChannel(uint32_t categoryHash) const
{
    kassert(!m_Mutex.IsLocked());
    CRITICAL_SCOPE(m_Mutex);
    return GetCategoryChannel_pl(categoryHash);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PLogChannel KLogManager::GetCategoryChannel_pl(uint32_t categoryHash) const
{
    kassert(m_Mutex.IsLocked());
    const CategoryDesc& desc = GetCategoryDesc(categoryHash);
    return desc.Channel;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

const char* KLogManager::GetLogSeverityName(PLogSeverity logLevel)
{
    return PLogSeverity_names[logLevel];
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

const PString& KLogManager::GetCategoryName(uint32_t categoryHash)
{
    kassert(!m_Mutex.IsLocked());
    CRITICAL_SCOPE(m_Mutex);
    return GetCategoryName_pl(categoryHash);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

const PString& KLogManager::GetCategoryName_pl(uint32_t categoryHash)
{
    kassert(m_Mutex.IsLocked());
    return GetCategoryDesc(categoryHash).CategoryName;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

const PString& KLogManager::GetCategoryDisplayName(uint32_t categoryHash)
{
    kassert(!m_Mutex.IsLocked());
    CRITICAL_SCOPE(m_Mutex);
    return GetCategoryDisplayName_pl(categoryHash);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

const PString& KLogManager::GetCategoryDisplayName_pl(uint32_t categoryHash)
{
    kassert(m_Mutex.IsLocked());
    return GetCategoryDesc(categoryHash).DisplayName;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

std::vector<std::pair<uint32_t, KLogManager::CategoryDesc>> KLogManager::GetCategoryList()
{
    kassert(!m_Mutex.IsLocked());
    CRITICAL_SCOPE(m_Mutex);
    return std::vector<std::pair<uint32_t, CategoryDesc>>(m_LogCategories.begin(), m_LogCategories.end());
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void KLogManager::AddLogMessage(uint32_t category, PLogSeverity severity, const PString& message)
{
    if constexpr (PLogSeverity_Minimum != PLogSeverity::NONE)
    {
        kassert(!m_Mutex.IsLocked());
        CRITICAL_SCOPE(m_Mutex);

        if (m_LogEntries.size() < 1000)
        {
            TimeValNanos timestamp = kget_real_time();

            if (timestamp <= m_PreviousTimestamp)
            {
                m_PreviousTimestamp += TimeValNanos::FromNative(1);
                timestamp = m_PreviousTimestamp;
            }
            else
            {
                m_PreviousTimestamp = timestamp;
            }

            m_LogEntries.push_back(LogEntry{ .Timestamp = timestamp, .CategoryHash = category, .Severity = severity, .Message = message });
            m_ConditionVar.WakeupAll();
        }
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void KLogManager::FlushMessages(TimeValNanos timeout)
{
    kassert(!m_Mutex.IsLocked());
    CRITICAL_SCOPE(m_Mutex);

    TimeValNanos deadline = timeout.IsInfinit() ? TimeValNanos::infinit : (kget_monotonic_time() + timeout);
    while (!m_LogEntries.empty() && kget_monotonic_time() <= deadline)
    {
        m_ConditionVar.Wait(m_Mutex);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void KLogManager::RegisterSerialHandlers()
{
    SerialCommandHandler::Get().RegisterPacketHandler<SerialProtocol::RequestLogCategories>(this, &KLogManager::HandleRequestLogCategories);
    SerialCommandHandler::Get().RegisterPacketHandler<SerialProtocol::RequestLogSeverities>(this, &KLogManager::HandleRequestLogSeverities);
    SerialCommandHandler::Get().RegisterPacketHandler<SerialProtocol::RequestLogHistory>(this, &KLogManager::HandleRequestLogHistory);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void KLogManager::HandleRequestLogCategories(const SerialProtocol::RequestLogCategories& packet)
{
    const auto categories = GetCategoryList();

    std::vector<SerialProtocol::LogCategoryEntry> entries;

    entries.reserve(categories.size());

    for (const auto& [hash, desc] : categories)
    {
        SerialProtocol::LogCategoryEntry& entry = entries.emplace_back();

        entry = {};

        entry.CategoryHash = hash;
        entry.MinSeverity = std::to_underlying(desc.MinSeverity);

        strncpy(entry.CategoryName, desc.CategoryName.c_str(), sizeof(entry.CategoryName) - 1);
        strncpy(entry.DisplayName, desc.DisplayName.c_str(), sizeof(entry.DisplayName) - 1);
    }

    SerialProtocol::LogCategoriesReply reply;
    SerialProtocol::LogCategoriesReply::InitMsg(reply, uint32_t(entries.size()));
    reply.PackageLength += uint32_t(entries.size() * sizeof(SerialProtocol::LogCategoryEntry));

    SerialCommandHandler::Get().SendSerialData(&reply, sizeof(reply), entries.data(), entries.size() * sizeof(SerialProtocol::LogCategoryEntry));
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void KLogManager::HandleRequestLogSeverities(const SerialProtocol::RequestLogSeverities& packet)
{
    std::vector<SerialProtocol::LogSeverityEntry> entries;

    for (const auto& [severityEnum, name] : PLogSeverity_names.Names)
    {
        if (severityEnum != PLogSeverity::NONE)
        {
            SerialProtocol::LogSeverityEntry& entry = entries.emplace_back();

            entry = {};
            entry.SeverityID = std::to_underlying(severityEnum);

            strncpy(entry.Name, name, sizeof(entry.Name) - 1);
        }
    }

    SerialProtocol::LogSeveritiesReply reply;
    SerialProtocol::LogSeveritiesReply::InitMsg(reply, uint32_t(entries.size()));
    reply.PackageLength += uint32_t(entries.size() * sizeof(SerialProtocol::LogSeverityEntry));

    SerialCommandHandler::Get().SendSerialData(&reply, sizeof(reply), entries.data(), entries.size() * sizeof(SerialProtocol::LogSeverityEntry));
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

int64_t KLogManager::ParseLineTimestamp(const char* line, size_t length)
{
    const char* const end = line + length;
    const char* p = line;

    // Skip token 1: human timestamp.
    while (p < end && *p != ' ') { ++p; }
    if (p >= end) { return INT64_MAX; }
    ++p;

    // Parse token 2: nanosecond timestamp.
    char* parseEnd;
    const int64_t nanos = strtoll(p, &parseEnd, 10);
    if (parseEnd == p || (parseEnd < end && *parseEnd != ' ')) { return INT64_MAX; }

    return nanos;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

int64_t KLogManager::ReadFileFirstTimestamp(int64_t sequence)
{
    const int handle = m_LogFileManager.OpenHistoryFile(sequence);
    PScopeExit closeFile([handle]() { kclose(handle); });

    char            buffer[256];
    const size_t    bytesRead = kread_trw(handle, buffer, sizeof(buffer) - 1);
    buffer[bytesRead] = '\0';
    const char*     newline = static_cast<const char*>(memchr(buffer, '\n', bytesRead));
    const size_t    length  = (newline != nullptr) ? size_t(newline - buffer) : bytesRead;
    return ParseLineTimestamp(buffer, length);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

off_t KLogManager::FindEndPositionBeforeTimestamp(int fileHandle, off_t fileSize, int64_t targetTimestamp)
{
    static constexpr size_t LINE_BUF_SIZE = 512;
    char lineBuf[LINE_BUF_SIZE];

    off_t lo     = 0;
    off_t hi     = fileSize;
    off_t result = 0;

    while (lo < hi)
    {
        const off_t mid = lo + (hi - lo) / 2;
        klseek_trw(fileHandle, mid, SEEK_SET);

        // Skip partial line (scan for newline), unless we are at start of file.
        off_t lineStart = mid;
        if (mid > 0)
        {
            size_t bytesRead = 0;
            kread(fileHandle, lineBuf, size_t(std::min(off_t(LINE_BUF_SIZE), hi - mid)), bytesRead);
            const char* newline = static_cast<const char*>(memchr(lineBuf, '\n', bytesRead));
            if (newline == nullptr)
            {
                hi = mid;
                continue;
            }
            lineStart = mid + off_t(newline + 1 - lineBuf);
        }

        if (lineStart >= hi)
        {
            hi = mid;
            continue;
        }

        klseek_trw(fileHandle, lineStart, SEEK_SET);
        size_t bytesRead = 0;
        kread(fileHandle, lineBuf, size_t(std::min(off_t(LINE_BUF_SIZE - 1), hi - lineStart)), bytesRead);
        if (bytesRead == 0)
        {
            hi = mid;
            continue;
        }
        lineBuf[bytesRead] = '\0';

        const char* newline = static_cast<const char*>(memchr(lineBuf, '\n', bytesRead));
        const size_t lineLen = (newline != nullptr) ? size_t(newline - lineBuf) : bytesRead;

        const int64_t timestamp = ParseLineTimestamp(lineBuf, lineLen);

        if (timestamp < targetTimestamp)
        {
            result = lineStart + off_t(lineLen) + (newline != nullptr ? 1 : 0);
            lo = result;
        }
        else
        {
            if (mid <= lo) { break; }
            hi = mid;
        }
    }

    return result;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

bool KLogManager::FindHistoryFile(int64_t targetTimestamp, int64_t& outSequence)
{
    const KLogArchiveIndex::Range range = m_LogFileManager.GetHistoryRange();
    if (ReadFileFirstTimestamp(range.Current) < targetTimestamp)
    {
        outSequence = range.Current;
        return true;
    }

    // Find the newest archive containing a record older than the cutoff.
    int64_t lower   = range.Oldest;
    int64_t upper   = range.Current;
    while (lower < upper)
    {
        const int64_t middle = lower + (upper - lower) / 2;
        if (ReadFileFirstTimestamp(middle) < targetTimestamp) {
            lower = middle + 1;
        } else {
            upper = middle;
        }
    }
    if (lower == range.Oldest) {
        return false;
    }
    outSequence = lower - 1;
    return true;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void KLogManager::HandleRequestLogHistory(const SerialProtocol::RequestLogHistory& packet)
{
    bool hasMorePages = false;
    try
    {
        hasMorePages = ReadLogHistory(packet);
    }
    catch (const std::exception&)
    {
        m_LogHistoryActive = false;
    }

    SerialProtocol::LogHistoryComplete reply;
    SerialProtocol::LogHistoryComplete::InitMsg(reply, hasMorePages);
    SerialCommandHandler::Get().SendSerialData(&reply, sizeof(reply), nullptr, 0);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

bool KLogManager::ReadLogHistory(const SerialProtocol::RequestLogHistory& packet)
{
    int64_t sequence        = m_LogHistorySequence;
    off_t   filePosition    = m_LogHistoryFilePosition;
    bool    needsSearch     = false;
    if (packet.LastTimestamp == 0)
    {
        sequence = m_LogFileManager.GetHistoryRange().Current;
        filePosition = -1;
    }
    else if (!m_LogHistoryActive || packet.LastTimestamp != m_LogHistoryOldestTimestamp)
    {
        if (!FindHistoryFile(packet.LastTimestamp, sequence)) {
            return false;
        }
        needsSearch = true;
    }

    const int fileHandle = m_LogFileManager.OpenHistoryFile(sequence);
    PScopeExit closeHandle([fileHandle]() { kclose(fileHandle); });
    if (needsSearch)
    {
        const off_t fileSize = klseek_trw(fileHandle, 0, SEEK_END);
        filePosition = FindEndPositionBeforeTimestamp(fileHandle, fileSize, packet.LastTimestamp);
    }
    else if (filePosition == -1)
    {
        filePosition = klseek_trw(fileHandle, 0, SEEK_END);
    }
    const off_t seekPos = std::max(off_t(0), filePosition - off_t(packet.PageSize));
    klseek_trw(fileHandle, seekPos, SEEK_SET);

    static constexpr size_t CHUNK_SIZE = 512;

    char    chunk[CHUNK_SIZE];
    PString lineBuffer;

    int64_t batchOldestTimestamp    = INT64_MAX;
    off_t   actualStart             = seekPos;
    off_t   bytesRemaining          = filePosition - seekPos;
    bool    skipToNewline           = (seekPos > 0);
    while (bytesRemaining > 0)
    {
        const size_t    toRead      = size_t(std::min(off_t(CHUNK_SIZE), bytesRemaining));
        const size_t    bytesRead   = kread_trw(fileHandle, chunk, toRead);
        if (bytesRead == 0) {
            break;
        }
        bytesRemaining -= off_t(bytesRead);

        const char* segmentStart    = chunk;
        const char* chunkEnd        = chunk + bytesRead;

        if (skipToNewline)
        {
            const char* newline = static_cast<const char*>(memchr(segmentStart, '\n', chunkEnd - segmentStart));
            if (newline == nullptr)
            {
                actualStart += off_t(bytesRead);
                continue;
            }
            actualStart += off_t(newline + 1 - segmentStart);
            segmentStart = newline + 1;
            skipToNewline = false;
        }

        while (segmentStart < chunkEnd)
        {
            const char* newline = static_cast<const char*>(memchr(segmentStart, '\n', chunkEnd - segmentStart));
            if (newline != nullptr)
            {
                lineBuffer.append(segmentStart, newline - segmentStart);
                segmentStart = newline + 1;

                SerialProtocol::LogMessage  msgHeader;
                PString                     message;
                if (ParseLogfileLine(lineBuffer, msgHeader, message))
                {
                    batchOldestTimestamp = std::min(batchOldestTimestamp, msgHeader.Timestamp);
                    SerialCommandHandler::Get().SendSerialData(&msgHeader, sizeof(msgHeader), message.data(), message.size());
                }
                lineBuffer.clear();
            }
            else
            {
                lineBuffer.append(segmentStart, chunkEnd - segmentStart);
                break;
            }
        }
    }

    m_LogHistoryActive = true;
    m_LogHistoryOldestTimestamp = batchOldestTimestamp;
    m_LogHistorySequence = (actualStart == 0) ? sequence - 1 : sequence;
    m_LogHistoryFilePosition = (actualStart == 0) ? -1 : actualStart;
    return m_LogHistorySequence >= m_LogFileManager.GetHistoryRange().Oldest;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

bool KLogManager::ParseLogfileLine(const PString& lineBuffer, SerialProtocol::LogMessage& msgHeader, PString& message)
{
    const char* p = lineBuffer.c_str();

    // Token 1: skip human timestamp.
    while (*p != '\0' && *p != ' ') { ++p; }
    if (*p != ' ') { return false; }
    ++p;

    // Token 2: nanosecond timestamp.
    char* end;
    const int64_t nanos = strtoll(p, &end, 10);
    if (end == p || *end != ' ') { return false; }
    p = end + 1;

    // Token 3: category name.
    const char* catStart = p;
    while (*p != '\0' && *p != ' ') { ++p; }
    if (*p != ' ') { return false; }
    const PString categoryName(catStart, p - catStart);
    ++p;

    // Token 4: severity name.
    const char* sevStart = p;
    while (*p != '\0' && *p != ' ') { ++p; }
    if (*p != ' ') { return false; }
    const PString severityName(sevStart, p - sevStart);
    ++p;

    // Token 5: double-quoted message.
    if (*p != '"') { return false; }
    ++p;

    message.reserve(lineBuffer.size());
    while (*p != '\0')
    {
        if (*p == '\\')
        {
            ++p;
            if (*p == '\0')     { break; }
            if (*p == '\\')     { message += '\\'; }
            else if (*p == 'n') { message += '\n'; }
            else if (*p == '"') { message += '"'; }
            else                { message += '\\'; message += *p; }
        }
        else if (*p == '"')
        {
            break;
        }
        else
        {
            message += *p;
        }
        ++p;
    }

    // Calculate category hash.
    const uint32_t categoryHash = PString::hash_string_literal(categoryName.c_str());

    // Look up severity enum.
    PLogSeverity severity = PLogSeverity::NONE;
    for (const auto& [severityEnum, name] : PLogSeverity_names.Names)
    {
        if (severityName == name)
        {
            severity = severityEnum;
            break;
        }
    }

    msgHeader.InitMsg(msgHeader, nanos, categoryHash, uint8_t(severity));
    msgHeader.PackageLength = sizeof(msgHeader) + uint32_t(message.size());

    return true;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

KLogManager::CategoryDesc* KLogManager::FindCategoryDesc(uint32_t categoryHash)
{
    kassert(m_Mutex.IsLocked());
    auto i = m_LogCategories.find(categoryHash);
    if (i != m_LogCategories.end()) [[likely]]
    {
        return &i->second;
    }
    return nullptr;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

const KLogManager::CategoryDesc& KLogManager::GetCategoryDesc(uint32_t categoryHash) const
{
    kassert(m_Mutex.IsLocked());
    const CategoryDesc* desc = FindCategoryDesc(categoryHash);

    if (desc != nullptr) [[likely]]
    {
        return *desc;
    }
    else
    {
        static CategoryDesc unknownDesc(PLogChannel::DebugPort, PLogSeverity::NONE, "*invalid*", "*invalid*");
        return unknownDesc;
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PErrorCode ksystem_log_register_category(uint32_t categoryHash, PLogChannel channel, const char* categoryName, const char* displayName, PLogSeverity initialLogLevel)
{
    if constexpr (PLogSeverity_Minimum != PLogSeverity::NONE)
    {
        return KLogManager::Get().RegisterCategory(categoryHash, channel, categoryName, displayName, initialLogLevel);
    }
    return PErrorCode::NOSYS;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PErrorCode ksystem_log_set_category_minimum_severity(uint32_t categoryHash, PLogSeverity logLevel)
{
    if constexpr (PLogSeverity_Minimum != PLogSeverity::NONE)
    {
        return KLogManager::Get().SetCategoryMinimumSeverity(categoryHash, logLevel);
    }
    return PErrorCode::NOSYS;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

bool ksystem_log_is_category_active(uint32_t categoryHash, PLogSeverity logLevel)
{
    if constexpr (PLogSeverity_Minimum != PLogSeverity::NONE)
    {
        return KLogManager::Get().IsCategoryActive(categoryHash, logLevel);
    }
    return false;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PLogChannel ksystem_log_get_category_channel(uint32_t categoryHash)
{
    if constexpr (PLogSeverity_Minimum != PLogSeverity::NONE)
    {
        return KLogManager::Get().GetCategoryChannel(categoryHash);
    }
    return PLogChannel::DebugPort;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

const char* ksystem_log_get_severity_name(PLogSeverity logLevel)
{
    if constexpr (PLogSeverity_Minimum != PLogSeverity::NONE)
    {
        return KLogManager::Get().GetLogSeverityName(logLevel);
    }
    return "";
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

const PString& ksystem_log_get_category_name(uint32_t categoryHash)
{
    if constexpr (PLogSeverity_Minimum != PLogSeverity::NONE)
    {
        return KLogManager::Get().GetCategoryName(categoryHash);
    }
    return PString::zero;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

const PString& ksystem_log_get_category_display_name(uint32_t categoryHash)
{
    if constexpr (PLogSeverity_Minimum != PLogSeverity::NONE)
    {
        return KLogManager::Get().GetCategoryDisplayName(categoryHash);
    }
    return PString::zero;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void ksystem_log_add_message(uint32_t category, PLogSeverity severity, const PString& message)
{
    if constexpr (PLogSeverity_Minimum != PLogSeverity::NONE)
    {
        KLogManager::Get().AddLogMessage(category, severity, message);
    }
}

} // namespace kernel
