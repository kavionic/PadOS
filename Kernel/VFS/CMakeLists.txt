# This file is part of PadOS.
#
# Copyright (c) 2020 Kurt Skauen
#
# SPDX-License-Identifier: Apache-2.0
###############################################################################

target_sources(PadOS_Kernel PRIVATE
	FileIO.cpp
	KBlockCache.cpp
	KDirectoryCache.cpp
	KFilesystem.cpp
	KFSVolume.cpp
	KInode.cpp
	KIOContext.cpp
	KNodeMonitor.cpp
	KVFSManager.cpp
)

if(PADOS_OPT_DEBUG_BLOCK_CACHE_DIAGNOSTICS)
	target_sources(PadOS_Kernel PRIVATE KBlockCacheDiagnostics.cpp)
endif()

# Path resolution, file opening, directory, stat, symlink, and volume management.
target_sources(PadOS_KernelExt PRIVATE
	FileIODirectories.cpp
	FileIOOpen.cpp
	FileIOPaths.cpp
	FileIOStat.cpp
	FileIOSymlinks.cpp
	FileIOVolumes.cpp
	KVFSManagerVolumes.cpp
	KDriverManager.cpp
	KFileHandle.cpp
	KFIFOInode.cpp
	KIOContextManagement.cpp
	KRootFilesystem.cpp
	KPipeFilesystem.cpp
	KPipeFilesystem.h
	Kpty.cpp
	Kpty.h
)
