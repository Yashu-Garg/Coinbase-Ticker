#pragma once
// Background CSV writer; hot path uses try_push only.
//
#include "ticker/logging/spsc_queue.hpp"

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <string>
#include <thread>

namespace ticker {

struct CsvRow {
    std::int64_t timestamp_ns = 0;
    std::int64_t trade_id = 0;
    char product_id[16] = {};
    std::int32_t window_seconds = 0;
    double trade_price = 0.0;
    double mean = 0.0;
    double median = 0.0;
    double high = 0.0;
    double low = 0.0;
    std::int64_t count = 0;
};

class CsvWriter {
public:
    explicit CsvWriter(const std::string& path);
    ~CsvWriter();

    CsvWriter(const CsvWriter&) = delete;
    CsvWriter& operator=(const CsvWriter&) = delete;

    void log(const CsvRow& rec);
    void stop();

    std::uint64_t dropped_count() const { return dropped_.load(std::memory_order_relaxed); }

private:
    void run();
    void write_record(const CsvRow& rec);

    static constexpr std::size_t kQueueCapacity = 1 << 16;

    std::ofstream file_;
    SpscQueue<CsvRow, kQueueCapacity> queue_;
    std::atomic<bool> stop_requested_{false};
    std::atomic<std::uint64_t> dropped_{0};
    std::thread thread_;
};

} // namespace ticker
