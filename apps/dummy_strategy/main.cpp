#include <iostream>
#include <moocow/affinity.hpp>
#include <moocow/messages.hpp>
#include <moocow/shm_manager.hpp>
#include <moocow/spsc_queue.hpp>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <csignal>
#include <cstdint>
#include <vector>

using namespace Moocow;
using Q = SPSCQueue<Envelope, 4096>;

static std::atomic<bool> running{true};
static void on_signal(int)
{
    running.store(false, std::memory_order_relaxed);
}

static inline uint64_t now_ns()
{
    return std::chrono::duration_cast<std::chrono::nanoseconds>(
               std::chrono::steady_clock::now().time_since_epoch())
        .count();
}

int main()
{
    std::signal(SIGINT, on_signal);
    std::signal(SIGTERM, on_signal);

    std::cout << "Dummy Strategy" << std::endl;
    pinThreadToCore(2);

    ShmRegion toOm = ShmRegion::attach("moocow_strat1_to_om");
    Q &producer = attach_to<Q>(toOm);
    ShmRegion fromOm = ShmRegion::attach("moocow_om_to_strat1");
    Q &consumer = attach_to<Q>(fromOm);

    std::vector<int64_t> samples;
    samples.reserve(1'000'000);

    uint64_t s = 1, id = 2;

    while (running.load(std::memory_order_relaxed) && samples.size() < samples.capacity())
    {
        Envelope envelope{};
        envelope.seq = s;
        envelope.type = MsgType::NewOrder;
        envelope.body.new_order.identity = id;
        envelope.ts_ns = now_ns();

        if (!producer.try_push(envelope))
            continue;

        Envelope env;
        while (!consumer.try_pop(env))
            if (!running.load(std::memory_order_relaxed))
                break;
        if (!running.load(std::memory_order_relaxed))
            break;

        if (env.type == MsgType::OrderAccepted)
            samples.push_back(int64_t(now_ns() - env.ts_ns));
        s++;
        id++;
    }

    if (samples.empty())
    {
        std::cout << "no samples\n";
        return 0;
    }

    std::sort(samples.begin(), samples.end());
    auto pct = [&](double p) { return samples[size_t(p * (samples.size() - 1))]; };

    std::cout << "samples: " << samples.size() << '\n'
              << "min:   " << samples.front() << " ns\n"
              << "p50:   " << pct(0.50) << " ns\n"
              << "p90:   " << pct(0.90) << " ns\n"
              << "p99:   " << pct(0.99) << " ns\n"
              << "p99.9: " << pct(0.999) << " ns\n"
              << "max:   " << samples.back() << " ns\n";
}