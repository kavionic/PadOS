// This file is part of PadOS.
//
// Copyright (c) 2026 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////

#pragma once

#include <cstddef>
#include <cstdint>

static constexpr size_t PAPPSERVER_MSG_BUFFER_SIZE = 1024 * 8;

namespace PAppserverTransport
{
    static constexpr char   DIRECTORY_PATH[]    = "/fifo";
    static constexpr char   REGISTRATION_PATH[] = "/fifo/appserver";
    static constexpr char   REQUEST_FIFO_NAME[] = "requests";
    static constexpr char   REPLY_FIFO_NAME[]   = "replies";
    static constexpr char   EVENT_FIFO_NAME[]   = "events";
}

struct AppserverMessage
{
    uint32_t    Length;
    int32_t     Code;
};

static_assert(sizeof(AppserverMessage) == 8);

static constexpr size_t PAPPSERVER_MSG_PAYLOAD_SIZE = PAPPSERVER_MSG_BUFFER_SIZE - sizeof(AppserverMessage);
