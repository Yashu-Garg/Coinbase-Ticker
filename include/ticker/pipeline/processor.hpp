#pragma once

#include "ticker/pipeline/message_parser.hpp"
#include "ticker/logging/csv_writer.hpp"
#include "ticker/window/sliding_window.hpp"

#include <simdjson.h>

#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace ticker {

// Per-symbol, per-window-duration isolation: BTC and ETH stats never interfere.
// on_message() parses JSON, routes to correct window, computes stats, queues log record.
class Processor {
public:
    Processor(const std::vector<std::string>& symbols,
                         const std::vector<std::int64_t>& window_durations_ns,
                         CsvWriter& logger);

    void on_message(std::string_view raw_json);
    std::uint64_t parse_error_count() const { return parse_errors_; }

private:
    struct SymbolWindows {
        std::vector<std::pair<std::int64_t, std::unique_ptr<SlidingWindow>>> windows;
        bool initialized = false;
    };

    void handle_tick(const std::string& product_id, const Tick& tick);

    CsvWriter& logger_;
    std::vector<std::int64_t> window_durations_ns_;
    std::unordered_map<std::string, SymbolWindows> windows_by_symbol_;
    simdjson::ondemand::parser parser_;
    std::string json_scratch_;
    std::uint64_t parse_errors_ = 0;
};

} // namespace ticker
