# This file is part of PadOS.
#
# Copyright (c) 2020 Kurt Skauen
#
# SPDX-License-Identifier: Apache-2.0
###############################################################################

cmake_minimum_required(VERSION 3.25)

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(PADOS_DOCS_ONLY "Configure only the repository documentation, without the PadOS toolchain." OFF)

if(PADOS_DOCS_ONLY)
    set(PADOS_PROJECT_LANGUAGES NONE)
else()
    set(PADOS_PROJECT_LANGUAGES C CXX)
endif()

# set the project name
project(PadOS VERSION 0.1 LANGUAGES ${PADOS_PROJECT_LANGUAGES})

if(PADOS_DOCS_ONLY)
    include("CMake/Doxygen.cmake")
    return()
endif()

set(GLOBAL PADOS_KERNEL_MODULE_TARGETS "")
set(GLOBAL PADOS_KERNEL_LIBRARY_TARGETS "")

set(PADOS_KERNEL_MODULE_EXT_TARGETS "")
set(PADOS_KERNEL_LIBRARY_EXT_TARGETS "")

include("CMake/Utils.cmake")

set(PADOS_BUILD_CONFIG "")
pados_find_build_config(PADOS_BUILD_CONFIG)

if(PADOS_BUILD_CONFIG)
	message(STATUS "Using PadOS config file: ${PADOS_BUILD_CONFIG}")
	include(${PADOS_BUILD_CONFIG})
else()
	message(STATUS "No external PadOS build config file found. Using defaults.")
endif()

message(STATUS "Install folder: ${CMAKE_INSTALL_PREFIX}")

set(CMAKE_PREFIX_PATH ${CMAKE_INSTALL_PREFIX})

option(PADOS_OPT_DEBUG_LOOPER_LIST		"Keep a global list of PLooper objects for debugging."			OFF)
option(PADOS_OPT_DEBUG_HANDLE_OBJECT_LIST	"Keep a global list of KNamedObject objects for debugging."		OFF)
option(PADOS_OPT_DEBUG_USB_DIAGNOSTICS		"Collect USB host diagnostics and expose pipe debug entries."		OFF)
option(PADOS_OPT_DEBUG_BLOCK_CACHE_DIAGNOSTICS	"Validate block-cache writes and collect detailed failure diagnostics."	OFF)
option(PADOS_OPT_RUN_FAT_RENAME_TEST		"Run the destructive FAT rename stress test during startup."		OFF)
option(PADOS_OPT_USE_FMT_FORMATTING		"Use fmt::format instead of std::format for smaller memory usage."	OFF)
option(PADOS_OPT_USE_ITCM			"Place time-critical kernel functions in instruction TCM."		OFF)
option(PADOS_MODULE_SERIAL_COMMAND_FILESYSTEM	"Build generic SerialCommandHandler filesystem packet handlers."	ON)
option(PADOS_MODULE_USB_HOST			"Build USB host stack and host class drivers."				ON)
option(PADOS_MODULE_DEBUG_CONSOLE		"Build and start the kernel debug console."				OFF)
option(PADOS_MODULE_GPROF_SAMPLING		"Build GNU gprof flat-profile sampling support."			OFF)
option(PADOS_MODULE_GPROF_CALL_GRAPH		"Instrument functions and record GNU gprof call graphs."		OFF)
option(PADOS_MODULE_USER_SPACE			"Build user-space syscall dispatch support."				ON)
option(PADOS_MODULE_POSIX_SPAWN			"Build posix_spawn() and posix_spawnattr/file-action support."		ON)
option(PADOS_MODULE_POSIX_SIGNALS		"Build POSIX signals and thread_cancel() support."			ON)

set(PADOS_GPROF_SAMPLING_TIMER "SysTick" CACHE STRING "Sampling source: SysTick or an exclusively reserved STM32H7 timer.")
set_property(CACHE PADOS_GPROF_SAMPLING_TIMER PROPERTY STRINGS
	SysTick TIM1 TIM2 TIM3 TIM4 TIM5 TIM6 TIM7 TIM8 TIM12 TIM13 TIM14 TIM15 TIM16 TIM17
)
set(PADOS_GPROF_SAMPLE_RATE_HZ "500" CACHE STRING "Profiler samples per second; prefer a rate unrelated to SysTick.")
set(PADOS_GPROF_IRQ_PRIORITY "1" CACHE STRING "Hardware profiler timer NVIC priority; lower values have higher priority.")

