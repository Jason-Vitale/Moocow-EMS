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
            const NewOrderMsg& msg = envelopeIn.body.new_order;
            Envelope envelopeOut{};
            envelopeOut.seq   = ++m_outSeq;
            envelopeOut.ts_ns = envelopeIn.ts_ns;

            Order* o = m_allocator->allocate();
            if (!o) [[unlikely]]
            {
                envelopeOut.type = MsgType::OrderRejected;
                envelopeOut.body.rejected.identity = msg.identity;
                envelopeOut.body.rejected.reason   = RejectReason::RiskLimit;
                m_producer.try_push(envelopeOut);
                return;
            }

            o->identity   = msg.identity;
            o->instrument = msg.instrument;
            o->quantity   = msg.quantity;
            o->filled_qty = 0;
            o->price      = msg.price;
            o->account    = msg.account;
            o->venue      = msg.venue;
            o->side       = msg.side;
            o->outcome    = msg.outcome;
            o->ord_type   = msg.ord_type;
            o->tif        = msg.tif;
            o->status     = OrderStatus::New;
            o->ts_ns_time_created = o->ts_ns_last_updated = envelopeIn.ts_ns;

            envelopeOut.type = MsgType::OrderAccepted;
            envelopeOut.body.accepted.identity = msg.identity;
            m_producer.try_push(envelopeOut);

            // Store this order using simple bitwise &
            m_liveOrders[counter_of(o->identity) & m_kLiveMask] = o;

            // Send this new order to the outbound gateway
        }

        // Other private on_action functions
        std::unique_ptr<PoolAllocator<Order, SUPPORTED_ORDERS>> m_allocator;

        static_assert((SUPPORTED_ORDERS & (SUPPORTED_ORDERS - 1)) == 0, "power of 2 for mask indexing");

        static constexpr std::size_t m_kLiveMask = SUPPORTED_ORDERS - 1;

        Order* m_liveOrders[SUPPORTED_ORDERS]{};

        ShmRegion m_stratToOrderManagerSharedMemoryRegion;
        Q& m_consumer;

        ShmRegion m_orderManagerToStratSharedMemoryRegion;
        Q& m_producer;

        uint64_t m_outSeq = 0;
};

} // namespace