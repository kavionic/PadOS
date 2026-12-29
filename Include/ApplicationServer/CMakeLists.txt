# This file is part of PadOS.
#
# Copyright (c) 2020 Kurt Skauen
#
# SPDX-License-Identifier: Apache-2.0
###############################################################################

target_sources(PadOS_ApplicationServer PRIVATE
	ServerBrush.h
	ServerImage.h
	ApplicationServer.h
	DisplayDriver.h
	DisplayDriverInvoker.h
	FontProtocol.h
	GUIStyleProtocol.h
	Protocol.h
	KeyboardManager.h
	KeyboardProtocol.h
	ServerBitmap.h
	ViewID.h
	ViewIDAllocator.h
)

target_sources(PadOS_System PRIVATE
	AppserverMessageReader.h
	TransportProtocol.h
)

add_subdirectory(Fonts)