if(PADOS_MODULE_GPROF_SAMPLING)
	if(NOT PADOS_GPROF_SAMPLING_TIMER MATCHES "^(SysTick|TIM([1-8]|1[2-7]))$")
		message(FATAL_ERROR "Unsupported PADOS_GPROF_SAMPLING_TIMER: ${PADOS_GPROF_SAMPLING_TIMER}")
	endif()
	if(NOT PADOS_GPROF_SAMPLE_RATE_HZ MATCHES "^[1-9][0-9]*$" OR PADOS_GPROF_SAMPLE_RATE_HZ GREATER 1000000)
		message(FATAL_ERROR "PADOS_GPROF_SAMPLE_RATE_HZ must be an integer between 1 and 1000000")
	endif()
	if(NOT PADOS_GPROF_IRQ_PRIORITY MATCHES "^(0|[1-9][0-9]*)$" OR PADOS_GPROF_IRQ_PRIORITY GREATER 15)
		message(FATAL_ERROR "PADOS_GPROF_IRQ_PRIORITY must be an integer between 0 and 15")
	endif()
endif()

if(PADOS_MODULE_GPROF_CALL_GRAPH AND NOT PADOS_MODULE_GPROF_SAMPLING)
	message(FATAL_ERROR "PADOS_MODULE_GPROF_CALL_GRAPH requires PADOS_MODULE_GPROF_SAMPLING")
endif()

if(PADOS_MODULE_GPROF_CALL_GRAPH AND NOT CMAKE_SYSTEM_PROCESSOR STREQUAL "arm")
	message(FATAL_ERROR "PADOS_MODULE_GPROF_CALL_GRAPH requires the ARM toolchain")
endif()

if(PADOS_MODULE_GPROF_SAMPLING AND NOT PADOS_MODULE_USER_SPACE)
	message(FATAL_ERROR "PADOS_MODULE_GPROF_SAMPLING requires PADOS_MODULE_USER_SPACE")
endif()

option(PADOS_FSDRIVER_BIN			"Register BinFS during kernel startup."					OFF)
option(PADOS_FSDRIVER_PTY			"Register and mount PTY filesystem during kernel startup."		OFF)
option(PADOS_FSDRIVER_PIPE			"Register and mount pipe filesystem during kernel startup."		OFF)

option(PADOS_MODULE_UNITTESTS			"Build the unit tests" OFF)
option(PADOS_DRIVER_MultiMotor			"Build driver" OFF)
option(PADOS_DRIVER_SDMMC			"Build driver" OFF)
option(PADOS_DRIVER_SPI				"Build driver" OFF)
option(PADOS_DRIVER_FT5x0x			"Build driver" OFF)
option(PADOS_DRIVER_GSLx680			"Build driver" OFF)
option(PADOS_DRIVER_ADC				"Build driver" OFF)
option(PADOS_DRIVER_QSPI			"Build driver" OFF)
option(PADOS_DRIVER_SDRAM			"Build driver" OFF)
option(PADOS_DRIVER_USB				"Build driver" ON)
option(PADOS_DRIVER_RealtimeClock		"Build driver" ON)
option(PADOS_DRIVER_I2C				"Build driver" OFF)
option(PADOS_DRIVER_TLV493			"Build driver" OFF)
option(PADOS_DRIVER_USART			"Build driver" OFF)
option(PADOS_DRIVER_WS2812B			"Build driver" OFF)


include_directories(
	${CMAKE_CURRENT_SOURCE_DIR}/Include
	${CMAKE_CURRENT_SOURCE_DIR}/Applications
	${CMAKE_INSTALL_PREFIX}/include
	${CMAKE_INSTALL_PREFIX}/include/cmsis-core
	${CMAKE_INSTALL_PREFIX}/include/cmsis-device-h7
	.
)

