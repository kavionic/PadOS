# This file is part of PadOS.
#
# Copyright (c) 2020 Kurt Skauen
#
# SPDX-License-Identifier: Apache-2.0
###############################################################################

target_sources(PadOS_KernelExt PRIVATE
	LogArchiveIndex.cpp
	LogFileManager.cpp
	LogManager.cpp
)
