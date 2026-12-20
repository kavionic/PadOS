// This file is part of PadOS.
//
// Copyright (c) 2025-2026 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////
// Created: 08.11.2025 23:30

#pragma once

#include <deque>
#include <map>
#include <print>
#include <vector>

#include <stdint.h>

#include <Kernel/KConditionVariable.h>
#include <Kernel/KMutex.h>
#include <Kernel/KThread.h>
#include <Kernel/Logging/LogFileManager.h>
#include <SerialConsole/LogMessages.h>
#include <Utils/EnumUtils.h>
#include <Utils/String.h>

enum class PLogSeverity : uint8_t;
enum class PLogChannel : uint8_t;


namespace kernel
{

class KLogManager : public KThread
{
public:
    struct CategoryDesc
    {
        CategoryDesc(PLogChannel channel, PLogSeverity minSeverity, const PString& categoryName, const PString& displayName) : Channel(channel), MinSeverity(minSeverity), CategoryName(categoryName), DisplayName(displayName) {}

        PLogChannel     Channel;
        PLogSeverity    MinSeverity;
        PString         CategoryName;
        PString         DisplayName;
    };
    struct LogEntry
    {
        TimeValNanos    Timestamp;
        uint32_t        CategoryHash;
        PLogSeverity    Severity;
        PString         Message;
    };

    static KLogManager& Get();

    KLogManager();

    void Setup(int threadPriority, int rotatorThreadPriority,
               const char* logFilePath    = "/var/logs/system.log",
               size_t      maxLogFileSize = 512 * 1024,
               int         maxLogFiles    = 100);

    virtual void* Run() override;


    PErrorCode  RegisterCategory(uint32_t categoryHash, PLogChannel channel, const char* categoryName, const char* displayName, PLogSeverity initialLogLevel);
    PErrorCode  SetCategoryMinimumSeverity(uint32_t categoryHash, PLogSeverity logLevel);
    
    bool        IsCategoryActive(uint32_t categoryHash, PLogSeverity logLevel);
    bool        IsCategoryActive_pl(uint32_t categoryHash, PLogSeverity logLevel);
    
    PLogChannel GetCategoryChannel(uint32_t categoryHash) const;
    PLogChannel GetCategoryChannel_pl(uint32_t categoryHash) const;

    const char*     GetLogSeverityName(PLogSeverity logLevel);
    const PString&  GetCategoryName(uint32_t categoryHash);
    const PString&  GetCategoryName_pl(uint32_t categoryHash);
    const PString&  GetCategoryDisplayName(uint32_t categoryHash);
    const PString&  GetCategoryDisplayName_pl(uint32_t categoryHash);

    std::vector<std::pair<uint32_t, CategoryDesc>> GetCategoryList();

    void AddLogMessage(uint32_t category, PLogSeverity severity, const PString& message);

    void FlushMessages(TimeValNanos timeout);

private:
    void RegisterSerialHandlers();

    void    HandleRequestLogCategories(const SerialProtocol::RequestLogCategories& packet);
    void    HandleRequestLogSeverities(const SerialProtocol::RequestLogSeverities& packet);
    void    HandleRequestLogHistory(const SerialProtocol::RequestLogHistory& packet);
    bool    ReadLogHistory(const SerialProtocol::RequestLogHistory& packet);

    bool ParseLogfileLine(const PString& lineBuffer, SerialProtocol::LogMessage& msgHeader, PString& payload);

    static int64_t  ParseLineTimestamp(const char* line, size_t length);
    int64_t         ReadFileFirstTimestamp(int64_t sequence);
    static off_t    FindEndPositionBeforeTimestamp(int fileHandle, off_t fileSize, int64_t targetTimestamp);
    bool            FindHistoryFile(int64_t targetTimestamp, int64_t& outSequence);

    CategoryDesc*       FindCategoryDesc(uint32_t categoryHash);
    const CategoryDesc* FindCategoryDesc(uint32_t categoryHash) const { return const_cast<KLogManager*>(this)->FindCategoryDesc(categoryHash); }
    const CategoryDesc& GetCategoryDesc(uint32_t categoryHash) const;

    mutable KMutex      m_Mutex;
    KConditionVariable  m_ConditionVar;

    std::map<int, CategoryDesc> m_LogCategories;
    std::deque<LogEntry>        m_LogEntries;
    TimeValNanos                m_PreviousTimestamp;

    KLogFileManager m_LogFileManager;

    // The serial command thread owns this cursor. Renaming an archive
    // changes its slot but never its sequence or the offset within it.
    int64_t m_LogHistorySequence        = 0;
    int64_t m_LogHistoryOldestTimestamp = 0;
    off_t   m_LogHistoryFilePosition    = -1;
    bool    m_LogHistoryActive          = false;
};

} // namespace

