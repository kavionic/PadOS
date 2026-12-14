// This file is part of PadOS.
//
// Copyright (c) 2026 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////

#pragma once

#include <system_error>
#include <utility>

#include <sys/pados_error_codes.h>

// Identifies a failure to decode or dispatch a request before its callback runs.
class PRPCProtocolError : public std::system_error
{
public:
    explicit PRPCProtocolError(PErrorCode error) : std::system_error(std::to_underlying(error), std::generic_category()) {}
};
