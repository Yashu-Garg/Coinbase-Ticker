#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "ticker/types/price.hpp"
#include "ticker/types/time.hpp"

using namespace ticker;

TEST_CASE("price parse round trip", "[types]") {
    REQUIRE(parse_price_to_micros("21932.98") == 21'932'980'000);
    REQUIRE(parse_price_to_micros("100") == 100'000'000);
    REQUIRE(micros_to_double(parse_price_to_micros("1.2345678")) == Catch::Approx(1.234568));
    REQUIRE_THROWS_AS(parse_price_to_micros("not-a-price"), std::invalid_argument);
}

TEST_CASE("time parse round trip", "[types]") {
    const std::string ts = "2022-10-19T23:28:22.061769Z";
    const std::int64_t ns = parse_time_ns(ts);
    REQUIRE(ns == 1666222102LL * 1'000'000'000LL + 61'769'000LL);
    REQUIRE(format_time_ns(ns) == ts);
    REQUIRE_THROWS_AS(parse_time_ns("bad"), std::invalid_argument);
}
