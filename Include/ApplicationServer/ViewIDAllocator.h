// This file is part of PadOS.
//
// Copyright (c) 2026 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////

#pragma once

#include <cassert>
#include <utility>
#include <vector>

#include <ApplicationServer/ViewID.h>
#include <System/ExceptionHandling.h>

// The owner serializes access and keeps the registered objects alive.
// A free slot uses the index bits of its ID to link the next FIFO entry.
template<typename TView>
class PViewIDAllocator
{
public:
    PViewID Allocate(TView* view)
    {
        uint32_t index = m_Free.First;

        if (index == EMPTY)
        {
            if (m_Slots.size() > PViewIDs::IndexMask) {
                PERROR_THROW_CODE(PErrorCode::OVERFLOW);
            }
            index = uint32_t(m_Slots.size());
            m_Slots.push_back({view, PViewIDs::GenerationStep | index});
        }
        else
        {
            Slot& slot = m_Slots[index];

            m_Free.First = (index == m_Free.Last) ? EMPTY : (slot.Value & PViewIDs::IndexMask);
            slot.Value = (slot.Value & PViewIDs::GenerationMask) | index;
            slot.View = view;
        }
        return PViewID(m_Slots[index].Value);
    }

    TView* Find(PViewID id) const noexcept
    {
        const uint32_t index = view_id_index(id);

        if (index >= m_Slots.size()) {
            return nullptr;
        }
        const Slot& slot = m_Slots[index];

        return (slot.Value == uint32_t(id)) ? slot.View : nullptr;
    }

    // Release only after the delete has been queued. Exhausted slots wait
    // until all events for earlier generations have crossed the barrier.
    void Release(PViewID id) noexcept
    {
        const uint32_t  index   = view_id_index(id);
        Slot&           slot    = m_Slots[index];

        assert(Find(id) != nullptr);
        slot.View = nullptr;
        slot.Value = view_id_needs_barrier(id) ? PViewIDs::GenerationStep : uint32_t(id) + PViewIDs::GenerationStep;
        Append(view_id_needs_barrier(id) ? m_Pending : m_Free, index);
    }

    bool NeedsBarrier() const noexcept { return m_Pending.First != EMPTY && m_Waiting.First == EMPTY; }

    void BeginBarrier() noexcept
    {
        assert(NeedsBarrier());
        m_Waiting = std::exchange(m_Pending, {});
    }

    void EndBarrier() noexcept
    {
        assert(m_Waiting.First != EMPTY);
        Append(m_Free, m_Waiting.First);
        m_Free.Last = m_Waiting.Last;
        m_Waiting = {};
    }

    // Window IDs travel in the opposite direction. Each final-generation
    // unregistration carries its own acknowledgement from the manager.
    void UnregisterWindow(PViewID id) noexcept
    {
        if (view_id_needs_barrier(id))
        {
            Slot& slot = m_Slots[view_id_index(id)];

            slot.View = nullptr;
            slot.Value = AWAITING_ACK;
        }
        else
        {
            Release(id);
        }
    }

    void AcknowledgeWindow(PViewID id) noexcept
    {
        const uint32_t index = view_id_index(id);

        if (id >= 0 && index < m_Slots.size() && view_id_needs_barrier(id))
        {
            Slot& slot = m_Slots[index];

            if (slot.Value == AWAITING_ACK)
            {
                slot.Value = PViewIDs::GenerationStep;
                Append(m_Free, index);
            }
        }
    }

    void Clear() noexcept
    {
        m_Slots.clear();
        m_Free = {};
        m_Pending = {};
        m_Waiting = {};
    }

private:
    static constexpr uint32_t   EMPTY           = 0xffffffff;
    static constexpr uint32_t   AWAITING_ACK    = 0x80000000;

    struct Slot
    {
        TView*      View;
        uint32_t    Value;
    };

    struct Queue
    {
        uint32_t    First   = EMPTY;
        uint32_t    Last    = EMPTY;
    };

    void Append(Queue& queue, uint32_t index) noexcept
    {
        if (queue.First == EMPTY)
        {
            queue.First = index;
        }
        else
        {
            Slot& last = m_Slots[queue.Last];

            last.Value = (last.Value & PViewIDs::GenerationMask) | index;
        }
        queue.Last = index;
    }

    std::vector<Slot>   m_Slots;
    Queue               m_Free;
    Queue               m_Pending;
    Queue               m_Waiting;
};
