#pragma once
#include <cstddef>
#include <cstdint>
#include <type_traits>

namespace Moocow
{

inline constexpr uint16_t kSchemaVersion = 1;

using OrderId = uint64_t;
using InstrumentId = uint64_t;
using Qty = uint32_t;
// Price is in ticks of $0.0001, so 10000 == $1.00 and 5600 == $0.56.
// Kalshi quotes some markets below one cent, so whole cents are not enough.
using Price = uint16_t;
inline constexpr Price kPriceTicksPerDollar = 10000;
using AccountId = uint16_t;
using VenueId = uint16_t;

constexpr OrderId make_id(uint16_t strategy, uint16_t epoch, uint32_t counter)
{
    return (OrderId(strategy) << 48) | (OrderId(epoch) << 32) | OrderId(counter);
}
constexpr uint16_t strategy_of(OrderId id)
{
    return uint16_t(id >> 48);
}
constexpr uint16_t epoch_of(OrderId id)
{
    return uint16_t((id >> 32) & 0xFFFF);
}
constexpr uint32_t counter_of(OrderId id)
{
    return uint32_t(id & 0xFFFFFFFF);
}

static_assert(strategy_of(make_id(3, 7, 42)) == 3);
static_assert(epoch_of(make_id(3, 7, 42)) == 7);
static_assert(counter_of(make_id(3, 7, 42)) == 42);
static_assert(counter_of(make_id(0xFFFF, 0xFFFF, 0xFFFFFFFF)) == 0xFFFFFFFF);

enum class Side : uint8_t
{
    Buy,
    Sell
};
enum class Outcome : uint8_t
{
    Yes,
    No
};
enum class OrdType : uint8_t
{
    Market,
    Limit
};
enum class Tif : uint8_t
{
    Day,
    GTC,
    IOC,
    FOK
};

enum class RejectReason : uint8_t
{
    Unknown,
    UnknownOrder,
    InvalidPrice,
    InvalidQty,
    RiskLimit,
    VenueReject,
    Duplicate,
    NotSupported,
    InvalidState
};

enum class CancelReason : uint8_t
{
    Requested,
    Expired,
    VenueCancelled,
    Risk,
    Unknown
};

enum ModifyMask : uint8_t
{
    ModQty = 1 << 0,
    ModPrice = 1 << 1
};

enum class MsgType : uint8_t
{
    NewOrder,
    CancelOrder,
    ModifyOrder,
    SuspendOrder,
    ResumeOrder,
    OrderAccepted,
    OrderRejected,
    Fill,
    OrderModified,
    ModifyRejected,
    CancelRejected,
    OrderCancelled,
    OrderSuspended,
    OrderResumed
};

struct NewOrderMsg
{
    OrderId identity;
    InstrumentId instrument;
    Qty quantity;
    Price price;
    AccountId account;
    VenueId venue;
    Side side;
    Outcome outcome;
    OrdType ord_type;
    Tif tif;
    uint8_t reserved[2];
};

struct CancelOrderMsg
{
    OrderId identity;
};

struct ModifyOrderMsg
{
    OrderId identity;
    Qty quantity;
    Price price;
    uint8_t mask;
    uint8_t reserved[1];
};

struct SuspendOrderMsg
{
    OrderId identity;
};

struct ResumeOrderMsg
{
    OrderId identity;
};

struct OrderAcceptedMsg
{
    OrderId identity;
    OrderId order_id;
};

struct OrderRejectedMsg
{
    OrderId identity;
    RejectReason reason;
    uint8_t reserved[7];
};

struct FillMsg
{
    OrderId identity;
    Qty fill_qty;
    Qty leaves_qty;
    Price fill_price;
    uint8_t reserved[6];
};

struct OrderModifiedMsg
{
    OrderId identity;
    Qty quantity;
    Qty leaves_qty;
    Price price;
    uint8_t reserved[6];
};

struct ModifyRejectedMsg
{
    OrderId identity;
    RejectReason reason;
    uint8_t reserved[7];
};

struct CancelRejectedMsg
{
    OrderId identity;
    RejectReason reason;
    uint8_t reserved[7];
};

struct OrderCancelledMsg
{
    OrderId identity;
    CancelReason reason;
    uint8_t reserved[7];
};

struct OrderSuspendedMsg
{
    OrderId identity;
};

struct OrderResumedMsg
{
    OrderId identity;
};

struct Envelope
{
    uint64_t seq;
    uint64_t ts_ns;
    MsgType type;
    uint8_t reserved[7];
    union
    {
        NewOrderMsg new_order;
        CancelOrderMsg cancel_order;
        ModifyOrderMsg modify_order;
        SuspendOrderMsg suspend_order;
        ResumeOrderMsg resume_order;
        OrderAcceptedMsg accepted;
        OrderRejectedMsg rejected;
        FillMsg fill;
        OrderModifiedMsg modified;
        ModifyRejectedMsg modify_rejected;
        CancelRejectedMsg cancel_rejected;
        OrderCancelledMsg cancelled;
        OrderSuspendedMsg suspended;
        OrderResumedMsg resumed;
    } body;
};

template <class T>
inline constexpr bool is_wire_v = std::is_trivially_copyable_v<T> && std::is_standard_layout_v<T>;

static_assert(sizeof(NewOrderMsg) == 32);
static_assert(sizeof(CancelOrderMsg) == 8);
static_assert(sizeof(ModifyOrderMsg) == 16);
static_assert(sizeof(SuspendOrderMsg) == 8);
static_assert(sizeof(ResumeOrderMsg) == 8);
static_assert(sizeof(OrderAcceptedMsg) == 16);
static_assert(sizeof(OrderRejectedMsg) == 16);
static_assert(sizeof(FillMsg) == 24);
static_assert(sizeof(OrderModifiedMsg) == 24);
static_assert(sizeof(ModifyRejectedMsg) == 16);
static_assert(sizeof(CancelRejectedMsg) == 16);
static_assert(sizeof(OrderCancelledMsg) == 16);
static_assert(sizeof(OrderSuspendedMsg) == 8);
static_assert(sizeof(OrderResumedMsg) == 8);

static_assert(offsetof(Envelope, body) == 24);
static_assert(sizeof(Envelope) == 56);
static_assert(sizeof(Envelope) <= 64);
static_assert(alignof(Envelope) == 8);

static_assert(is_wire_v<NewOrderMsg>);
static_assert(is_wire_v<CancelOrderMsg>);
static_assert(is_wire_v<ModifyOrderMsg>);
static_assert(is_wire_v<SuspendOrderMsg>);
static_assert(is_wire_v<ResumeOrderMsg>);
static_assert(is_wire_v<OrderAcceptedMsg>);
static_assert(is_wire_v<OrderRejectedMsg>);
static_assert(is_wire_v<FillMsg>);
static_assert(is_wire_v<OrderModifiedMsg>);
static_assert(is_wire_v<ModifyRejectedMsg>);
static_assert(is_wire_v<CancelRejectedMsg>);
static_assert(is_wire_v<OrderCancelledMsg>);
static_assert(is_wire_v<OrderSuspendedMsg>);
static_assert(is_wire_v<OrderResumedMsg>);
static_assert(is_wire_v<Envelope>);

} // namespace Moocow