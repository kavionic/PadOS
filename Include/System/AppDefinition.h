// This file is part of PadOS.
//
// Copyright (c) 2025-2026 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////
// Created: 25.11.2025 01:00

#pragma once

#include <vector>
#include <atomic>

#include <stdint.h>
#include <signal.h>

#include <PadOS/Threads.h>
#include <System/ModuleTLSDefinition.h>
#include <System/MemoryRegions.h>

struct PThreadUserData;
struct PUserspaceService;
struct PGProfCallGraph;

#ifdef PADOS_MODULE_GPROF_SAMPLING
inline constexpr uint32_t   PFIRMWARE_PROFILE_INFO_MAGIC    = 0x464f5250;
inline constexpr uint16_t   PFIRMWARE_PROFILE_INFO_VERSION  = 3;
inline constexpr uint16_t   PFIRMWARE_PROFILE_MAX_REGIONS   = 4;

struct PFirmwareExecutableRegion
{
    const uint8_t* Start;
    const uint8_t* End;
};

struct PFirmwareProfileInfo
{
    uint32_t                    Magic;
    uint16_t                    Version;
    uint16_t                    RegionCount;
    PFirmwareExecutableRegion   Regions[PFIRMWARE_PROFILE_MAX_REGIONS];
    PGProfCallGraph*            CallGraph = nullptr;
};
#endif // PADOS_MODULE_GPROF_SAMPLING

class PAppDefinition
{
public:
    PAppDefinition(const char* name, const char* description, int (*mainEntry)(int argc, char* argv[]), size_t stackSize = 0);
    ~PAppDefinition();

    static const PAppDefinition* FindApplication(const char* name);
    static std::vector<const PAppDefinition*> GetApplicationList();

    const char* Name = nullptr;
    const char* Description = nullptr;

    int (*MainEntry)(int argc, char* argv[]);
    size_t StackSize = 0;

    static PAppDefinition* s_FirstApp;
private:
    PAppDefinition* m_NextApp = nullptr;
};

struct PFirmwareImageDefinition
{
    void (*entry)(
#ifdef PADOS_MODULE_USER_SPACE
        PThreadUserData* threadData
#endif // PADOS_MODULE_USER_SPACE
        );
    void (*process_entry_trampoline)(PThreadUserData* threadData, ThreadEntryPoint_t threadEntry, void* arguments);
    void (*thread_terminated)(void* returnValue, PThreadUserData*);
    void (*signal_trampoline)();
    void (*signal_terminate_thread)(int, siginfo_t*, void*);
    PThreadUserData* (*create_main_thread_user_data)();
    PThreadUserData* (*create_thread_user_data)(PThreadAttribs& attribs);
    void*            (*alloc_memory)(size_t size);
    void             (*free_memory)(void* data);

    PAppDefinition*&        FirstAppPointer;
#ifdef PADOS_MODULE_USER_SPACE
    PUserspaceService*      UserspaceService;
#endif // PADOS_MODULE_USER_SPACE
    const PMemoryRegionTable* MemoryRegions = nullptr;
    const PMemoryInitializationTable* MemoryInitialization = nullptr;
    PModuleTLSDefinition    TLSDefinition;
#ifdef PADOS_MODULE_GPROF_SAMPLING
    PFirmwareProfileInfo    ProfileInfo;
#endif // PADOS_MODULE_GPROF_SAMPLING
};

extern "C"
{

#ifdef PADOS_MODULE_USER_SPACE
extern PThreadControlBlock* __app_thread_data;
extern PFirmwareImageDefinition __kernel_definition;
#else
#define __kernel_definition __app_definition
#endif

extern PFirmwareImageDefinition __app_definition;

} // extern "C"

