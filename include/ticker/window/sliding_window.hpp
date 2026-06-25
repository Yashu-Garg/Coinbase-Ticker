#pragma once

#include "ticker/types/price.hpp"
#include "ticker/types/tick.hpp"
#include "ticker/window/mean_tracker.hpp"
#include "ticker/window/median_tracker.hpp"
#include "ticker/window/range_tracker.hpp"
#include "ticker/window/ring_buffer.hpp"

#include <cstdint>

namespace ticker {

// Coordinated sliding-window stats: mean, median, high/low all kept in lockstep
// via a single history_ deque. Eviction scans history_ to know which prices to erase
// from each stats algorithm. This decouples the algorithms while keeping window boundaries exact.
class SlidingWindow {
public:
    SlidingWindow(std::int64_t window_duration_ns)
        : window_duration_ns_(window_duration_ns) {}

    // Insert tick and evict anything older than window. Each algorithm sees the exact
    // set of ticks currently in the window, ensuring consistent window boundaries.
    void on_tick(const Tick& t) {
        evict_older_than(t.timestamp_ns - window_duration_ns_);
        history_.push_back(QueueEntry{t.timestamp_ns, t.price_micros});
        mean_.insert(t.price_micros);
        range_.insert(t.timestamp_ns, t.price_micros);
        median_.insert(t.price_micros);
    }

    bool empty() const { return mean_.empty(); }
    std::int64_t count() const { return mean_.count(); }

    double mean() const { return mean_.mean_micros() / static_cast<double>(kPriceScale); }
    double median() const { return median_.median(); }
    double high() const { return micros_to_double(range_.high_micros()); }
    double low() const { return micros_to_double(range_.low_micros()); }

private:
    struct QueueEntry {
        std::int64_t timestamp_ns;
        std::int64_t price_micros;
    };

    void evict_older_than(std::int64_t cutoff_ns) {
        while (!history_.empty() && history_.front().timestamp_ns < cutoff_ns) {
            const QueueEntry e = history_.front();
            mean_.erase(e.price_micros);
            median_.erase(e.price_micros);
            history_.pop_front();
        }
        range_.evict_older_than(cutoff_ns);
    }

    std::int64_t window_duration_ns_;
    RingBuffer<QueueEntry> history_;
    MeanTracker mean_;
    RangeTracker range_;
    MedianTracker median_;
};

} // namespace ticker