set(PADOS_C_CXX_FLAGS "-Wall -Wextra -Wconversion -Wno-unused-parameter -Wno-multichar -Wno-sign-compare -Wno-stringop-truncation")
set(PADOS_C_CXX_FLAGS "${PADOS_C_CXX_FLAGS} -Wno-psabi") # Supress STL warnings

set(CMAKE_C_FLAGS   "${CMAKE_C_FLAGS} ${PADOS_C_CXX_FLAGS}")
set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} ${PADOS_C_CXX_FLAGS} -Wsuggest-override -Wnoexcept -Wno-invalid-offsetof")


add_library(PadOS_Config INTERFACE)
add_library(PadOS::PadOS_Config ALIAS PadOS_Config)

add_library(PadOS_Kernel)
add_library(PadOS_Kernel_Unconditional)
add_library(PadOS_KernelExt)
add_library(PadOS_Syscalls)
add_library(PadOS_FATFS)
add_library(PadOS_System)
add_library(PadOS_SystemIFlash)
add_library(PadOS_SyscallStubs)
add_library(PadOS_Ptr)
add_library(PadOS_Signals)
add_library(PadOS_IO)
add_library(PadOS_GUI)
add_library(PadOS_ApplicationServer)
add_library(PadOS_WindowManager)
add_library(PadOS_DataTranslators)

target_link_libraries(PadOS_SyscallStubs PUBLIC PadOS_Config)
target_link_libraries(PadOS_Kernel_Unconditional PUBLIC PadOS_Config)
target_link_libraries(PadOS_GUI PUBLIC PadOS_Config)
target_link_libraries(PadOS_ApplicationServer PUBLIC PadOS_Config)
target_link_libraries(PadOS_WindowManager PUBLIC PadOS_Config)
target_link_libraries(PadOS_DataTranslators PUBLIC PadOS_Config)

pados_add_compile_option(PADOS_OPT_DEBUG_LOOPER_LIST		DEBUG_LOOPER_LIST)
pados_add_compile_option(PADOS_OPT_DEBUG_HANDLE_OBJECT_LIST	DEBUG_HANDLE_OBJECT_LIST)
pados_add_compile_option(PADOS_OPT_DEBUG_USB_DIAGNOSTICS	PADOS_OPT_DEBUG_USB_DIAGNOSTICS)
pados_add_compile_option(PADOS_OPT_DEBUG_BLOCK_CACHE_DIAGNOSTICS	PADOS_OPT_DEBUG_BLOCK_CACHE_DIAGNOSTICS)
pados_add_compile_option(PADOS_OPT_RUN_FAT_RENAME_TEST		PADOS_OPT_RUN_FAT_RENAME_TEST)
pados_add_compile_option(PADOS_OPT_USE_FMT_FORMATTING		PADOS_OPT_USE_FMT_FORMATTING)
pados_add_compile_option(PADOS_OPT_USE_ITCM			PADOS_OPT_USE_ITCM)
pados_add_compile_option(PADOS_MODULE_SERIAL_COMMAND_FILESYSTEM	PADOS_MODULE_SERIAL_COMMAND_FILESYSTEM)
pados_add_compile_option(PADOS_MODULE_USB_HOST			PADOS_MODULE_USB_HOST)
pados_add_compile_option(PADOS_MODULE_USER_SPACE		PADOS_MODULE_USER_SPACE)
pados_add_compile_option(PADOS_FSDRIVER_BIN			PADOS_FSDRIVER_BIN)
pados_add_compile_option(PADOS_FSDRIVER_PTY			PADOS_FSDRIVER_PTY)
pados_add_compile_option(PADOS_FSDRIVER_PIPE			PADOS_FSDRIVER_PIPE)
pados_add_compile_option(PADOS_MODULE_DEBUG_CONSOLE		PADOS_MODULE_DEBUG_CONSOLE)
pados_add_compile_option(PADOS_MODULE_GPROF_SAMPLING		PADOS_MODULE_GPROF_SAMPLING)
pados_add_compile_option(PADOS_MODULE_GPROF_CALL_GRAPH		PADOS_MODULE_GPROF_CALL_GRAPH)

