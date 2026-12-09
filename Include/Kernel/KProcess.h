// This file is part of PadOS.
//
// Copyright (c) 2018-2026 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////
// Created: 11.03.2018 01:23:13

#pragma once

#include <array>
#include <functional>
#include <sys/stat.h>

#include <sys/wait.h>
#include <sys/param.h>
#include <sys/pados_syscalls.h>

#include <Ptr/PtrTarget.h>
#include <Kernel/KThreadCB.h>
#include <Kernel/KMutex.h>
#include <Kernel/KConditionVariable.h>
#include <Kernel/VFS/KIOContext.h>
#include <Threads/Threads.h>
#include <System/ExceptionHandling.h>

struct PPosixSpawnAttribs;

namespace kernel
{

class KProcessGroup;
class KProcessSession;

struct KPIDNode;

extern KProcess* gk_KernelProcess;


enum KProcessState
{
    Running,
    Stopping,
    Stopped,
    Continuing,
    Continued,
    Terminating,
    Zombie
};

struct KFileAccessCredentials
{
    uid_t UserID = 0;
    gid_t GroupID = 0;
    size_t GroupCount = 0;
    std::array<gid_t, NGROUPS> Groups = {};
    bool CanOverridePermissions = false;

    bool HasAccess(mode_t fileMode, uid_t fileUserID, gid_t fileGroupID, int mode) const noexcept;
};

class KProcess : public PtrTarget
{
public:
    KProcess(KPIDNode& pidNode, const char* name);
    KProcess(KPIDNode& pidNode, Ptr<KProcess> parentProcess, const PPosixSpawnAttribs* spawnAttr, const char* name);
    ~KProcess();

    void AddThread(KThreadCB* thread);
    void RemoveThread(KThreadCB* thread) noexcept;

#ifdef PADOS_MODULE_POSIX_SIGNALS
    void ThreadStopped();
    void ThreadContinued();

    void StopProcess(int sigNum);
    void ContinueProcess(int sigNum);
    void Kill(int sigNum);

    void CancelThreads(const KThreadCB* threadToIgnore);

    void                SetSignalHandler(int sigNum, const sigaction_t& action) noexcept { kassert(sigNum >= 0 && sigNum < KTOTAL_SIG_COUNT); m_SignalHandlers[sigNum] = action; }
    const sigaction_t&  GetSignalHandler(int sigNum) const noexcept { kassert(sigNum >= 0 && sigNum < KTOTAL_SIG_COUNT); return m_SignalHandlers[sigNum]; }
#endif // PADOS_MODULE_POSIX_SIGNALS

    void RemoveChild(KProcess* child);

    const char*         GetName() const noexcept { return m_Name; }
    pid_t               GetPID() const noexcept { return m_PID; }

    void                SetPGroupID(Ptr<const KProcess> instigator, pid_t pgroup);
    pid_t               GetPGroupID() const noexcept;
    void                SetGroup(Ptr<KProcessGroup> group) noexcept;
    Ptr<KProcessGroup>  GetGroup() const noexcept;

    void SetExitStatus(int exitCode, int exitStatus) noexcept;
    bool IsExitStatusSet() const noexcept { return m_ExitInfo.si_code == CLD_EXITED || m_ExitInfo.si_code == CLD_KILLED || m_ExitInfo.si_code == CLD_DUMPED; }

    const KIOContext&   GetIOContext() const noexcept { return m_IOContext; }
    KIOContext&         GetIOContext() noexcept { return m_IOContext; }

    Ptr<KProcess> GetParent_pl() const noexcept { return m_Parent; }

    int                     GetSessionID() const noexcept;
    Ptr<KProcessSession>    GetSession() const noexcept;
    pid_t    CreateSession();

    bool    IsSessionLeader() const noexcept;
    bool    IsGroupLeader() const noexcept;
    bool    HasExeced() const noexcept { return false; }

    uid_t   GetRUID() const noexcept { return m_RUID; }
    uid_t   GetEUID() const noexcept { return m_EUID; }
    uid_t   GetSUID() const noexcept { return m_SUID; }
    void    SetEUID(uid_t euid) noexcept { m_EUID = euid; }

    gid_t   GetRGID() const noexcept { return m_RGID; }
    gid_t   GetEGID() const noexcept { return m_EGID; }
    gid_t   GetSGID() const noexcept { return m_SGID; }
    void    SetEGID(gid_t egid) noexcept { m_EGID = egid; }

    KFileAccessCredentials GetFileAccessCredentials(bool useEffectiveIDs) const;
    // Captured at process creation and unchanged by later effective-ID changes.
    bool IsSecureExecution() const noexcept { return m_SecureExecution; }

    bool CheckUIDMatch(uid_t uid) const noexcept;
    bool CheckUIDMatch(const KProcess& target) const noexcept;

    siginfo_t GetChildInfo(Ptr<KPIDNode> pidNode, int options);
    siginfo_t WaitPID(pid_t pid, int options);
    siginfo_t WaitGID(pid_t gid, int options);

    static Ptr<KProcess> GetProcess(pid_t pid) noexcept;
    static Ptr<KProcess> GetProcess_pl(pid_t pid) noexcept;

private:
    void HandleExit();

    mutable KMutex m_Mutex;

    char       m_Name[OS_NAME_LENGTH];
    KIOContext m_IOContext;

    KProcessState           m_State = KProcessState::Running;
    bool                    m_SecureExecution = false;
    KConditionVariable      m_ChildrenCondition;
    KProcessThreadList      m_Threads;
#ifdef PADOS_MODULE_POSIX_SIGNALS
    sigaction_t             m_SignalHandlers[KTOTAL_SIG_COUNT] = {};
#endif // PADOS_MODULE_POSIX_SIGNALS

    pid_t      m_PID = -1;  // Our process ID.

    uid_t      m_RUID = 0;  // Real User ID.
    uid_t      m_EUID = 0;  // Effective User ID.
    uid_t      m_SUID = 0;  // Saved User ID.
    
    gid_t      m_RGID = 0;  // Real Group ID.
    gid_t      m_EGID = 0;  // Effective Group ID.
    gid_t      m_SGID = 0;  // Saved Group ID.

    int        m_NumGroups = 0;
    gid_t      m_Groups[NGROUPS];

    Ptr<KProcess>           m_Parent;
    Ptr<KProcessSession>    m_Session;
    Ptr<KProcessGroup>      m_Group;

    std::vector<KProcess*> m_Children;

    std::atomic<int>    m_StoppedThreadCount = 0;
    std::atomic<int>    m_ThreadsToStop = 0;

    siginfo_t m_ExitInfo = {};
    TimeValNanos m_TotalCPUTime;

    KProcess(const KProcess &) = delete;
    KProcess& operator=(const KProcess &) = delete;
};

void kexit(int exitCode);
void kwaitid_trw(idtype_t idtype, id_t id, siginfo_t* infop, int options);

PErrorCode kwaitid(idtype_t idtype, id_t id, siginfo_t* infop, int options) noexcept;

pid_t      kwait_trw(int* status);
PErrorCode kwait(int* status, pid_t* outPID) noexcept;

pid_t      kwaitpid_trw(pid_t pid, int* status, int options);
PErrorCode kwaitpid(pid_t pid, int* status, int options, pid_t* outPID) noexcept;

uid_t      kgetuid() noexcept;
uid_t      kgeteuid() noexcept;
gid_t      kgetgid() noexcept;
gid_t      kgetegid() noexcept;
PErrorCode kseteuid(uid_t uid) noexcept;
PErrorCode ksetegid(gid_t gid) noexcept;
int        kissetugid() noexcept;


} // namespace kernel
