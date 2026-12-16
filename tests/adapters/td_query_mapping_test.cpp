/*
 * Unit tests for adapter td query mapping.
 */

#include <catch.hpp>

namespace
{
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

TEST_CASE("XTP TD query order done mapping", "[adapter][xtp][query]")
{
    REQUIRE(xtp_order_done(1) == true);
    REQUIRE(xtp_order_done(2) == false);
    REQUIRE(xtp_order_done(5) == true);
}
