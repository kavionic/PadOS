# This file is part of PadOS.
#
# Copyright (c) 2025 Kurt Skauen
#
# SPDX-License-Identifier: Apache-2.0
###############################################################################

target_sources(PadOS_UnitTests PRIVATE
	AppserverTransport_unittest.cpp
	GUITestProcess.cpp
	BitmapCache_unittest.cpp
	BitmapDrawing_unittest.cpp
	ViewRendererTest.h
	SkinnableGUIStyleTest.h
	FontGlyphCache_unittest.cpp
	Base64Codec_unittest.cpp
	Exit_unittest.cpp
	FontProtocol_unittest.cpp
	FontSelection_unittest.cpp
	FileCreation_unittest.cpp
	DropdownMenuStyle_unittest.cpp
	GroupViewStyle_unittest.cpp
	GUIStyle_unittest.cpp
	InertialScroller_unittest.cpp
	IntrusiveList_unittest.cpp
	MVCColumnView_unittest.cpp
	MVCRowLayout_unittest.cpp
	SkinnableGUIStyle_unittest.cpp
	ProgressBarStyle_unittest.cpp
	TabViewStyle_unittest.cpp
	TextBoxStyle_unittest.cpp
	ViewApplication_unittest.cpp
	ViewProtocol_unittest.cpp
	Credentials_unittest.cpp
	KernelUnitTests_unittest.cpp
	KeyboardManager_unittest.cpp
	KeyboardView_unittest.cpp
	Pipe_unittest.cpp
	FIFO_unittest.cpp
	PosixSignal_unittest.cpp
	PosixSpawn_unittest.cpp
	POSIXTokenizer_unittest.cpp
	CircularBuffer_unittest.cpp
	ColorTransform_unittest.cpp
	NamedColors_unittest.cpp
	ObjectWaitGroup_unittest.cpp
	PEnumBitmask_unittest.cpp
	PRect_unittest.cpp
	Region_unittest.cpp
	RegionProtocol_unittest.cpp
	PSemaphore_unittest.cpp
	PString_unittest.cpp
	PThreadMutex_unittest.cpp
	PThreadRWLock_unittest.cpp
	Ptr_unittest.cpp
	RPC_unittest.cpp
	RPCProtocolError_unittest.cpp
	ScrollBarStyle_unittest.cpp
	ScrollView_unittest.cpp
	ServerView_unittest.cpp
	Signal_unittest.cpp
	STLChronoCalendar_unittest.cpp
	STLChrono_unittest.cpp
	STLConcurrency_unittest.cpp
	TimeValue_unittest.cpp
)

target_link_libraries(PadOS_UnitTests PRIVATE xkbcommon::xkbcommon freetype)
