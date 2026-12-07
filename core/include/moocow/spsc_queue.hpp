#pragma once

#include <cstddef>
#include <atomic>
#include <bit>
#include <new>
#include <type_traits>

namespace Moocow
{

inline constexpr std::size_t kCacheLineSize = 64;

// Enforce N to be a power of 2
template <typename T, size_t N> 
class SPSCQueue
{
    // Static Asserts

    // & (N - 1) gives the same index as % N in one cycle instead of a slower integer division using %
    // for an unsigned index
    static_assert(std::has_single_bit(N), "SPSC Queue must be a power of 2");

    // T must be trivially copyable so it can be safely memcpy'd through
    // shared memory. T must also hold no pointers, each process maps the
    // buffer at a different virtual address, so a pointer is meaningless
    // in the other process. (This checks the first rule)
    static_assert(std::is_trivially_copyable_v<T>, "T must be trivally copyable");

    static_assert(std::atomic<size_t>::is_always_lock_free);
    public:

        SPSCQueue() = default;

        // Non-Copyable/Moveable
        SPSCQueue(const SPSCQueue&) = delete;
        SPSCQueue& operator=(const SPSCQueue&) = delete;
        SPSCQueue(SPSCQueue&&) = delete;
        SPSCQueue& operator=(SPSCQueue&&) = delete;

        // Producer thread
        bool try_push(const T& item) noexcept
        {
            const std::size_t head = m_head.load(std::memory_order_relaxed);

            if (head - m_tailCache == N)
            {
                m_tailCache = m_tail.load(std::memory_order_acquire);
                if (head - m_tailCache == N) return false;
            }

            m_buf[head & (N - 1)] = item;
            m_head.store(head + 1, std::memory_order_release);
            return true;
        }
        
        // Consumer thread
        bool try_pop(T& out) noexcept
        {
            const std::size_t tail = m_tail.load(std::memory_order_relaxed);
            if (tail == m_headCache)
            {
                m_headCache = m_head.load(std::memory_order_acquire);
                if (tail == m_headCache) return false;
            }

            out = m_buf[tail & (N - 1)];
            m_tail.store(tail + 1, std::memory_order_release);
            return true;
        }

        std::size_t size() const noexcept
        {
            const std::size_t tail = m_tail.load(std::memory_order_acquire);
            const std::size_t head = m_head.load(std::memory_order_acquire);

            return head - tail;
        }

        static constexpr std::size_t capacity() noexcept { return N; }

    private:

        // Keep these on their own cache lines

        // Producers cache line, index it writes + cache of the tail
        alignas(std::hardware_destructive_interference_size) std::atomic<size_t> m_head{0};
        std::size_t m_tailCache{0};

        // Consumers cache line, index it writes + cache of the head
        alignas(std::hardware_destructive_interference_size) std::atomic<size_t> m_tail{0};
        std::size_t m_headCache{0};

        alignas(std::hardware_destructive_interference_size) T m_buf[N];
};

}