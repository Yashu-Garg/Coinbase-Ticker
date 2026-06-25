#pragma once
//
// mean_algorithm.hpp — Exact sliding-window mean (O(1) read, O(1) update).
// Running sum + count; all integer arithmetic (no float drift).
//
#include "ticker/window/running_mean.hpp"

#include <cstdint>

namespace ticker {

class MeanTracker {
public:
    void insert(std::int64_t price_micros) { impl_.insert(price_micros); }
    void erase(std::int64_t price_micros) { impl_.erase(price_micros); }
    bool empty() const { return impl_.empty(); }
    std::int64_t count() const { return impl_.count(); }
    double mean_micros() const { return impl_.mean(); }

private:
    RunningMean impl_;
};

} // namespace ticker
