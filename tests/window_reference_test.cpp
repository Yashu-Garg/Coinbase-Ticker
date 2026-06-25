#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "ticker/window/sliding_window.hpp"

#include <algorithm>
#include <deque>
#include <numeric>
#include <vector>

using namespace ticker;

namespace {
constexpr std::int64_t kSecond = 1'000'000'000LL;

Tick make_tick(std::int64_t t_seconds, double price, std::int64_t trade_id) {
    return Tick{t_seconds * kSecond, static_cast<std::int64_t>(llround(price * 1'000'000)), trade_id};
}

class NaiveWindow {
public:
    explicit NaiveWindow(std::int64_t window_secs) : window_ns_(window_secs * kSecond) {}

    void on_tick(const Tick& t) {
        const std::int64_t cutoff = t.timestamp_ns - window_ns_;
        while (!ticks_.empty() && ticks_.front().timestamp_ns < cutoff) {
            ticks_.pop_front();
        }
        ticks_.push_back(t);
    }

    std::size_t count() const { return ticks_.size(); }

    double mean() const {
        if (ticks_.empty()) {
            throw std::logic_error("empty");
        }
        std::int64_t sum = 0;
        for (const auto& tick : ticks_) {
            sum += tick.price_micros;
        }
        return static_cast<double>(sum) / static_cast<double>(ticks_.size()) / 1e6;
    }

    double median() const {
        if (ticks_.empty()) {
            throw std::logic_error("empty");
        }
        std::vector<std::int64_t> prices;
        prices.reserve(ticks_.size());
        for (const auto& tick : ticks_) {
            prices.push_back(tick.price_micros);
        }
        std::sort(prices.begin(), prices.end());
        const std::size_t n = prices.size();
        if (n % 2 == 1) {
            return static_cast<double>(prices[n / 2]) / 1e6;
        }
        return (static_cast<double>(prices[n / 2 - 1]) + static_cast<double>(prices[n / 2])) / 2.0 / 1e6;
    }

    double high() const {
        const auto it = std::max_element(ticks_.begin(), ticks_.end(), [](const Tick& a, const Tick& b) {
            return a.price_micros < b.price_micros;
        });
        return static_cast<double>(it->price_micros) / 1e6;
    }

    double low() const {
        const auto it = std::min_element(ticks_.begin(), ticks_.end(), [](const Tick& a, const Tick& b) {
            return a.price_micros < b.price_micros;
        });
        return static_cast<double>(it->price_micros) / 1e6;
    }

private:
    std::int64_t window_ns_;
    std::deque<Tick> ticks_;
};

void expect_match(SlidingWindow& fast, NaiveWindow& ref) {
    REQUIRE(fast.count() == static_cast<std::int64_t>(ref.count()));
    if (fast.empty()) {
        return;
    }
    REQUIRE(fast.mean() == Catch::Approx(ref.mean()));
    REQUIRE(fast.median() == Catch::Approx(ref.median()));
    REQUIRE(fast.high() == Catch::Approx(ref.high()));
    REQUIRE(fast.low() == Catch::Approx(ref.low()));
}

void feed_both(SlidingWindow& fast, NaiveWindow& ref, const std::vector<Tick>& ticks) {
    for (const auto& tick : ticks) {
        fast.on_tick(tick);
        ref.on_tick(tick);
        expect_match(fast, ref);
    }
}

} // namespace

TEST_CASE("sliding window naive oracle", "[window][reference]") {
    SECTION("five minute btc-scale prices") {
        SlidingWindow fast(300 * kSecond);
        NaiveWindow ref(300);
        std::vector<Tick> ticks;
        for (int i = 0; i < 200; ++i) {
            const double price = 64998.26 + (i % 23) * 0.17 - (i % 7) * 0.05;
            ticks.push_back(make_tick(i, price, 500'000'000 + i));
        }
        feed_both(fast, ref, ticks);
    }

    SECTION("one hour window with sparse ticks") {
        SlidingWindow fast(3600 * kSecond);
        NaiveWindow ref(3600);
        std::vector<Tick> ticks;
        for (int minute = 0; minute < 120; minute += 7) {
            const double price = 3400.0 + minute * 0.11;
            ticks.push_back(make_tick(minute * 60, price, 700'000'000 + minute));
        }
        feed_both(fast, ref, ticks);
    }

    SECTION("flat price plateaus and spikes") {
        SlidingWindow fast(60 * kSecond);
        NaiveWindow ref(60);
        const std::vector<double> prices = {142.55, 142.55, 142.55, 143.10, 141.20, 142.55, 142.56};
        std::vector<Tick> ticks;
        for (std::size_t i = 0; i < prices.size(); ++i) {
            ticks.push_back(make_tick(static_cast<std::int64_t>(i * 5), prices[i], 900'000'000 + static_cast<std::int64_t>(i)));
        }
        feed_both(fast, ref, ticks);
    }
}

TEST_CASE("sliding window five minute checkpoint", "[window][reference]") {
    SlidingWindow window(300 * kSecond);

    window.on_tick(make_tick(0, 100.0, 1));
    window.on_tick(make_tick(60, 110.0, 2));
    window.on_tick(make_tick(120, 90.0, 3));
    window.on_tick(make_tick(240, 120.0, 4));
    window.on_tick(make_tick(299, 105.0, 5));

    REQUIRE(window.count() == 5);
    REQUIRE(window.mean() == Catch::Approx(105.0));
    REQUIRE(window.median() == Catch::Approx(105.0));
    REQUIRE(window.high() == Catch::Approx(120.0));
    REQUIRE(window.low() == Catch::Approx(90.0));

    window.on_tick(make_tick(301, 130.0, 6));
    REQUIRE(window.count() == 5);
    REQUIRE(window.median() == Catch::Approx(110.0));
    REQUIRE(window.low() == Catch::Approx(90.0));

    window.on_tick(make_tick(601, 140.0, 7));
    REQUIRE(window.count() == 2);
    REQUIRE(window.mean() == Catch::Approx(135.0));
    REQUIRE(window.high() == Catch::Approx(140.0));
    REQUIRE(window.low() == Catch::Approx(130.0));
}
