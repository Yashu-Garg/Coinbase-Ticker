#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "ticker/window/median_tracker.hpp"
#include "ticker/window/monotonic_range.hpp"
#include "ticker/window/running_mean.hpp"
#include "ticker/window/sliding_window.hpp"

#include <deque>

using namespace ticker;

namespace {
constexpr std::int64_t kSecond = 1'000'000'000LL;

Tick make_tick(std::int64_t t_seconds, double price, std::int64_t trade_id) {
    return Tick{t_seconds * kSecond, static_cast<std::int64_t>(llround(price * 1'000'000)), trade_id};
}
} // namespace

TEST_CASE("running mean exact under erase", "[window]") {
    RunningMean mean;
    mean.insert(10'000'000);
    mean.insert(20'000'000);
    mean.insert(30'000'000);
    mean.erase(10'000'000);
    REQUIRE(mean.count() == 2);
    REQUIRE(mean.mean() == Catch::Approx(25'000'000.0));

    std::int64_t sum = 0;
    constexpr int kExtra = 10'000;
    for (int i = 0; i < kExtra; ++i) {
        const std::int64_t price = 50'000'000'000LL + (i % 997) * 1000LL;
        mean.insert(price);
        sum += price;
    }
    REQUIRE(mean.count() == kExtra + 2);
    REQUIRE(mean.mean() == Catch::Approx(static_cast<double>(sum) / (kExtra + 2)));
}

