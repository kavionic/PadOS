// This file is part of PadOS.
//
// Copyright (c) 2026 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////

#include "MVCBaseViewContentView.h"

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PMVCBaseViewContentView::OnPointerCaptureLost(PPointerID pointerID, PPointerCaptureLostReason reason)
{
    PView::OnPointerCaptureLost(pointerID, reason);
    SignalPointerCaptureLost(pointerID);
}
