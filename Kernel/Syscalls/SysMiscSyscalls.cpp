// This file is part of PadOS.
//
// Copyright (c) 2025 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////
// Created: 28.10.2025 23:00

#include <sys/pados_syscalls.h>

#include <gtest/gtest.h>

#include <System/ExceptionHandling.h>
#include <SerialConsole/SerialCommandHandler.h>
#include <Kernel/Misc.h>
#include <Kernel/KNamedObject.h>
#include <Kernel/KAddressValidation.h>
#include <Kernel/Profiler/KGProf.h>

namespace kernel
{

extern "C"
{

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PErrorCode sys_duplicate_handle(handle_id handle, handle_id* outNewHandle)
{
    try
    {
        *outNewHandle = kduplicate_handle_trw(handle);
        return PErrorCode::Success;
    }
    PERROR_CATCH_RET_CODE;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PErrorCode sys_delete_handle(handle_id handle)
{
    try
    {
        kdelete_handle_trw(handle);
        return PErrorCode::Success;
    }
    PERROR_CATCH_RET_CODE;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

bool sys_is_debugger_attached()
{
    return kis_debugger_attached();
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PErrorCode sys_write_backup_register(size_t registerID, uint32_t value)
{
    try
    {
        kwrite_backup_register_trw(registerID, value);
        return PErrorCode::Success;
    }
    PERROR_CATCH_RET_CODE;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PErrorCode sys_read_backup_register(size_t registerID, uint32_t* outValue)
{
    try
    {
        validate_user_write_pointer_trw(outValue);
        *outValue = kread_backup_register_trw(registerID);
        return PErrorCode::Success;
    }
    PERROR_CATCH_RET_CODE;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

bool sys_has_nmi_status()
{
    return khas_nmi_status();
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PErrorCode sys_log_and_clear_nmi_status()
{
    try
    {
        klog_and_clear_nmi_status();
        return PErrorCode::Success;
    }
    PERROR_CATCH_RET_CODE;
}

#ifdef PADOS_MODULE_GPROF_SAMPLING

PErrorCode sys_gprof_start()
{
    return kgprof_start();
}

PErrorCode sys_gprof_stop()
{
    return kgprof_stop();
}

#endif // PADOS_MODULE_GPROF_SAMPLING

#ifdef PADOS_MODULE_UNITTESTS

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PErrorCode sys_run_kernel_unit_tests()
{
    try
    {
        testing::InitGoogleTest();
        return (RUN_ALL_TESTS() == 0) ? PErrorCode::Success : PErrorCode::INVAL;
    }
    PERROR_CATCH_RET_CODE;
}

#endif // PADOS_MODULE_UNITTESTS

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PErrorCode sys_beep_seconds(float duration)
{
    kbeep_seconds(duration);
    return PErrorCode::Success;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PErrorCode sys_add_serial_command_handler(uint32_t command, port_id messagePortID)
{
    SerialCommandHandler::Get().SetHandlerMessagePort(messagePortID);
    return PErrorCode::Success;
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

PErrorCode sys_serial_command_send_data(void* header, size_t headerSize, const void* data, size_t dataSize)
{
    return SerialCommandHandler::Get().SendSerialData(static_cast<SerialProtocol::PacketHeader*>(header), headerSize, data, dataSize) ? PErrorCode::Success : PErrorCode::IO;
}

} // extern "C"

} // namespace kernel
