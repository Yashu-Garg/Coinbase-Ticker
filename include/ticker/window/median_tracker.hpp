#pragma once
// Sliding-window median facade (two-heap / multiset).
//
#include "ticker/window/two_heap_median.hpp"

#include <cstdint>

namespace ticker {

class MedianTracker {
public:
    void insert(std::int64_t price_micros) { impl_.insert(price_micros); }
    void erase(std::int64_t price_micros) { impl_.erase(price_micros); }
    bool empty() const { return impl_.empty(); }
    double median() const { return impl_.median(); }

private:
    TwoHeapMedian impl_;
};

} // namespace ticker
