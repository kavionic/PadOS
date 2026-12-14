// This file is part of PadOS.
//
// Copyright (c) 2026 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////

#include <cassert>
#include <cerrno>
#include <cstring>

#include <unistd.h>

#include <ApplicationServer/AppserverMessageReader.h>
#include <System/ExceptionHandling.h>

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

bool PAppserverMessageReader::ReadMessage(int descriptor, bool readMore)
{
    if (m_MessageSize != 0)
    {
        m_ReadOffset += m_MessageSize;
        m_MessageSize = 0;
        if (m_ReadOffset == m_WriteOffset) {
            Reset();
        }
    }
    for (;;)
    {
        const size_t available = m_WriteOffset - m_ReadOffset;
        if (available >= sizeof(AppserverMessage))
        {
            const AppserverMessage& message = *reinterpret_cast<const AppserverMessage*>(m_Buffer.get() + m_ReadOffset);
            if (message.Length < sizeof(AppserverMessage) || message.Length > BUFFER_SIZE || message.Length % alignof(AppserverMessage) != 0) {
                PERROR_THROW_CODE(PErrorCode::INVAL);
            }
            if (message.Length <= available)
            {
                m_MessageSize = message.Length;
                return true;
            }
        }
        if (!readMore) {
            return false;
        }
        if (m_ReadOffset != 0)
        {
            std::memmove(m_Buffer.get(), m_Buffer.get() + m_ReadOffset, available);
            m_ReadOffset = 0;
            m_WriteOffset = available;
        }
        const ssize_t count = read(descriptor, m_Buffer.get() + m_WriteOffset, BUFFER_SIZE - m_WriteOffset);
        if (count > 0) {
            m_WriteOffset += size_t(count);
        } else if (count == 0) {
            PERROR_THROW_CODE(PErrorCode::PIPE);
        } else if (errno == EINTR) {
            continue;
        } else if (errno == EAGAIN) {
            return false;
        } else {
            PERROR_THROW_CODE(PErrorCode(errno));
        }
    }
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

const AppserverMessage& PAppserverMessageReader::GetMessage() const
{
    assert(m_MessageSize != 0);
    return *reinterpret_cast<const AppserverMessage*>(m_Buffer.get() + m_ReadOffset);
}

///////////////////////////////////////////////////////////////////////////////
/// \author Kurt Skauen
///////////////////////////////////////////////////////////////////////////////

void PAppserverMessageReader::Reset()
{
    m_ReadOffset = 0;
    m_WriteOffset = 0;
    m_MessageSize = 0;
}
