// This file is part of PadOS.
//
// Copyright (c) 2026 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////

#include <utility>

#include <ApplicationServer/ApplicationServer.h>
#include <ApplicationServer/Fonts/ServerFontInstance.h>
#include <ApplicationServer/ServerBitmap.h>
#include <System/ExceptionHandling.h>

#include "RenderTarget.h"
#include "ServerView.h"

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PRenderTarget::PRenderTarget(ApplicationServer& server, Ptr<PSrvBitmap> bitmap, ServerApplication* owner)
    : m_Bitmap(std::move(bitmap))
{
    const PServerBrush  background{PBrushData()};
    PViewFullState      state;

    state.Name = (owner == nullptr) ? "::topview::" : "::bitmap::";
    state.Frame = PRect(PPoint(0.0f), PPoint(m_Bitmap->m_Size));
    state.CapStyle = PCapStyle::Square;
    state.FgColor = PColor(0);
    m_RootView = ptr_new<PServerView>(*this, state, nullptr, background, background);
    m_RootView->SetClientHandle(INVALID_HANDLE, owner);
    if (!server.RegisterView(m_RootView)) {
        PERROR_THROW_CODE(PErrorCode::NOMEM);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PRenderTarget::~PRenderTarget()
{
    if (IsListMember()) {
        GetList()->Remove(this);
    }
    PLooper* looper = m_RootView->GetLooper();
    if (looper != nullptr) {
        looper->RemoveHandler(m_RootView);
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PRenderTarget::UpdateLowestInvalidView(Ptr<PServerView> view)
{
    if (m_LowestInvalidView == nullptr) {
        m_LowestInvalidView = std::move(view);
    } else {
        m_LowestInvalidView = GetCommonInvalidView(m_LowestInvalidView, std::move(view));
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PRenderTarget::UpdateRegions()
{
    m_LowestInvalidView->UpdateRegions();
    m_LowestInvalidView = nullptr;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PRenderTarget::HandleDisplayDriverReset()
{
    if (IsListMember()) {
        GetList()->Remove(this);
    }
    m_LowestInvalidView = nullptr;
    m_RootView->HandleDisplayDriverReset();
    m_RootView->UpdateRegions(false);
    m_RootView->Invalidate(true);
    m_RootView->FlushPendingDamage();
}

///////////////////////////////////////////////////////////////////////////////
/// Rebuild from the deepest ancestor covering all changed subtrees. Screen
/// windows can be registered before the window manager has linked them.
///
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

Ptr<PServerView> PRenderTarget::GetCommonInvalidView(Ptr<PServerView> current, Ptr<PServerView> added) const
{
    while (current != nullptr && current->GetLevel() > added->GetLevel()) {
        current = current->GetParent();
    }
    while (current != nullptr && added != nullptr && added->GetLevel() > current->GetLevel()) {
        added = added->GetParent();
    }
    while (current != nullptr && added != nullptr && current != added)
    {
        current = current->GetParent();
        added = added->GetParent();
    }
    return (current != nullptr && current == added) ? current : m_RootView;
}
