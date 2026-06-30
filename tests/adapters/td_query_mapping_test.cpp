/*
 * Unit tests for adapter td query mapping.
 */

#include <catch.hpp>

namespace
{
    int x1_position_sign(short buy_sell)
    {
        return buy_sell == 2 ? -1 : 1; // X1_FTDC_SPD_SELL == 2
    }

    bool x1_order_done(short status)
    {
        switch (status)
        {
            case 3: // X1_FTDC_SPD_IN_QUEUE
            case 4: // X1_FTDC_SPD_PARTIAL
            case 6: // X1_FTDC_SPD_IN_CANCELING
            case 10: // X1_FTDC_SPD_TRIGGERED
                return false;
            default:
                return true;
        }
    }

    bool xtp_order_done(int status)
    {
        switch (status)
        {
            case 1: // XTP_ORDER_STATUS_ALLTRADED
            case 3: // XTP_ORDER_STATUS_PARTTRADEDNOTQUEUEING
            case 5: // XTP_ORDER_STATUS_CANCELED
            case 6: // XTP_ORDER_STATUS_REJECTED
                return true;
            default:
                return false;
        }
    }

} // namespace

TEST_CASE("X1 TD query position sign mapping", "[adapter][x1td][query]")
{
    REQUIRE(x1_position_sign(1) == 1);
    REQUIRE(x1_position_sign(2) == -1);
}

TEST_CASE("X1 TD query order done mapping", "[adapter][x1td][query]")
{
    REQUIRE(x1_order_done(3) == false);
    REQUIRE(x1_order_done(4) == false);
    REQUIRE(x1_order_done(2) == true);
    REQUIRE(x1_order_done(1) == true);
}

TEST_CASE("XTP TD query order done mapping", "[adapter][xtp][query]")
{
    REQUIRE(xtp_order_done(1) == true);
    REQUIRE(xtp_order_done(2) == false);
    REQUIRE(xtp_order_done(5) == true);
}
