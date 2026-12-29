// This file is part of PadOS.
//
// Copyright (c) 2026 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////

#include <Kernel/KAddressWait.h>
#include <Kernel/Syscalls.h>

namespace kernel
{

extern "C"
{

PErrorCode sys_address_wait(const uint32_t* address, uint32_t expected)
{
    return kaddress_wait(address, expected);
}

PErrorCode sys_address_wait_clock_ns(const uint32_t* address, uint32_t expected, clockid_t clockID, bigtime_t deadline)
{
    return kaddress_wait_clock(address, expected, clockID, TimeValNanos::FromNanoseconds(deadline));
}

PErrorCode sys_address_wakeup_one(const uint32_t* address)
{
    return kaddress_wakeup_one(address);
}

PErrorCode sys_address_wakeup_all(const uint32_t* address)
{
    return kaddress_wakeup_all(address);
}

} // extern "C"

} // namespace kernel
