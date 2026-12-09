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

        if (producer.try_push(envelope))
        {
            s++;
            id++;
        }

        Envelope env;
        if (consumer.try_pop(env))
        {
            if (env.type == MsgType::OrderAccepted)
            {
                std::cout << "Recieved Ack for: " << env.body.accepted.identity << '\n';
            }
        }

        std::this_thread::sleep_for(std::chrono::seconds(4));
    }
}