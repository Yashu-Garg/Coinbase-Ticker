#pragma once
// Exact sliding-window median via two balanced heaps (multisets).
// O(log N) insert/erase, O(1) median read.
//

#include <set>
#include <cstdint>
#include <stdexcept>
#include <algorithm>

namespace ticker {

class TwoHeapMedian {
public:
    void insert(std::int64_t price_micros) {
        if (lower_.empty() || price_micros <= *lower_.rbegin()) {
            lower_.insert(price_micros);
        } else {
            upper_.insert(price_micros);
        }
        rebalance();
        ++total_;
    }

    void erase(std::int64_t price_micros) {
        auto it_lower = lower_.find(price_micros);
        if (it_lower != lower_.end()) {
            lower_.erase(it_lower);
        } else {
            auto it_upper = upper_.find(price_micros);
            if (it_upper != upper_.end()) {
                upper_.erase(it_upper);
            } else {
                throw std::logic_error(
                    "erase() of a price not found in either multiset");
            }
        }
        rebalance();
        --total_;
    }

    bool empty() const { return total_ == 0; }
    std::size_t size() const { return total_; }

    // Exact median, O(1) lookup.
    // Returns the exact median (for odd count, the middle element;
    // for even count, the average of the two middle elements).
    double median() const {
        if (total_ == 0) {
            throw std::logic_error("median() on empty window");
        }
        
        if (total_ % 2 == 1) {
            // Odd number of elements: return the largest element in lower
            return micros_to_double(*lower_.rbegin());
        }
        
        // Even number of elements: average the two middle elements
        const double lo = micros_to_double(*lower_.rbegin());
        const double hi = micros_to_double(*upper_.begin());
        return (lo + hi) / 2.0;
    }

private:
    static constexpr double kPriceScale = 1e6;

    static double micros_to_double(std::int64_t price_micros) {
        return static_cast<double>(price_micros) / kPriceScale;
    }

    // Maintain the invariant:
    //   - |lower| == |upper| or |lower| == |upper| + 1
    //   - max(lower) <= min(upper)
    void rebalance() {
        // If lower has too many, move the max from lower to upper
        if (lower_.size() > upper_.size() + 1) {
            const auto max_lower = *lower_.rbegin();
            upper_.insert(max_lower);
            lower_.erase(lower_.find(max_lower));
        }
        // If upper has more than lower, move min from upper to lower
        if (upper_.size() > lower_.size()) {
            const auto min_upper = *upper_.begin();
            lower_.insert(min_upper);
            upper_.erase(upper_.find(min_upper));
        }
    }

    std::multiset<std::int64_t> lower_;  // Smaller half
    std::multiset<std::int64_t> upper_;  // Larger half
    std::size_t total_ = 0;
};

} // namespace ticker
