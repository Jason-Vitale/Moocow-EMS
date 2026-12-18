#pragma once
#include <cstddef>
#include <cstdint>
#include <moocow/messages.hpp>

namespace Moocow
{

enum class OrderStatus : uint8_t
{
    New,
    Cancelled,
    Filled,
    Suspended,
    Ackknowledged,
    Rejected
};

struct Order
{
    // 8 Bytes
    OrderId identity;

    // 8 Bytes
    InstrumentId instrument;

    // 8 each
    uint64_t ts_ns_last_updated;
    uint64_t ts_ns_time_created;

    // 4 Bytes
    Qty quantity;

    // 4 Bytes
    Qty filled_qty;

    // 2 Bytes
    Price price;

    // 2 Bytes
    AccountId account;

    // 2 Bytes
    VenueId venue;

    // 1 Byte
    Side side;

    // 1 Byte
    Outcome outcome;

    // 1 Byte
    OrdType ord_type;

    // 1 Byte
    Tif tif;

    // 1 Byte
    OrderStatus status;

    // Reserved to get to 64
    uint8_t reserved[13];
};

static_assert(sizeof(Moocow::Order) == 64);
static_assert(Moocow::is_wire_v<Moocow::Order>);

} // namespace Moocow