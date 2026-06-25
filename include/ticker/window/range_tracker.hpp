#pragma once
//
// range_algorithm.hpp — Exact sliding-window range (high/low).
// Monotonic deque technique: O(1) amortized insert, O(1) read.
//
#include "ticker/window/monotonic_range.hpp"

#include <cstdint>

namespace ticker {

class RangeTracker {
public:
    void insert(std::int64_t timestamp_ns, std::int64_t price_micros) {
        impl_.insert(timestamp_ns, price_micros);
    }
    void evict_older_than(std::int64_t cutoff_ns) { impl_.evict_older_than(cutoff_ns); }
    bool empty() const { return impl_.empty(); }
    std::int64_t high_micros() const { return impl_.high_micros(); }
    std::int64_t low_micros() const { return impl_.low_micros(); }

private:
    MonotonicRange impl_;
};

} // namespace ticker
