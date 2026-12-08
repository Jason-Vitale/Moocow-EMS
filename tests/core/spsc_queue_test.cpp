#include <gtest/gtest.h>
#include <moocow/spsc_queue.hpp>

#include <cstdint>
#include <memory>
#include <thread>

namespace
{
using Moocow::SPSCQueue;

// ---------- Single-threaded: index logic ----------

TEST(SPSCQueue, CapacityIsN)
{
    static_assert(SPSCQueue<int, 8>::capacity() == 8);
    static_assert(SPSCQueue<int, 1024>::capacity() == 1024);
}

TEST(SPSCQueue, NewQueueIsEmpty)
{
    SPSCQueue<int, 8> q;
    int out = -1;
    EXPECT_FALSE(q.try_pop(out));
    EXPECT_EQ(out, -1) << "failed try_pop must not write to out";
    EXPECT_EQ(q.size(), 0u);
}

TEST(SPSCQueue, PushThenPop)
{
    SPSCQueue<int, 8> q;
    int out = 0;
    ASSERT_TRUE(q.try_push(42));
    ASSERT_TRUE(q.try_pop(out));
    EXPECT_EQ(out, 42);
    EXPECT_FALSE(q.try_pop(out));
}

TEST(SPSCQueue, PopsInFifoOrder)
{
    SPSCQueue<int, 8> q;
    for (int i = 0; i < 5; ++i)
        ASSERT_TRUE(q.try_push(i));
    for (int i = 0; i < 5; ++i)
    {
        int out = -1;
        ASSERT_TRUE(q.try_pop(out));
        EXPECT_EQ(out, i);
    }
}

TEST(SPSCQueue, PushFailsWhenFullAndLeavesNoTrace)
{
    constexpr std::size_t N = 8;
    SPSCQueue<int, N> q;
    for (std::size_t i = 0; i < N; ++i)
        ASSERT_TRUE(q.try_push(static_cast<int>(i))) << "push #" << i << " failed early";

    EXPECT_FALSE(q.try_push(999));
    EXPECT_FALSE(q.try_push(999));

    int out = -1;
    ASSERT_TRUE(q.try_pop(out));
    EXPECT_EQ(out, 0);
    EXPECT_TRUE(q.try_push(100));
    EXPECT_FALSE(q.try_push(101));

    for (std::size_t i = 1; i < N; ++i)
    {
        ASSERT_TRUE(q.try_pop(out));
        EXPECT_EQ(out, static_cast<int>(i));
    }
    ASSERT_TRUE(q.try_pop(out));
    EXPECT_EQ(out, 100);
    EXPECT_FALSE(q.try_pop(out));
}

TEST(SPSCQueue, CapacityOfOne)
{
    SPSCQueue<int, 1> q;
    int out = 0;
    for (int i = 0; i < 10; ++i)
    {
        ASSERT_TRUE(q.try_push(i));
        ASSERT_FALSE(q.try_push(i));
        ASSERT_TRUE(q.try_pop(out));
        ASSERT_EQ(out, i);
        ASSERT_FALSE(q.try_pop(out));
    }
}

TEST(SPSCQueue, WrapsAroundManyTimes)
{
    constexpr std::size_t N = 4;
    SPSCQueue<std::uint64_t, N> q;
    std::uint64_t next_push = 0, next_pop = 0;

    for (int round = 0; round < 1000; ++round)
    {
        for (int i = 0; i < 3; ++i)
            if (q.try_push(next_push))
                ++next_push;
        for (int i = 0; i < 2; ++i)
        {
            std::uint64_t out = 0;
            if (q.try_pop(out))
            {
                ASSERT_EQ(out, next_pop) << "out of order at round " << round;
                ++next_pop;
            }
        }
    }
    std::uint64_t out = 0;
    while (q.try_pop(out))
        ASSERT_EQ(out, next_pop++);

    EXPECT_EQ(next_pop, next_push);
    EXPECT_GT(next_push, 100 * N);
}

TEST(SPSCQueue, SizeTracksPushesAndPops)
{
    SPSCQueue<int, 8> q;
    int out = 0;
    EXPECT_EQ(q.size(), 0u);
    q.try_push(1);
    EXPECT_EQ(q.size(), 1u);
    q.try_push(2);
    q.try_push(3);
    EXPECT_EQ(q.size(), 3u);
    q.try_pop(out);
    EXPECT_EQ(q.size(), 2u);
    q.try_pop(out);
    q.try_pop(out);
    EXPECT_EQ(q.size(), 0u);
    for (int i = 0; i < 8; ++i)
        q.try_push(i);
    EXPECT_EQ(q.size(), 8u);
}

TEST(SPSCQueue, CarriesStructsIntact)
{
    struct Order
    {
        std::uint64_t id;
        std::int64_t price_ticks;
        std::uint32_t qty;
        char side;
        char symbol[16];
    };
    SPSCQueue<Order, 4> q;
    const Order in{.id = 7, .price_ticks = -55, .qty = 100, .side = 'B', .symbol = "KXFED-26DEC"};
    ASSERT_TRUE(q.try_push(in));

    Order out{};
    ASSERT_TRUE(q.try_pop(out));
    EXPECT_EQ(out.id, in.id);
    EXPECT_EQ(out.price_ticks, in.price_ticks);
    EXPECT_EQ(out.qty, in.qty);
    EXPECT_EQ(out.side, in.side);
    EXPECT_STREQ(out.symbol, in.symbol);
}

// ---------- Two threads: memory ordering ----------

// TSan is ~10x slower, so send fewer items under it
#if defined(__has_feature)
#if __has_feature(thread_sanitizer)
#define MOOCOW_TSAN 1
#endif
#endif
#ifdef MOOCOW_TSAN
constexpr std::uint64_t kItems = 1'000'000;
#else
constexpr std::uint64_t kItems = 10'000'000;
#endif

template <std::size_t N> void sequenced_stress(std::uint64_t count)
{
    auto q = std::make_unique<SPSCQueue<std::uint64_t, N>>();

    std::thread producer(
        [&q, count]
        {
            for (std::uint64_t i = 0; i < count; ++i)
                while (!q->try_push(i))
                {
                }
        });

    std::uint64_t mismatches = 0, bad_at = 0, bad_val = 0;
    for (std::uint64_t expected = 0; expected < count; ++expected)
    {
        std::uint64_t out = 0;
        while (!q->try_pop(out))
        {
        }
        if (out != expected && mismatches++ == 0)
        {
            bad_at = expected;
            bad_val = out;
        }
    }
    producer.join();

    EXPECT_EQ(mismatches, 0u) << "first mismatch: expected " << bad_at << " got " << bad_val;
    std::uint64_t extra;
    EXPECT_FALSE(q->try_pop(extra));
}

TEST(SPSCQueueStress, TinyQueue)
{
    sequenced_stress<4>(kItems);
}
TEST(SPSCQueueStress, LargeQueue)
{
    sequenced_stress<65536>(kItems);
}

} // namespace