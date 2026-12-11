#pragma once

#include <bit>
#include <new>
#include <cstddef>
#include <utility>
#include <cstdint>
#include <cassert>

template <typename T, std::size_t N = 2048>
class PoolAllocator
{
    static_assert(N > 0, "Pool Allocator must be initalized with at least 1 slot!");

    // Probably can use a union here, either point to the next, or the actual payload val
    union Node
    {
        // Either a pointer to the slot after this
        Node* next;

        // Or the storage the size of T such that storage holds a T
        alignas(T) std::byte storage[sizeof(T)];
    };

    static_assert(alignof(T) <= alignof(Node));

    public:
        PoolAllocator()
        {
            // Initalize the free list here with a m_head
            for(std::size_t i = 0; i < N - 1; i++)
            {   
                m_buffer[i].next = &m_buffer[i+1];
            }

            m_head = &m_buffer[0];
            m_buffer[N-1].next = nullptr;
        }

        PoolAllocator(const PoolAllocator&) = delete;
        PoolAllocator& operator=(const PoolAllocator&) = delete;
        PoolAllocator(PoolAllocator&&) = delete;
        PoolAllocator& operator=(PoolAllocator&&) = delete;

        template <typename ...Args>
        T* allocate(Args&&... args)
        {
            // First make sure we have a slot
            if(m_head == nullptr)
            {
                return nullptr;
            }
            // Store the slot first
            Node* slot = m_head;

            // Advance head
            m_head = m_head->next;

            // Placement new into this slot
            return new (slot) T(std::forward<Args>(args)...);
        }

        void deallocate(T* obj)
        {
            if(!obj) return;

            [[maybe_unused]] auto p     = reinterpret_cast<std::uintptr_t>(obj);
            [[maybe_unused]]auto begin = reinterpret_cast<std::uintptr_t>(m_buffer);
            [[maybe_unused]] auto end   = begin + sizeof(m_buffer);
            assert(p >= begin && p < end && "obj not from this pool");
            assert((p - begin) % sizeof(Node) == 0 && "obj not at a slot boundary");

            // Deallocate
            obj->~T();

            // Return this address back to the front of avalible slots
            Node* n = reinterpret_cast<Node*>(obj);
            n->next = m_head;
            m_head = n;
        }

    private:

        Node m_buffer[N];
        Node* m_head;
};