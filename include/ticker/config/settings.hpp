#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace ticker {

struct Settings {
    std::vector<std::string> symbols{"BTC-USD", "ETH-USD", "SOL-USD"};
    std::vector<std::int64_t> window_durations_secs{300, 3600};
    std::string output_dir = "logs";
    std::string output_file = "ticker_stats.csv";
    std::optional<std::string> replay_path;
    std::string ws_host = "ws-feed.exchange.coinbase.com";
    std::string ws_port = "443";

    std::string output_csv_path() const;
    std::vector<std::int64_t> window_durations_ns() const;
    static Settings from_json_file(const std::string& path);
};

} // namespace ticker
