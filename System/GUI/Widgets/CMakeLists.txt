# This file is part of PadOS.
#
# Copyright (c) 2021 Kurt Skauen
#
# SPDX-License-Identifier: Apache-2.0
###############################################################################

target_sources(PadOS_GUI PRIVATE
	BitmapView.cpp
	Button.cpp
	ButtonBase.cpp
	ButtonGroup.cpp
	CheckBox.cpp
	Control.cpp
	GroupView.cpp
	IconView.cpp
	MVCBaseView.cpp
	MVCBaseViewContentView.cpp
	MVCBaseViewContentView.h
	MVCColumnView.cpp
	MVCColumnViewHeaderView.cpp
	MVCColumnViewHeaderView.h
	MVCColumnViewItemView.cpp
	MVCGridView.cpp
	MVCListView.cpp
	MVCRowLayout.cpp
	ProgressBar.cpp
	RadioButton.cpp
	ScrollableView.cpp
	ScrollBar.cpp
	ScrollView.cpp
	Slider.cpp
	TabView.cpp
	TextBox.cpp
	TextEditView.cpp
	TextView.cpp
)

add_subdirectory(DropdownMenu)
add_subdirectory(ListView)
add_subdirectory(Menu)
