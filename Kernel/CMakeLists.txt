# This file is part of PadOS.
#
# Copyright (c) 2020 Kurt Skauen
#
# SPDX-License-Identifier: Apache-2.0
###############################################################################

if(PADOS_MODULE_DEBUG_CONSOLE)
	add_subdirectory(DebugConsole)
endif()
add_subdirectory(Drivers)
add_subdirectory(FSDrivers)
add_subdirectory(HAL)
add_subdirectory(Interrupts)
add_subdirectory(Logging)
add_subdirectory(Profiler)
add_subdirectory(Startup)
add_subdirectory(Syscalls)
if(PADOS_MODULE_UNITTESTS)
	add_subdirectory(UnitTests)
endif()
add_subdirectory(USB)
add_subdirectory(UserInput)
add_subdirectory(VFS)

target_sources(PadOS_Kernel PRIVATE
	IRQDispatcher.cpp
	KCapabilities.cpp
	KConditionVariable.cpp
	Kernel.cpp
	KHandleArray.cpp
	KIRQGuard.cpp
	KMessagePort.cpp
	KMutex.cpp
	KNamedObject.cpp
	KObjectWaitGroup.cpp
	KPowerManager.cpp
	KSemaphore.cpp
	KThread.cpp
	KThreadCB.cpp
	KTime.cpp
	KWaitableObject.cpp
	KWaitMutex.cpp
	Misc.cpp
	Scheduler.cpp
	SpinTimer.cpp
	Syscalls.cpp
	ThreadSyncDebugTracker.cpp
)

target_sources(PadOS_Kernel_Unconditional PRIVATE KDebugger.cpp)
target_link_options(PadOS_Kernel_Unconditional INTERFACE "LINKER:--undefined=_kernel_debugger_info")

target_sources(PadOS_KernelExt PRIVATE
	KAddressWait.cpp
	KPIDNode.cpp
	KProcess.cpp
	KProcessGroup.cpp
	KProcessGroups.cpp
	KProcessSession.cpp
	KThreadExitTrampoline.cpp
	KThreadInfo.cpp
	KThreadManagement.cpp
)

if(PADOS_MODULE_POSIX_SIGNALS)
	target_sources(PadOS_KernelExt PRIVATE
		KPosixSignals.cpp
	)
endif()

if(PADOS_MODULE_POSIX_SPAWN)
	target_sources(PadOS_KernelExt PRIVATE
		KPosixSpawn.cpp
	)
endif()

if(PADOS_MODULE_USER_SPACE)
	target_sources(PadOS_KernelExt PRIVATE KUserspaceService.cpp)
endif()