if(PADOS_MODULE_GPROF_SAMPLING)
	target_compile_definitions(PadOS_Config INTERFACE PADOS_GPROF_SAMPLE_RATE_HZ=${PADOS_GPROF_SAMPLE_RATE_HZ})
	if(NOT PADOS_GPROF_SAMPLING_TIMER STREQUAL "SysTick")
		string(REPLACE "TIM" "Timer" PADOS_GPROF_TIMER_ID "${PADOS_GPROF_SAMPLING_TIMER}")
		target_compile_definitions(PadOS_Config INTERFACE
			PADOS_GPROF_HW_TIMER
			PADOS_GPROF_TIMER_ID=HWTimerID::${PADOS_GPROF_TIMER_ID}
			PADOS_GPROF_IRQ_PRIORITY=${PADOS_GPROF_IRQ_PRIORITY}
		)
	endif()
endif()
if(PADOS_MODULE_GPROF_CALL_GRAPH)
	target_compile_options(PadOS_Config INTERFACE "$<$<COMPILE_LANGUAGE:C,CXX>:-pg>")
endif()
pados_add_compile_option(PADOS_MODULE_POSIX_SPAWN		PADOS_MODULE_POSIX_SPAWN)
pados_add_compile_option(PADOS_MODULE_POSIX_SIGNALS		PADOS_MODULE_POSIX_SIGNALS)
pados_add_compile_option(PADOS_MODULE_UNITTESTS			PADOS_MODULE_UNITTESTS)

if(DEFINED PADOS_OPT_MINIMUM_LOG_SEVERITY AND NOT PADOS_OPT_MINIMUM_LOG_SEVERITY STREQUAL "")
	target_compile_definitions(PadOS_Config INTERFACE PADOS_OPT_MINIMUM_LOG_SEVERITY=${PADOS_OPT_MINIMUM_LOG_SEVERITY})
endif()

if(DEFINED PADOS_OPT_SERIAL_MAX_MESSAGE_SIZE AND NOT PADOS_OPT_SERIAL_MAX_MESSAGE_SIZE STREQUAL "")
	target_compile_definitions(PadOS_Config INTERFACE PADOS_OPT_SERIAL_MAX_MESSAGE_SIZE=${PADOS_OPT_SERIAL_MAX_MESSAGE_SIZE})
endif()

if(DEFINED PADOS_TIME_ZONE AND NOT PADOS_TIME_ZONE STREQUAL "")
	target_compile_definitions(PadOS_Config INTERFACE PADOS_TIME_ZONE="${PADOS_TIME_ZONE}")
endif()

if(PADOS_MODULE_UNITTESTS)
	add_library(PadOS_UnitTests)
	target_link_libraries(PadOS_UnitTests PUBLIC PadOS_Config)
endif()


pados_add_kernel_module(ON	PadOS_Kernel_Startup)
pados_add_kernel_module(ON	PadOS_Drivers_Misc)
pados_add_kernel_module(PADOS_MODULE_DEBUG_CONSOLE	PadOS_KDebugConsole)

pados_add_kernel_module(PADOS_DRIVER_MultiMotor		PadOS_Drivers_MultiMotor)
pados_add_kernel_module(PADOS_DRIVER_SDMMC		PadOS_Drivers_SDMMC)
pados_add_kernel_module(PADOS_DRIVER_SPI		PadOS_Drivers_SPI)
pados_add_kernel_module(PADOS_DRIVER_FT5x0x		PadOS_Drivers_FT5x0x)
pados_add_kernel_module(PADOS_DRIVER_GSLx680		PadOS_Drivers_GSLx680)
pados_add_kernel_module(PADOS_DRIVER_ADC		PadOS_Drivers_ADC)
pados_add_kernel_module(PADOS_DRIVER_QSPI		PadOS_Drivers_QSPI)
pados_add_kernel_module(PADOS_DRIVER_SDRAM		PadOS_Drivers_SDRAM)
pados_add_kernel_module(PADOS_DRIVER_USB		PadOS_Drivers_USB)
pados_add_kernel_module(PADOS_DRIVER_RealtimeClock	PadOS_Drivers_RealtimeClock)
pados_add_kernel_module(PADOS_DRIVER_I2C		PadOS_Drivers_I2C)
pados_add_kernel_module(PADOS_DRIVER_TLV493		PadOS_Drivers_TLV493)
pados_add_kernel_module(PADOS_DRIVER_USART		PadOS_Drivers_USART)
pados_add_kernel_module(PADOS_DRIVER_WS2812B		PadOS_Drivers_WS2812B)

