#include <iostream>
#include <moocow/affinity.hpp>
#include <moocow/messages.hpp>
#include <moocow/shm_manager.hpp>
#include <moocow/spsc_queue.hpp>

using namespace Moocow;

using Q = SPSCQueue<Envelope, 4096>;

int main()
{
    std::cout << "====Order Manager Active====" << std::endl;
    pinThreadToCore(1);

    // Create a shared memory region from strat to OM
    ShmRegion stratToOrderManagerSharedMemoryRegion =
        ShmRegion::create("moocow_strat1_to_om", region_bytes<Q>());
    // In this shared region, we need to construct a SPSCQueue
    Q &consumer = create_in<Q>(stratToOrderManagerSharedMemoryRegion);

    // Create a shared memory region to test
    ShmRegion orderManagerToStratSharedMemoryRegion =
        ShmRegion::create("moocow_om_to_strat1", region_bytes<Q>());
    // In this shared region, we need to construct a SPSCQueue
    Q &producer = create_in<Q>(orderManagerToStratSharedMemoryRegion);

    Envelope envelopeIn;
    Envelope envelopeOut{};

    while (true)
    {

        // Spin and read from the region
        if (consumer.try_pop(envelopeIn))
        {
            // For now auto ack
            envelopeOut.type = MsgType::OrderAccepted;
            envelopeOut.body.accepted.identity = envelopeIn.body.new_order.identity;
            envelopeOut.ts_ns = envelopeIn.ts_ns;

            producer.try_push(envelopeOut);
        }
    }
}