#include <catch2/catch_test_macros.hpp>

#include "ticker/config/settings.hpp"

using namespace ticker;

TEST_CASE("settings live profile", "[settings]") {
    const Settings cfg = Settings::from_json_file("../../config.json");

    REQUIRE(cfg.symbols == std::vector<std::string>{"BTC-USD", "ETH-USD", "SOL-USD"});
    REQUIRE(cfg.window_durations_secs == std::vector<std::int64_t>{300, 3600});
    REQUIRE(cfg.output_file == "ticker_stats.csv");
    REQUIRE(cfg.ws_host == "ws-feed.exchange.coinbase.com");
    REQUIRE(cfg.ws_port == "443");
    REQUIRE_FALSE(cfg.replay_path.has_value());
}

TEST_CASE("settings replay profile", "[settings]") {
    const Settings cfg = Settings::from_json_file("../../config.replay.json");

    REQUIRE(cfg.output_file == "expected_stats.csv");
    REQUIRE(cfg.replay_path.has_value());
    REQUIRE(cfg.replay_path->find("replay_feed.jsonl") != std::string::npos);
    REQUIRE(cfg.window_durations_ns() == std::vector<std::int64_t>{300LL * 1'000'000'000LL, 3600LL * 1'000'000'000LL});
}
