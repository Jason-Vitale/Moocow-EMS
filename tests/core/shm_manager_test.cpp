#include <gtest/gtest.h>
#include <moocow/shm_manager.hpp>
#include <moocow/spsc_queue.hpp>

#include <fcntl.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <unistd.h>

#include <chrono>
#include <string>
#include <utility>

using namespace Moocow;
using Q = SPSCQueue<int, 64>;

namespace
{
// Unique per test process so parallel ctest runs don't collide (<=31 chars on macOS)
std::string unique_name(const char *tag)
{
    return "/mc_" + std::string(tag) + "_" + std::to_string(getpid());
}
} // namespace

TEST(ShmRegion, CreateGivesRequestedSize)
{
    auto r = ShmRegion::create(unique_name("size"), 4096);
    EXPECT_NE(r.data(), nullptr);
    EXPECT_EQ(r.size(), 4096u);
}

TEST(ShmRegion, AttachSeesCreatorsBytes)
{
    const auto name = unique_name("bytes");
    auto owner = ShmRegion::create(name, 4096);
    static_cast<char *>(owner.data())[100] = 'X';

    auto peer = ShmRegion::attach(name);
    EXPECT_NE(peer.data(), owner.data()) << "separate mappings";
    EXPECT_EQ(static_cast<char *>(peer.data())[100], 'X');
}

TEST(ShmRegion, AttachToMissingThrows)
{
    EXPECT_ANY_THROW(ShmRegion::attach(unique_name("missing")));
}

TEST(ShmRegion, OwnerUnlinksOnDestruction)
{
    const auto name = unique_name("unlink");
    {
        auto r = ShmRegion::create(name, 4096);
    }
    EXPECT_ANY_THROW(ShmRegion::attach(name)) << "segment should be gone";
}

TEST(ShmRegion, CreateReplacesStaleSegment)
{
    const auto name = unique_name("stale");
    int fd = shm_open(name.c_str(), O_CREAT | O_RDWR, 0600);
    ASSERT_NE(fd, -1);
    close(fd);

    EXPECT_NO_THROW({ auto r = ShmRegion::create(name, 4096); });
}

TEST(ShmRegion, MoveTransfersOwnership)
{
    const auto name = unique_name("move");
    auto a = ShmRegion::create(name, 4096);
    void *addr = a.data();

    ShmRegion b = std::move(a);
    EXPECT_EQ(b.data(), addr);
    EXPECT_EQ(a.data(), nullptr) << "moved-from must not own the mapping";

    ShmRegion c = ShmRegion::create(unique_name("move2"), 4096);
    c = std::move(b); // c drops its old region, takes b's
    EXPECT_EQ(c.data(), addr);
    EXPECT_NO_THROW(ShmRegion::attach(name)) << "still alive while c owns it";
}

TEST(ShmTyped, CreateInThenAttachToSharesQueue)
{
    const auto name = unique_name("queue");
    auto owner = ShmRegion::create(name, region_bytes<Q>());
    Q &prod = create_in<Q>(owner);

    auto peer = ShmRegion::attach(name);
    Q &cons = attach_to<Q>(peer);

    for (int i = 0; i < 10; ++i)
        ASSERT_TRUE(prod.try_push(i));
    for (int i = 0; i < 10; ++i)
    {
        int out = -1;
        ASSERT_TRUE(cons.try_pop(out));
        EXPECT_EQ(out, i);
    }
}

TEST(ShmTyped, PayloadIsCacheLineAligned)
{
    auto r = ShmRegion::create(unique_name("align"), region_bytes<Q>());
    Q &q = create_in<Q>(r);
    EXPECT_EQ(reinterpret_cast<std::uintptr_t>(&q) % alignof(Q), 0u);
}

TEST(ShmTyped, CreateInRejectsTooSmallRegion)
{
    auto r = ShmRegion::create(unique_name("small"), 16);
    EXPECT_ANY_THROW(create_in<Q>(r));
}

TEST(ShmTyped, AttachToTimesOutIfNeverReady)
{
    const auto name = unique_name("notready");
    auto owner = ShmRegion::create(name, region_bytes<Q>());
    auto peer = ShmRegion::attach(name);
    EXPECT_ANY_THROW(attach_to<Q>(peer, std::chrono::milliseconds(50)));
}

TEST(ShmTyped, AttachToRejectsWrongType)
{
    using Other = SPSCQueue<long long, 64>;
    const auto name = unique_name("wrongtype");
    auto owner = ShmRegion::create(name, region_bytes<Other>());
    create_in<Other>(owner);

    auto peer = ShmRegion::attach(name);
    EXPECT_ANY_THROW(attach_to<Q>(peer));
}

TEST(ShmTyped, AttachToRejectsBadMagic)
{
    const auto name = unique_name("magic");
    auto owner = ShmRegion::create(name, region_bytes<Q>());
    create_in<Q>(owner);
    static_cast<char *>(owner.data())[0] = 'Z';

    auto peer = ShmRegion::attach(name);
    EXPECT_ANY_THROW(attach_to<Q>(peer));
}

TEST(ShmTyped, WorksAcrossRealProcesses)
{
    const auto name = unique_name("fork");
    auto owner = ShmRegion::create(name, region_bytes<Q>());
    Q &prod = create_in<Q>(owner);

    pid_t pid = fork();
    ASSERT_NE(pid, -1);

    if (pid == 0)
    {
        try
        {
            auto peer = ShmRegion::attach(name);
            Q &cons = attach_to<Q>(peer);
            for (int i = 0; i < 1000; ++i)
            {
                int out = -1;
                while (!cons.try_pop(out))
                {
                }
                if (out != i)
                    _exit(1);
            }
            _exit(0);
        }
        catch (...)
        {
            _exit(2);
        }
    }

    for (int i = 0; i < 1000; ++i)
        while (!prod.try_push(i))
        {
        }

    int status = 0;
    waitpid(pid, &status, 0);
    ASSERT_TRUE(WIFEXITED(status));
    EXPECT_EQ(WEXITSTATUS(status), 0) << "1 = out of order, 2 = attach failed";
}