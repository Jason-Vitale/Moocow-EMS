#include <gtest/gtest.h>
#include <instruments.hpp>
#include <kalshi_codec.hpp>

#include <sstream>

using namespace Moocow;
using namespace Moocow::Kalshi;

namespace
{
NewOrderMsg limitOrder(Side side, Outcome outcome, Price px, Qty qty, Tif tif = Tif::GTC)
{
    NewOrderMsg m{};
    m.identity = make_id(1, 2, 3);
    m.instrument = 7;
    m.quantity = qty;
    m.price = px;
    m.side = side;
    m.outcome = outcome;
    m.ord_type = OrdType::Limit;
    m.tif = tif;
    return m;
}
} // namespace

TEST(KalshiCodec, FormatsPriceAsDollars)
{
    EXPECT_EQ(formatPrice(5600), "0.5600");
    EXPECT_EQ(formatPrice(1), "0.0001");
    EXPECT_EQ(formatPrice(9999), "0.9999");
    EXPECT_EQ(formatPrice(10000), "1.0000");
}

TEST(KalshiCodec, ParsesPriceAndCount)
{
    EXPECT_EQ(parsePrice("0.56"), 5600);
    EXPECT_EQ(parsePrice("0.5612"), 5612);
    EXPECT_EQ(parsePrice("0.561234"), 5612); // extra decimals dropped
    EXPECT_EQ(parsePrice("1"), 10000);
    EXPECT_EQ(parseCount("10.00"), 10u);
    EXPECT_EQ(parseCount("3"), 3u);
}

TEST(KalshiCodec, MapsSidesOntoYesBook)
{
    EXPECT_EQ(toYesLeg(Side::Buy, Outcome::Yes, 5600).side, "bid");
    EXPECT_EQ(toYesLeg(Side::Sell, Outcome::Yes, 5600).side, "ask");
    EXPECT_EQ(toYesLeg(Side::Buy, Outcome::No, 3000).side, "ask");
    EXPECT_EQ(toYesLeg(Side::Buy, Outcome::No, 3000).yes_price, 7000);
    EXPECT_EQ(toYesLeg(Side::Sell, Outcome::No, 3000).side, "bid");
    EXPECT_EQ(toYesLeg(Side::Sell, Outcome::No, 3000).yes_price, 7000);
}

TEST(KalshiCodec, EncodesBuyYesLimit)
{
    auto r = encodeCreateOrder(limitOrder(Side::Buy, Outcome::Yes, 5600, 10), "KXTEST-26DEC");
    EXPECT_EQ(r.body, R"({"ticker":"KXTEST-26DEC","side":"bid","count":"10","price":"0.5600",)"
                      R"("time_in_force":"good_till_canceled","self_trade_prevention_type":)"
                      R"("taker_at_cross","client_order_id":"281483566645251"})");
}

TEST(KalshiCodec, EncodesBuyNoAsYesAsk)
{
    auto r = encodeCreateOrder(limitOrder(Side::Buy, Outcome::No, 3000, 5, Tif::IOC), "T");
    EXPECT_NE(r.body.find(R"("side":"ask")"), std::string::npos);
    EXPECT_NE(r.body.find(R"("price":"0.7000")"), std::string::npos);
    EXPECT_NE(r.body.find(R"("time_in_force":"immediate_or_cancel")"), std::string::npos);
}

TEST(KalshiCodec, RejectsWhatKalshiCannotTake)
{
    auto m = limitOrder(Side::Buy, Outcome::Yes, 5600, 10);
    m.ord_type = OrdType::Market;
    EXPECT_EQ(encodeCreateOrder(m, "T").reason, RejectReason::NotSupported);

    EXPECT_EQ(
        encodeCreateOrder(limitOrder(Side::Buy, Outcome::Yes, 5600, 10, Tif::Day), "T").reason,
        RejectReason::NotSupported);
    EXPECT_EQ(encodeCreateOrder(limitOrder(Side::Buy, Outcome::Yes, 0, 10), "T").reason,
              RejectReason::InvalidPrice);
    EXPECT_EQ(encodeCreateOrder(limitOrder(Side::Buy, Outcome::Yes, 10000, 10), "T").reason,
              RejectReason::InvalidPrice);
    EXPECT_EQ(encodeCreateOrder(limitOrder(Side::Buy, Outcome::Yes, 5600, 0), "T").reason,
              RejectReason::InvalidQty);
}

TEST(KalshiCodec, ClientOrderIdRoundTrips)
{
    const OrderId id = make_id(0xFFFF, 0xFFFF, 0xFFFFFFFF);
    EXPECT_EQ(fromClientOrderId(toClientOrderId(id)), id);
    EXPECT_FALSE(fromClientOrderId("abc").has_value());
}

TEST(KalshiCodec, ReadsJsonFields)
{
    const std::string_view body =
        R"({"order_id":"ee6f0b1c-1","fill_count": "3.00","remaining_count":"7.00","ts_ms":1700000000000,"x_order_id":"no"})";
    EXPECT_EQ(jsonField(body, "order_id"), "ee6f0b1c-1");
    EXPECT_EQ(jsonField(body, "fill_count"), "3.00");
    EXPECT_EQ(jsonField(body, "ts_ms"), "1700000000000");
    EXPECT_FALSE(jsonField(body, "average_fill_price").has_value());
}

TEST(KalshiCodec, MapsErrors)
{
    EXPECT_EQ(rejectReasonFor(400, R"({"code":"invalid_price","message":"x"})"),
              RejectReason::InvalidPrice);
    EXPECT_EQ(rejectReasonFor(400, R"({"code":"insufficient_balance"})"), RejectReason::RiskLimit);
    EXPECT_EQ(rejectReasonFor(404, R"({"code":"not_found"})"), RejectReason::UnknownOrder);
    EXPECT_EQ(rejectReasonFor(500, ""), RejectReason::VenueReject);
}

TEST(Instruments, LoadsCsv)
{
    std::istringstream in("# id,ticker\n1,KXFED-26DEC\r\n\n2,KXCPI-26DEC\n");
    auto map = InstrumentMap::fromCsv(in);
    EXPECT_EQ(map.size(), 2u);
    EXPECT_EQ(map.ticker(1), "KXFED-26DEC");
    EXPECT_EQ(map.ticker(2), "KXCPI-26DEC");
    EXPECT_FALSE(map.ticker(3).has_value());

    std::istringstream bad("x,KXFED\n");
    EXPECT_THROW(InstrumentMap::fromCsv(bad), std::runtime_error);
}