target_sources(PadOS_Kernel PRIVATE
	SDCard/System/WindowManagerLayout.xml
	MemTest.cpp
	MemTest.h
	PadOS.natvis
)


find_package(xkbcommon 1.13 CONFIG REQUIRED)
find_package(ZLIB REQUIRED)
find_package(freetype 2.15 CONFIG REQUIRED)

add_subdirectory(Applications)
add_subdirectory(ApplicationServer)
add_subdirectory(DataTranslation)
add_subdirectory(DataTranslators)
add_subdirectory(Kernel)
add_subdirectory(SerialConsole)
add_subdirectory(System)
if(PADOS_MODULE_UNITTESTS)
	add_subdirectory(UnitTests)
endif()
add_subdirectory(Include)

find_package(fmt CONFIG REQUIRED)

pados_add_kernel_library(ON	PadOS_Kernel)
pados_add_kernel_library(ON	PadOS_KernelExt)
pados_add_kernel_library(ON	PadOS_FATFS)
pados_add_kernel_library(ON	PadOS_Ptr)
pados_add_kernel_library(ON	PadOS_Signals)
pados_add_kernel_library(ON	PadOS_System)
pados_add_kernel_library(ON	PadOS_SystemIFlash)
pados_add_kernel_library(ON	PadOS_IO)
pados_add_kernel_library(ON	PadOS_Syscalls)
pados_add_kernel_external_library(ON	fmt::fmt)
if(PADOS_MODULE_UNITTESTS)
	target_link_libraries(PadOS_Kernel PRIVATE gtest_kernel)
	target_compile_definitions(PadOS_Kernel_Unconditional PRIVATE GTEST_HAS_FILE_SYSTEM=0)
endif()

set_libraries_section("iflash" ${PADOS_OPT_IFLASH_MODULES})


setup_unity_build_and_pch(5, "${CMAKE_CURRENT_SOURCE_DIR}/Include/Precompile.h")

include("CMake/Doxygen.cmake")

configure_file(
    ${CMAKE_CURRENT_SOURCE_DIR}/CMake/PadOSConfig.cmake.in
    ${CMAKE_BINARY_DIR}/cmake/PadOSConfig.cmake
    @ONLY
)

get_property(PADOS_KERNEL_MODULE_TARGETS  GLOBAL PROPERTY PADOS_KERNEL_MODULE_TARGETS)
get_property(PADOS_KERNEL_LIBRARY_TARGETS GLOBAL PROPERTY PADOS_KERNEL_LIBRARY_TARGETS)

install(TARGETS
	PadOS_Config
	PadOS_Kernel
	PadOS_Kernel_Unconditional
	PadOS_KernelExt
	PadOS_Syscalls
	PadOS_FATFS
	PadOS_System
	PadOS_SystemIFlash
	PadOS_SyscallStubs
	PadOS_Ptr
	PadOS_Signals
	PadOS_IO
	PadOS_GUI
	PadOS_ApplicationServer
	PadOS_WindowManager
	PadOS_DataTranslators

	${PADOS_KERNEL_MODULE_TARGETS}
    EXPORT PadOSTargets
    ARCHIVE DESTINATION lib
)

if(PADOS_MODULE_UNITTESTS)
	install(TARGETS PadOS_UnitTests)
endif()

install(DIRECTORY Include/ DESTINATION include
	FILE_PERMISSIONS OWNER_READ GROUP_READ WORLD_READ
	PATTERN "CMakeLists.txt" EXCLUDE
	PATTERN "Precompile.h" EXCLUDE
)
install(FILES ${CMAKE_BINARY_DIR}/cmake/PadOSConfig.cmake DESTINATION lib/cmake/PadOS)
install(EXPORT PadOSTargets NAMESPACE PadOS:: DESTINATION lib/cmake/PadOS)
