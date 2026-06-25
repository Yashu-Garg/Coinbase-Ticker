#include "ticker/pipeline/processor.hpp"

#include "ticker/types/price.hpp"

#include <cstdio>
#include <iostream>

namespace ticker {

Processor::Processor(const std::vector<std::string>& symbols,
                                           const std::vector<std::int64_t>& window_durations_ns,
                                           CsvWriter& logger)
    : logger_(logger), window_durations_ns_(window_durations_ns) {
    for (const auto& sym : symbols) {
        windows_by_symbol_[sym];
    }
    json_scratch_.reserve(4096);
}

void Processor::on_message(std::string_view raw_json) {
    const std::size_t needed = raw_json.size() + simdjson::SIMDJSON_PADDING;
    if (json_scratch_.capacity() < needed) {
        json_scratch_.reserve(needed);
    }
    json_scratch_.assign(raw_json);

    try {
        simdjson::ondemand::document doc =
            parser_.iterate(json_scratch_.data(), json_scratch_.size(), json_scratch_.capacity());
        auto ev = parse_message(doc);
        if (ev) {
            handle_tick(ev->product_id, ev->tick);
        }
    } catch (const std::exception& e) {
        ++parse_errors_;
        std::cerr << "skipping malformed message: " << e.what() << "\n";
    }
}

void Processor::handle_tick(const std::string& product_id, const Tick& tick) {
    auto it = windows_by_symbol_.find(product_id);
    if (it == windows_by_symbol_.end()) {
        return;
    }

    SymbolWindows& sw = it->second;
    if (!sw.initialized) {
        for (std::int64_t dur_ns : window_durations_ns_) {
            sw.windows.emplace_back(dur_ns, std::make_unique<SlidingWindow>(dur_ns));
        }
        sw.initialized = true;
    }

    for (auto& [dur_ns, win] : sw.windows) {
        win->on_tick(tick);

        CsvRow rec;
        rec.timestamp_ns = tick.timestamp_ns;
        rec.trade_id = tick.trade_id;
        std::snprintf(rec.product_id, sizeof(rec.product_id), "%s", product_id.c_str());
        rec.window_seconds = static_cast<std::int32_t>(dur_ns / 1'000'000'000LL);
        rec.trade_price = micros_to_double(tick.price_micros);
        rec.mean = win->mean();
        rec.median = win->median();
        rec.high = win->high();
        rec.low = win->low();
        rec.count = win->count();

        logger_.log(rec);
    }
}

} // namespace ticker
