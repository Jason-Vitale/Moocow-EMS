#include <moocow/shm_manager.hpp>

// For O_* constants
#include <fcntl.h>

// For shm_open, mmap
#include <sys/mman.h>

#include <stdexcept>

// For mode constants
#include <sys/stat.h>

// For ftruncate, close
#include <cstddef>
#include <cstring>
#include <iostream>
#include <string_view>
#include <unistd.h>

namespace Moocow
{

ShmRegion::ShmRegion(void *addr, std::size_t size, std::string name, bool owner)
{
    m_addr = addr;
    m_size = size;
    m_name = name;
    m_owner = owner;
}

ShmRegion ShmRegion::create(std::string_view name, std::size_t bytes)
{

    std::string n{name};

    // 1. Open
    int file_descriptor = shm_open(n.c_str(), O_CREAT | O_RDWR, 0666);
    if (file_descriptor == -1)
    {
        perror("shm_open");
        throw std::runtime_error("shm_open failed");
    }

    // 2. Set size
    if (ftruncate(file_descriptor, bytes) == -1)
    {
        perror("ftruncate");
        close(file_descriptor);
        throw std::runtime_error("ftruncate failed");
    }

    // 3. Map the object into the virtual address space
    void *ptr = mmap(nullptr, bytes, PROT_READ | PROT_WRITE, MAP_SHARED, file_descriptor, 0);
    if (ptr == MAP_FAILED)
    {
        perror("mmap");
        close(file_descriptor);
        throw std::runtime_error("mmap failed");
    }

    close(file_descriptor);

    return ShmRegion(ptr, bytes, n, true);
}

ShmRegion ShmRegion::attach(std::string_view name)
{
    // Open the existing except we do not pass in O_CREAT
    // O_RDONLY == Read Only
    std::string n{name};

    int file_descriptor = shm_open(n.c_str(), O_RDWR, 0666);
    if (file_descriptor == -1)
    {
        perror("shm_open");
        throw std::runtime_error("shm_open failed");
    }

    // Size is already set, we can skip to mapping this, but lets
    // grab it so its not hard coded
    // 2. Query the size of the shared memory region

    struct stat shm_stat;
    if (fstat(file_descriptor, &shm_stat) == -1)
    {
        perror("fstat");
        close(file_descriptor);
        throw std::runtime_error("fstat failed to get existing region size");
    }

    size_t size = static_cast<size_t>(shm_stat.st_size);
    if (size == 0)
    {
        close(file_descriptor);
        throw std::runtime_error("existing region not sized yet!");
    }

    // map our region to our own virtual memory
    void *ptr = mmap(nullptr, size, PROT_READ | PROT_WRITE, MAP_SHARED, file_descriptor, 0);
    if (ptr == MAP_FAILED)
    {
        perror("mmap");
        close(file_descriptor);
        throw std::runtime_error("mmap failed");
    }

    close(file_descriptor);

    return ShmRegion(ptr, size, n, false);
}

ShmRegion::ShmRegion(ShmRegion &&other) noexcept
{
    // Valid but unspecified state

    // First we take over its memory, then null it out
    m_addr = other.m_addr;
    m_size = other.m_size;
    m_name = std::move(other.m_name);
    m_owner = other.m_owner;

    other.m_addr = nullptr;
    other.m_size = 0;
    other.m_name = "";
    other.m_owner = false;
}

ShmRegion &ShmRegion::operator=(ShmRegion &&other) noexcept
{
    if (this == &other)
        return *this;

    // We might own something so umap, and if we are the owner shm_unlink
    if (m_addr != nullptr)
    {
        munmap(m_addr, m_size);

        if (m_owner)
        {
            shm_unlink(m_name.c_str());
        }
    }

    m_addr = other.m_addr;
    m_size = other.m_size;
    m_name = std::move(other.m_name);
    m_owner = other.m_owner;

    other.m_addr = nullptr;
    other.m_size = 0;
    other.m_name = "";
    other.m_owner = false;

    return *this;
}

ShmRegion::~ShmRegion()
{
    if (m_addr != nullptr)
    {
        // Then we are clear to unmap
        munmap(m_addr, m_size);
    }

    if (m_owner)
    {
        shm_unlink(m_name.c_str());
    }
}

void *ShmRegion::data() noexcept
{
    return m_addr;
}

std::size_t ShmRegion::size() const noexcept
{
    return m_size;
}

} // namespace Moocow
