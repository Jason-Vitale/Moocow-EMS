#pragma once

#include <cstddef>
#include <string_view>
#include <string>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <new>
#include <stdexcept>
#include <thread>
#include <cstring>

namespace Moocow
{

// RAII Wrapper over a region
class ShmRegion {
public:
    static ShmRegion create(std::string_view name, std::size_t bytes);

    static ShmRegion attach(std::string_view name);

    ~ShmRegion();
    ShmRegion(ShmRegion&&) noexcept;

    ShmRegion& operator=(ShmRegion&&) noexcept;

    ShmRegion(const ShmRegion&) = delete;

    ShmRegion& operator=(const ShmRegion&) = delete;

    void* data() noexcept;
    std::size_t size() const noexcept;

private:

    // Named Constructor pattern
    ShmRegion(void* addr, std::size_t size, std::string name, bool owner);

    void* m_addr;
    std::size_t m_size;
    std::string m_name;
    bool m_owner;
};

inline constexpr char kShmMagic[8] = "MOOCOW1";
inline constexpr std::uint32_t kShmVersion  = 1;

struct ShmHeader {
    char magic[8];
    std::uint32_t version;
    std::uint32_t payload_size;
    std::atomic<std::uint32_t> ready;
};

// This should return where the payload starts in this region
/*
    Take the size of T
    Header size rounded up to T's alignment
*/
template <typename T>
constexpr std::size_t payload_offset() noexcept
{
    constexpr std::size_t a = alignof(T);
    return (sizeof(ShmHeader) + a - 1) / a * a;
}

// Bytes to pass to ShmRegion::create for a region holding one T
template <typename T>
constexpr std::size_t region_bytes() noexcept
{
    return payload_offset<T>() + sizeof(T);
}

// Creator which builds header + T in the region, then publish ready = 1
template <typename T>
T& create_in(ShmRegion& r)
{
    if (r.size() < region_bytes<T>())
        throw std::runtime_error("create_in: region too small");

    // Base byte pointer to the start of the shm region
    auto* base = static_cast<std::byte*>(r.data());

    // Header pointer, starting from base
    auto* hdr = new (base) ShmHeader{};

    // memcpy header name into dest, from source, and the size
    std::memcpy(hdr->magic, kShmMagic, sizeof(kShmMagic));

    // Set the header
    hdr->version = kShmVersion;

    // Set the size which is the size of T
    hdr->payload_size = static_cast<std::uint32_t>(sizeof(T));

    // Initilize ready to false
    hdr->ready.store(0, std::memory_order_relaxed);

    // Create a new T, starting at the begining + the size of the header, while
    // Keeping T aligned
    T* obj = new (base + payload_offset<T>()) T{};

    // Finally set ready to true, use release makes all writes above visible to an acquire reader
    hdr->ready.store(1, std::memory_order_release);

    // Return our T (SPSC Queue in our case)
    return *obj;
}

// Attacher which waits for ready, validates, then returns the existing T
template <typename T>
T& attach_to(ShmRegion& r, std::chrono::milliseconds timeout = std::chrono::seconds(5))
{
    // Check that the region size is large enough for a T
    if (r.size() < region_bytes<T>())
        throw std::runtime_error("attach_to region too small");

    // Base byte pointer to the start of the shm region
    auto* base = static_cast<std::byte*>(r.data());

    // Pointer to the header, std::launder = a real ShmHeader lives at this address
    // so stop assuming anything about it and read it fresh
    auto* hdr  = std::launder(reinterpret_cast<ShmHeader*>(base));

    // Set a timeout 5 seconds from now
    const auto deadline = std::chrono::steady_clock::now() + timeout;

    // Attempt to connect for 5 seconds
    while (hdr->ready.load(std::memory_order_acquire) != 1)
    {
        if (std::chrono::steady_clock::now() > deadline)
            throw std::runtime_error("attach_to timed out waiting for creator");
        std::this_thread::yield();
    }

    // Eventually that region is ready, check we connected to the write magic
    if (std::memcmp(hdr->magic, kShmMagic, sizeof(kShmMagic)) != 0)
        throw std::runtime_error("attach_to bad magic (wrong segment)");
    
    // Check versions
    if (hdr->version != kShmVersion)
        throw std::runtime_error("attach_to version mismatch (rebuild both processes)");
    
    // Make sure the payload size is of size T
    if (hdr->payload_size != sizeof(T))
        throw std::runtime_error("attach_to payload size mismatch (different T)");

    // Otherwise we can return this T
    return *std::launder(reinterpret_cast<T*>(base + payload_offset<T>()));
}

} // namespace