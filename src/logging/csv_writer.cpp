#include "ticker/logging/csv_writer.hpp"
#include "ticker/types/time.hpp"
#include <charconv>
#include <chrono>
#include <cstring>
#include <stdexcept>

namespace ticker {

CsvWriter::CsvWriter(const std::string& path) {
    file_.open(path, std::ios::out | std::ios::trunc);
    if (!file_.is_open()) {
        throw std::runtime_error("CsvWriter: failed to open output file: " + path);
    }
    file_ << "time,trade_id,product_id,window_seconds,trade_price,mean,median,high,low,count\n";
    file_.flush();

    thread_ = std::thread([this] { run(); });
}

CsvWriter::~CsvWriter() {
    stop();
}

void CsvWriter::log(const CsvRow& rec) {
    if (!queue_.try_push(rec)) {
        dropped_.fetch_add(1, std::memory_order_relaxed);
    }
}

void CsvWriter::stop() {
    if (stop_requested_.exchange(true)) {
        return; // already stopped (idempotent, e.g. explicit stop() + destructor)
    }
    if (thread_.joinable()) {
        thread_.join();
    }
}

void CsvWriter::run() {
    CsvRow rec;
    for (;;) {
        bool drained_any = false;
        while (queue_.try_pop(rec)) {
            write_record(rec);
            drained_any = true;
        }
        if (drained_any) {
            file_.flush();
        }
        if (stop_requested_.load(std::memory_order_acquire)) {
            break; // relies on the producer having already stopped -- see header comment
        }
        // Queue was empty: there's no logging work to do right now, so
        // sleep briefly rather than busy-spin a whole core for a thread
        // whose own latency doesn't matter to the trading hot path.
        std::this_thread::sleep_for(std::chrono::microseconds(200));
    }
    file_.flush();
}

void CsvWriter::write_record(const CsvRow& rec) {
    char buf[256];
    char* p = buf;
    char* const end = buf + sizeof(buf);

    auto append_str = [&](const char* s) {
        const std::size_t n = std::strlen(s);
        std::memcpy(p, s, n);
        p += n;
    };
    auto append_char = [&](char c) { *p++ = c; };
    auto append_int = [&](std::int64_t v) {
        auto res = std::to_chars(p, end, v);
        p = res.ptr;
    };
    auto append_double = [&](double v) {
        // Fixed, 6 decimal places -- matches the micro-dollar precision
        // already carried internally, and avoids scientific notation in
        // the CSV.
        auto res = std::to_chars(p, end, v, std::chars_format::fixed, 6);
        p = res.ptr;
    };

    append_str(format_time_ns(rec.timestamp_ns).c_str()); append_char(',');
    append_int(rec.trade_id);                                      append_char(',');
    append_str(rec.product_id);                                    append_char(',');
    append_int(rec.window_seconds);                                append_char(',');
    append_double(rec.trade_price);                                append_char(',');
    append_double(rec.mean);                                       append_char(',');
    append_double(rec.median);                                     append_char(',');
    append_double(rec.high);                                       append_char(',');
    append_double(rec.low);                                        append_char(',');
    append_int(rec.count);                                         append_char('\n');

    file_.write(buf, p - buf);
}

} // namespace ticker
