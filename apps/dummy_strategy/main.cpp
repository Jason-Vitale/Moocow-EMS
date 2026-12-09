#include <iostream>
#include <moocow/messages.hpp>
#include <moocow/shm_manager.hpp>
#include <moocow/spsc_queue.hpp>

#include <chrono>
#include <thread>

using namespace Moocow;

using Q = SPSCQueue<Envelope, 4096>;

int main()
{
    std::cout << "Dummy Strategy" << std::endl;

    // Create a shared memory region to test
    ShmRegion attachSharedMemoryRegion = ShmRegion::attach("moocow_strat1_to_om");
    // In this shared region, we need to grab the queue that lives there
    Q &producer = attach_to<Q>(attachSharedMemoryRegion);

    // Create a shared memory region to test
    ShmRegion orderManagerToStratSharedMemoryRegion = ShmRegion::attach("moocow_om_to_strat1");
    // In this shared region, we need to construct a SPSCQueue
    Q &consumer = attach_to<Q>(orderManagerToStratSharedMemoryRegion);

    uint64_t s = 1;
    uint64_t id = 2;

    while (true)
    {
        Envelope envelope{};
        envelope.seq = s;
        envelope.type = MsgType::NewOrder;
        envelope.body.new_order.identity = id;
        envelope.ts_ns = std::chrono::duration_cast<std::chrono::nanoseconds>(
                             std::chrono::steady_clock::now().time_since_epoch())
                             .count();

        if (producer.try_push(envelope))
        {
            Envelope env;
            while (!consumer.try_pop(env))
            {
            }
            auto delta = std::chrono::duration_cast<std::chrono::nanoseconds>(
                             std::chrono::steady_clock::now().time_since_epoch())
                             .count() -
                         env.ts_ns;
            if (env.type == MsgType::OrderAccepted)
                std::cout << "Received Ack for: " << env.body.accepted.identity << " in " << delta
                          << "ns\n";
            s++;
            id++;
        }

        std::this_thread::sleep_for(std::chrono::seconds(4));
    }
}