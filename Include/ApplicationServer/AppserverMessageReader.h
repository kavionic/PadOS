// This file is part of PadOS.
//
// Copyright (c) 2026 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////

#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>

#include <ApplicationServer/TransportProtocol.h>

// The caller owns the descriptor and serializes access to the reader.
class PAppserverMessageReader
{
public:
    // A complete message remains valid until the next ReadMessage or Reset.
    // False preserves incomplete input when another read is needed and readMore
    // is false, or when read returns EAGAIN. Other failures throw.
    bool                    ReadMessage(int descriptor, bool readMore = true);
    const AppserverMessage& GetMessage() const;
    void                    Reset();

private:
    static constexpr size_t BUFFER_SIZE = PAPPSERVER_MSG_BUFFER_SIZE;

    std::unique_ptr<uint8_t[]> m_Buffer{new uint8_t[BUFFER_SIZE]};

    size_t  m_ReadOffset    = 0;
    size_t  m_WriteOffset   = 0;
    size_t  m_MessageSize   = 0;
};
