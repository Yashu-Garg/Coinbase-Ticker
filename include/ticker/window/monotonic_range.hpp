#pragma once
// Exact sliding-window high/low via monotonic deques. O(1) amortized insert.
//
#include "ticker/window/ring_buffer.hpp"
#include <cstdint>
#include <stdexcept>

namespace ticker {

class MonotonicRange {
public:
    // Called once per incoming trade, in arrival order. Eviction is handled
    // separately by evict_older_than() so the two concerns (insert vs.
    // expire) stay independent and easy to reason about / test.
    void insert(std::int64_t timestamp_ns, std::int64_t price_micros) {
        Entry e{timestamp_ns, price_micros};
        while (!max_dq_.empty() && max_dq_.back().price_micros <= price_micros) {
            max_dq_.pop_back();
        }
        max_dq_.push_back(e);

        while (!min_dq_.empty() && min_dq_.back().price_micros >= price_micros) {
            min_dq_.pop_back();
        }
        min_dq_.push_back(e);
    }

    // Requires non-decreasing timestamps per symbol.
    void evict_older_than(std::int64_t cutoff_ns) {
        while (!max_dq_.empty() && max_dq_.front().timestamp_ns < cutoff_ns) {
            max_dq_.pop_front();
        }
        while (!min_dq_.empty() && min_dq_.front().timestamp_ns < cutoff_ns) {
            min_dq_.pop_front();
        }
    }

    bool empty() const { return max_dq_.empty(); }

    std::int64_t high_micros() const {
        if (max_dq_.empty()) throw std::logic_error("high() on empty window");
        return max_dq_.front().price_micros;
    }
    std::int64_t low_micros() const {
        if (min_dq_.empty()) throw std::logic_error("low() on empty window");
        return min_dq_.front().price_micros;
    }

private:
    struct Entry {
        std::int64_t timestamp_ns;
        std::int64_t price_micros;
    };
    RingBuffer<Entry> max_dq_;
    RingBuffer<Entry> min_dq_;
};

} // namespace ticker
