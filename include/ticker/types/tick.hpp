#pragma once
// Normalized trade: exchange time (ns), price (micros), trade_id.
//
#include <cstdint>

namespace ticker {

struct Tick {
    std::int64_t timestamp_ns;
    std::int64_t price_micros;
    std::int64_t trade_id;
};

} // namespace ticker
