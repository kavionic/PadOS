// This file is part of PadOS.
//
// Copyright (c) 2018 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////
// Created: 09.04.2018 22:56:33

#pragma once

#include <map>

#include <App/Application.h>
#include <Threads/EventTimer.h>
#include <Utils/Utils.h>
#include <Utils/ValueAnimator.h>
#include <Utils/EasingCurve.h>


class PVirtualKeyboardView;

class WindowManager : public PApplication
{
public:
    WindowManager();
    ~WindowManager();

    virtual void ThreadStarted() override;

private:
    void SlotRegisterView(PViewID windowID, PViewDockType dockType, const PString& name, const PRect& frame);
    void SlotUnregisterView(PViewID windowID);
    void SlotEnableVKeyboard(const PRect& focusViewEditArea, bool numerical);
    void SlotDisableVKeyboard();
    void SlotKeyboardAnimTimer();
    void SlotStyleChanged();

    std::map<PViewID, Ptr<PView>> m_Windows;

    Ptr<PView> m_TopView;
    Ptr<PView> m_DesktopView;
    Ptr<PView> m_SidebarView;
    Ptr<PView> m_ClientsView;

    Ptr<PVirtualKeyboardView>        m_KeyboardView;
    bool                                m_IsKeyboardActive = false;
    PEventTimer                          m_KeyboardAnimTimer;
    PValueAnimator<float, PEasingCurve>   m_KeyboardAnimator;
    PValueAnimator<float, PEasingCurve>   m_TargetAnimator;

    WindowManager(const WindowManager&) = delete;
    WindowManager& operator=(const WindowManager&) = delete;
};