TEST_CASE("monotonic range eviction", "[window]") {
    MonotonicRange range;
    range.insert(0, 100'000'000);
    range.insert(30'000'000'000LL, 200'000'000);
    range.insert(90'000'000'000LL, 150'000'000);
    range.evict_older_than(30'000'000'000LL);
    REQUIRE(range.high_micros() == 200'000'000);
    REQUIRE(range.low_micros() == 150'000'000);
}

TEST_CASE("sliding window duration divergence", "[window]") {
    SlidingWindow short_window(5 * 60 * kSecond);
    SlidingWindow long_window(60 * 60 * kSecond);

    for (int minute = 0; minute < 90; ++minute) {
        const Tick tick = make_tick(minute * 60, 100.0 + minute, minute);
        short_window.on_tick(tick);
        long_window.on_tick(tick);
    }

    REQUIRE(short_window.count() == 6);
    REQUIRE(long_window.count() == 61);
    REQUIRE(short_window.low() == Catch::Approx(184.0));
    REQUIRE(long_window.low() == Catch::Approx(129.0));
}

TEST_CASE("sliding window time eviction", "[window]") {
    SlidingWindow window(60 * kSecond);
    window.on_tick(make_tick(0, 100.0, 1));
    window.on_tick(make_tick(30, 200.0, 2));
    window.on_tick(make_tick(90, 150.0, 3));
    REQUIRE(window.count() == 2);
    REQUIRE(window.mean() == Catch::Approx(175.0));
}

TEST_CASE("median duplicates and parity", "[window]") {
    MedianTracker median;
    median.insert(50'000'000);  // median = 50
    REQUIRE(median.median() == Catch::Approx(50.0));
    
    median.insert(50'000'000);  // median = 50 (even, avg of 50, 50)
    REQUIRE(median.median() == Catch::Approx(50.0));
    
    median.insert(100'000'000);  // [50, 50, 100], median = 50 (odd)
    REQUIRE(median.median() == Catch::Approx(50.0));
    
    median.insert(100'000'000);  // [50, 50, 100, 100], median = 75 (even, avg of 50 and 100)
    REQUIRE(median.median() == Catch::Approx(75.0));
    
    median.erase(50'000'000);  // [50, 100, 100], median = 100
    REQUIRE(median.median() == Catch::Approx(100.0));
}

TEST_CASE("median large dataset", "[window]") {
    MedianTracker median;
    std::vector<std::int64_t> prices;
    
    // Insert 101 prices (odd count): 1M to 101M in 1M steps
    for (int i = 1; i <= 101; ++i) {
        const auto price = static_cast<std::int64_t>(i * 1'000'000);
        median.insert(price);
        prices.push_back(price);
    }
    
    // Median of 1..101 is 51
    REQUIRE(median.median() == Catch::Approx(51.0));
    
    // Remove prices on both ends; median should shift
    median.erase(1'000'000);      // remove min
    median.erase(101'000'000);    // remove max
    // Now 101-2=99 elements (2..100), median is 51
    REQUIRE(median.median() == Catch::Approx(51.0));
}

TEST_CASE("monotonic range price patterns", "[window]") {
    // All increasing: high always newest, low always oldest
    MonotonicRange increasing;
    for (int i = 0; i < 10; ++i) {
        increasing.insert(i * 1'000'000'000LL, (100 + i) * 1'000'000);
    }
    REQUIRE(increasing.high_micros() == 109'000'000);
    REQUIRE(increasing.low_micros() == 100'000'000);
    
    // All decreasing: high always oldest, low always newest
    MonotonicRange decreasing;
    for (int i = 0; i < 10; ++i) {
        decreasing.insert(i * 1'000'000'000LL, (100 - i) * 1'000'000);
    }
    REQUIRE(decreasing.high_micros() == 100'000'000);
    REQUIRE(decreasing.low_micros() == 91'000'000);
    
    // V-shape: goes down then up
    MonotonicRange v_shape;
    for (int i = 0; i < 5; ++i) {
        v_shape.insert(i * 1'000'000'000LL, (100 - i) * 1'000'000);
    }
    for (int i = 5; i < 10; ++i) {
        v_shape.insert(i * 1'000'000'000LL, (95 + (i - 5)) * 1'000'000);
    }
    REQUIRE(v_shape.high_micros() == 100'000'000);
    REQUIRE(v_shape.low_micros() == 95'000'000);
}

TEST_CASE("sliding window boundary eviction", "[window]") {
    SlidingWindow window(100 * kSecond);
    window.on_tick(make_tick(0, 100.0, 1));
    window.on_tick(make_tick(50, 150.0, 2));
    window.on_tick(make_tick(99, 120.0, 3));
    window.on_tick(make_tick(100, 110.0, 4));  // exactly at boundary (100 - 100 = 0, not < 0)
    window.on_tick(make_tick(101, 130.0, 5));  // just after boundary
    
    // Window is [0, 101), so tick at t=0 should be evicted
    REQUIRE(window.count() == 4);
    REQUIRE(window.low() == Catch::Approx(110.0));
    REQUIRE(window.high() == Catch::Approx(150.0));
}

TEST_CASE("sliding window symbol isolation", "[window]") {
    SlidingWindow window_a(60 * kSecond);
    SlidingWindow window_b(60 * kSecond);
    
    // Feed different ticks to each
    window_a.on_tick(make_tick(0, 100.0, 1));
    window_a.on_tick(make_tick(30, 200.0, 2));
    
    window_b.on_tick(make_tick(0, 500.0, 101));
    window_b.on_tick(make_tick(30, 600.0, 102));
    
    // Verify stats are independent
    REQUIRE(window_a.count() == 2);
    REQUIRE(window_b.count() == 2);
    REQUIRE(window_a.mean() == Catch::Approx(150.0));
    REQUIRE(window_b.mean() == Catch::Approx(550.0));
    REQUIRE(window_a.low() == Catch::Approx(100.0));
    REQUIRE(window_b.low() == Catch::Approx(500.0));
}

TEST_CASE("sliding window multi duration", "[window]") {
    SlidingWindow window_5s(5 * kSecond);
    SlidingWindow window_20s(20 * kSecond);
    
    // Inject ticks every second for 25 seconds
    for (int sec = 0; sec < 25; ++sec) {
        const double price = 100.0 + sec;  // Price drifts up
        window_5s.on_tick(make_tick(sec, price, sec));
        window_20s.on_tick(make_tick(sec, price, sec));
    }
    
    // After 25s: window_5s holds [19..24] (6 ticks), window_20s holds [4..24] (21 ticks)
    // Window boundary at t=25: keep [t - duration, t]
    // For 5s window at t=24: [19, 24] = 6 ticks
    // For 20s window at t=24: [4, 24] = 21 ticks
    REQUIRE(window_5s.count() == 6);
    REQUIRE(window_20s.count() == 21);
    REQUIRE(window_5s.high() == Catch::Approx(124.0));
    REQUIRE(window_20s.high() == Catch::Approx(124.0));
    REQUIRE(window_5s.low() == Catch::Approx(119.0));
    REQUIRE(window_20s.low() == Catch::Approx(104.0));
}
