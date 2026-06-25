#pragma once
// O(1) sliding mean: running sum/count over int64 micros.
//
#include <cstdint>
#include <stdexcept>

namespace ticker {

class RunningMean {
public:
    void insert(std::int64_t price_micros) {
        sum_micros_ += price_micros;
        ++count_;
    }

    void erase(std::int64_t price_micros) {
        sum_micros_ -= price_micros;
        --count_;
    }

    bool empty() const { return count_ == 0; }

    double mean() const {
        if (count_ == 0) throw std::logic_error("mean() on empty window");
        return static_cast<double>(sum_micros_) / static_cast<double>(count_);
    }

    std::int64_t count() const { return count_; }

private:
    std::int64_t sum_micros_ = 0;
    std::int64_t count_ = 0;
};

} // namespace ticker
