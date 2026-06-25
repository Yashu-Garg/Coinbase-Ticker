#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "ticker/pipeline/message_parser.hpp"
#include "ticker/types/time.hpp"
#include "ticker/logging/spsc_queue.hpp"

#include <simdjson.h>

#include <atomic>
#include <thread>
#include <vector>

using namespace ticker;

namespace {
std::optional<ParsedTick> parse_json(const std::string& json_text) {
    simdjson::ondemand::parser parser;
    simdjson::padded_string padded(json_text);
    simdjson::ondemand::document doc = parser.iterate(padded);
    return parse_message(doc);
}
} // namespace

TEST_CASE("message parser skips non ticker", "[parser]") {
    const std::string ticker = R"({
        "type": "ticker",
        "product_id": "BTC-USD",
        "price": "21932.98",
        "time": "2022-10-19T23:28:22.061769Z",
        "trade_id": 562738123
    })";
    auto event = parse_json(ticker);
    REQUIRE(event.has_value());
    REQUIRE(event->product_id == "BTC-USD");
    REQUIRE(micros_to_double(event->tick.price_micros) == Catch::Approx(21932.98));

    const std::string ack = R"({"type":"subscriptions","channels":[{"name":"ticker"}]})";
    REQUIRE_FALSE(parse_json(ack).has_value());
}

TEST_CASE("message parser full payload", "[parser]") {
    const std::string ticker = R"({
        "type": "ticker",
        "sequence": 501000002,
        "product_id": "BTC-USD",
        "price": "64998.26",
        "open_24h": "63698.29",
        "volume_24h": "12345.6789",
        "low_24h": "61748.35",
        "high_24h": "68248.17",
        "volume_30d": "987654.321",
        "best_bid": "64998.25",
        "best_bid_size": "0.5",
        "best_ask": "64998.27",
        "best_ask_size": "0.4",
        "side": "buy",
        "time": "2026-06-22T14:00:00.336435Z",
        "trade_id": 500000002,
        "last_size": "1.102543"
    })";

    auto event = parse_json(ticker);
    REQUIRE(event.has_value());
    REQUIRE(event->product_id == "BTC-USD");
    REQUIRE(event->tick.trade_id == 500000002);
    REQUIRE(micros_to_double(event->tick.price_micros) == Catch::Approx(64998.26));
    REQUIRE(format_time_ns(event->tick.timestamp_ns) == "2026-06-22T14:00:00.336435Z");
}

TEST_CASE("message parser rejects malformed fields", "[parser]") {
    const std::string missing_price = R"({
        "type": "ticker",
        "product_id": "ETH-USD",
        "time": "2026-06-22T14:00:00.000000Z",
        "trade_id": 1
    })";
    REQUIRE_THROWS_AS(parse_json(missing_price), std::invalid_argument);

    const std::string numeric_price = R"({
        "type": "ticker",
        "product_id": "ETH-USD",
        "price": 3400.76,
        "time": "2026-06-22T14:00:00.000000Z",
        "trade_id": 1
    })";
    REQUIRE_THROWS_AS(parse_json(numeric_price), std::invalid_argument);
}

TEST_CASE("spsc queue fifo under load", "[logging]") {
    constexpr int kCount = 100'000;
    SpscQueue<int, 1024> queue;
    std::vector<int> received;
    received.reserve(kCount);

    std::thread consumer([&] {
        int value = 0;
        int count = 0;
        while (count < kCount) {
            if (queue.try_pop(value)) {
                received.push_back(value);
                ++count;
            }
        }
    });

    std::thread producer([&] {
        for (int i = 0; i < kCount; ++i) {
            while (!queue.try_push(i)) {
            }
        }
    });

    producer.join();
    consumer.join();

    REQUIRE(received.size() == static_cast<std::size_t>(kCount));
    for (int i = 0; i < kCount; ++i) {
        REQUIRE(received[static_cast<std::size_t>(i)] == i);
    }
}
