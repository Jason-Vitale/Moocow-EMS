#include <gtest/gtest.h>
#include <order_handler.hpp>
#include <sim_venue.hpp>

#include <string>
#include <vector>

using namespace Moocow;
using namespace Moocow::Kalshi;

namespace
{
// Records every call and answers with whatever the test queued up.
struct FakeVenue final : Venue
{
    struct Call
    {
        std::string method, path, query, body;
    };
    std::vector<Call> calls;
    std::vector<Response> replies;

    Response request(std::string_view m, std::string_view p, std::string_view q,
                     std::string_view b) override
    {
        calls.push_back({std::string(m), std::string(p), std::string(q), std::string(b)});
        Response r = replies.front();
        replies.erase(replies.begin());
        return r;
    }
};

struct Collect
{
    std::vector<Envelope> *out;
    void operator()(const Envelope &e) const { out->push_back(e); }
};

Envelope newOrder(OrderId id, Side side, Outcome outcome, Price px, Qty qty, Tif tif = Tif::GTC)
{
    Envelope e{};
    e.type = MsgType::NewOrder;
    e.ts_ns = 42;
    auto &m = e.body.new_order;
    m.identity = id;
    m.instrument = 1;
    m.quantity = qty;
    m.price = px;
    m.side = side;
    m.outcome = outcome;
    m.ord_type = OrdType::Limit;
    m.tif = tif;
    return e;
}

Envelope cancel(OrderId id)
{
    Envelope e{};
    e.type = MsgType::CancelOrder;
    e.body.cancel_order.identity = id;
    return e;
}

class OrderHandlerTest : public ::testing::Test
{
  protected:
    OrderHandlerTest() { instruments.add(1, "KXTEST-26DEC"); }

    FakeVenue venue;
    InstrumentMap instruments;
    std::vector<Envelope> out;
    OrderHandler<Collect> handler{venue, instruments, RiskLimits{100}, Collect{&out}};
};
} // namespace

TEST_F(OrderHandlerTest, RestingOrderIsAcceptedAndCanBeCancelled)
{
    venue.replies.push_back(
        {201,
         R"({"order_id":"abc-123","fill_count":"0.00","remaining_count":"10.00","ts_ms":1})",
         {}});
    handler.onMessage(newOrder(9, Side::Buy, Outcome::Yes, 5600, 10));

    ASSERT_EQ(venue.calls.size(), 1u);
    EXPECT_EQ(venue.calls[0].method, "POST");
    EXPECT_EQ(venue.calls[0].path, "/trade-api/v2/portfolio/events/orders");
    EXPECT_NE(venue.calls[0].body.find(R"("client_order_id":"9")"), std::string::npos);

    ASSERT_EQ(out.size(), 1u);
    EXPECT_EQ(out[0].type, MsgType::OrderAccepted);
    EXPECT_EQ(out[0].body.accepted.identity, 9u);
    EXPECT_EQ(out[0].ts_ns, 42u);
    EXPECT_EQ(handler.liveOrders(), 1u);

    venue.replies.push_back({200, R"({"order_id":"abc-123","reduced_by":"10.00","ts_ms":2})", {}});
    handler.onMessage(cancel(9));
    ASSERT_EQ(venue.calls.size(), 2u);
    EXPECT_EQ(venue.calls[1].method, "DELETE");
    EXPECT_EQ(venue.calls[1].path, "/trade-api/v2/portfolio/events/orders/abc-123");
    EXPECT_EQ(venue.calls[1].query, "market_ticker=KXTEST-26DEC");
    ASSERT_EQ(out.size(), 2u);
    EXPECT_EQ(out[1].type, MsgType::OrderCancelled);
    EXPECT_EQ(out[1].body.cancelled.reason, CancelReason::Requested);
    EXPECT_EQ(handler.liveOrders(), 0u);
}

TEST_F(OrderHandlerTest, IocPartialFillReportsFillThenCancel)
{
    venue.replies.push_back({201,
                             R"({"order_id":"x","fill_count":"4.00","remaining_count":"6.00",)"
                             R"("average_fill_price":"0.7000","ts_ms":1})",
                             {}});
    // Buy NO at 0.30 is sent as a YES ask at 0.70; the fill comes back at the NO price.
    handler.onMessage(newOrder(5, Side::Buy, Outcome::No, 3000, 10, Tif::IOC));

    ASSERT_EQ(out.size(), 3u);
    EXPECT_EQ(out[0].type, MsgType::OrderAccepted);
    EXPECT_EQ(out[1].type, MsgType::Fill);
    EXPECT_EQ(out[1].body.fill.fill_qty, 4u);
    EXPECT_EQ(out[1].body.fill.leaves_qty, 6u);
    EXPECT_EQ(out[1].body.fill.fill_price, 3000);
    EXPECT_EQ(out[2].type, MsgType::OrderCancelled);
    EXPECT_EQ(out[2].body.cancelled.reason, CancelReason::Expired);
    EXPECT_EQ(handler.liveOrders(), 0u);
}

TEST_F(OrderHandlerTest, VenueRejectIsPassedBack)
{
    venue.replies.push_back({400, R"({"code":"insufficient_balance","message":"no"})", {}});
    handler.onMessage(newOrder(5, Side::Buy, Outcome::Yes, 5600, 10));
    ASSERT_EQ(out.size(), 1u);
    EXPECT_EQ(out[0].type, MsgType::OrderRejected);
    EXPECT_EQ(out[0].body.rejected.reason, RejectReason::RiskLimit);
}

TEST_F(OrderHandlerTest, LocalChecksRejectWithoutCallingKalshi)
{
    handler.onMessage(newOrder(1, Side::Buy, Outcome::Yes, 5600, 101)); // over max qty
    auto unknown = newOrder(2, Side::Buy, Outcome::Yes, 5600, 1);
    unknown.body.new_order.instrument = 99;
    handler.onMessage(unknown);
    handler.onMessage(cancel(3)); // never seen

    EXPECT_TRUE(venue.calls.empty());
    ASSERT_EQ(out.size(), 3u);
    EXPECT_EQ(out[0].body.rejected.reason, RejectReason::RiskLimit);
    EXPECT_EQ(out[1].body.rejected.reason, RejectReason::NotSupported);
    EXPECT_EQ(out[2].type, MsgType::CancelRejected);
    EXPECT_EQ(out[2].body.cancel_rejected.reason, RejectReason::UnknownOrder);
}

TEST(SimVenue, RestsOrdersAndCancels)
{
    SimVenue sim;
    InstrumentMap instruments;
    instruments.add(1, "T");
    std::vector<Envelope> out;
    OrderHandler<Collect> handler{sim, instruments, RiskLimits{}, Collect{&out}};

    handler.onMessage(newOrder(1, Side::Buy, Outcome::Yes, 5000, 3));
    handler.onMessage(cancel(1));
    ASSERT_EQ(out.size(), 2u);
    EXPECT_EQ(out[0].type, MsgType::OrderAccepted);
    EXPECT_EQ(out[1].type, MsgType::OrderCancelled);
}
