#include <iostream>
#include <cstdint>
#include <moocow/affinity.hpp>
#include <moocow/messages.hpp>
#include <moocow/order.hpp>
#include <moocow/pool_allocator.hpp>
#include <moocow/shm_manager.hpp>
#include <moocow/spsc_queue.hpp>

namespace Moocow
{

class OrderManager
{
    using Q = SPSCQueue<Envelope, 4096>;
    static constexpr std::size_t SUPPORTED_ORDERS = 4096;

    public:
        OrderManager()
        : m_allocator(std::make_unique<PoolAllocator<Order, SUPPORTED_ORDERS>>()),
            m_stratToOrderManagerSharedMemoryRegion(ShmRegion::create("moocow_strat1_to_om", region_bytes<Q>())),
            m_consumer(create_in<Q>(m_stratToOrderManagerSharedMemoryRegion)),
            m_orderManagerToStratSharedMemoryRegion(ShmRegion::create("moocow_om_to_strat1", region_bytes<Q>())),
            m_producer(create_in<Q>(m_orderManagerToStratSharedMemoryRegion))
        {}

        void run()
        {
            std::cout << "====Order Manager Active====" << std::endl;

            Envelope envelopeIn;

            while (true)
            {
                // Spin and read from the region
                if (m_consumer.try_pop(envelopeIn))
                {
                    switch(envelopeIn.type)
                    {
                        case MsgType::NewOrder:
                            onNewOrder(envelopeIn);
                            break;
                        default:
                            break;
                    }
                }
            }
        }

    private:

        void onNewOrder(const Envelope& envelopeIn)
        {
            Envelope envelopeOut{};

            Order* o = m_allocator->allocate();
            envelopeOut.type = MsgType::OrderAccepted;
            envelopeOut.body.accepted.identity = envelopeIn.body.new_order.identity;
            envelopeOut.ts_ns = envelopeIn.ts_ns;
            
            m_producer.try_push(envelopeOut);
        }
        // Other private on_action functions
        std::unique_ptr<PoolAllocator<Order, SUPPORTED_ORDERS>> m_allocator;

        ShmRegion m_stratToOrderManagerSharedMemoryRegion;
        Q& m_consumer;

        ShmRegion m_orderManagerToStratSharedMemoryRegion;
        Q& m_producer;
};

} // namespace