// This file is part of PadOS.
//
// Copyright (c) 2026 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////

#pragma once

#include <ApplicationServer/ViewID.h>
#include <Ptr/Ptr.h>
#include <Utils/IntrusiveList.h>

class ApplicationServer;
class PServerView;
class PSrvBitmap;
class ServerApplication;

// A render target owns its view tree. Only targets with pending region
// updates are linked into the application server's work list.
class PRenderTarget : public PtrTarget, public PIntrusiveListNode<PRenderTarget>
{
public:
    PRenderTarget(ApplicationServer& server, Ptr<PSrvBitmap> bitmap, ServerApplication* owner, PViewID rootID = INVALID_HANDLE);
    virtual ~PRenderTarget() override;

    ApplicationServer&      GetServer() const { return m_Server; }
    PViewID                 GetRootID() const { return m_RootID; }
    PSrvBitmap*             GetBitmap() const { return ptr_raw_pointer_cast(m_Bitmap); }
    const Ptr<PServerView>& GetRootView() const { return m_RootView; }

    void    UpdateLowestInvalidView(Ptr<PServerView> view);
    void    UpdateRegions();
    void    HandleDisplayDriverReset();

private:
    Ptr<PServerView> GetCommonInvalidView(Ptr<PServerView> current, Ptr<PServerView> added) const;

    ApplicationServer&  m_Server;
    PViewID             m_RootID;
    Ptr<PSrvBitmap>     m_Bitmap;
    Ptr<PServerView>    m_RootView;
    Ptr<PServerView>    m_LowestInvalidView;
};
