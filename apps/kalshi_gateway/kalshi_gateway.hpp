#pragma once

#include <cstdint>
#include <iostream>

#include <moocow/affinity.hpp>
#include <moocow/messages.hpp>
#include <moocow/order.hpp>
#include <moocow/shm_manager.hpp>
#include <moocow/spsc_queue.hpp>

namespace Moocow
{

class KalshiGateway
{
    using Q = SPSCQueue<Envelope, 4096>;

public:
    KalshiGateway()
        : m_fromOm(ShmRegion::attach("om_to_kalshi_gateway")),
          m_consumer(attach_to<Q>(m_fromOm)),
          m_toOm(ShmRegion::attach("kalshi_gateway_to_om")),
          m_producer(attach_to<Q>(m_toOm))
    {}

    void run()
    {
        std::cout << "====Kalshi Gateway====" << std::endl;

        Envelope envelopeIn;

        while (true)
        {
            if (m_consumer.try_pop(envelopeIn))
            {
                switch (envelopeIn.type)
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
        if (++m_seq % 100'000 == 0)
            std::cout << "Gateway received " << m_seq << " orders\n";

        Envelope out{};
        out.seq   = m_seq;
        out.ts_ns = envelopeIn.ts_ns;
        out.type  = MsgType::OrderAccepted;
        out.body.accepted.identity = envelopeIn.body.new_order.identity;
        m_producer.try_push(out);   // OM doesn't read this yet, so failures are fine
    }

    // Declaration order must match the initializer list
    ShmRegion     m_fromOm;
    Q&            m_consumer;
    ShmRegion     m_toOm;
    Q&            m_producer;
    std::uint64_t m_seq = 0;
};

} // namespace Moocow