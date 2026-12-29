// This file is part of PadOS.
//
// Copyright (c) 2026 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////

#pragma once

#include <stdint.h>
#include <time.h>

#include <sys/pados_error_codes.h>

#include <System/TimeValue.h>

namespace kernel
{

PErrorCode  kaddress_wait(const uint32_t* address, uint32_t expected);
PErrorCode  kaddress_wait_clock(const uint32_t* address, uint32_t expected, clockid_t clockID, TimeValNanos deadline);
PErrorCode  kaddress_wakeup_one(const uint32_t* address);
PErrorCode  kaddress_wakeup_all(const uint32_t* address);

} // namespace kernel
