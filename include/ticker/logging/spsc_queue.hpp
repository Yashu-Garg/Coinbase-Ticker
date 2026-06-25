#pragma once
// Lock-free SPSC ring. Producer never blocks on push failure.
//
#include <atomic>
#include <cstddef>
#include <vector>

namespace ticker {

template <typename T, std::size_t Capacity>
class SpscQueue {
    static_assert(Capacity >= 2 && (Capacity & (Capacity - 1)) == 0,
                  "Capacity must be a power of two >= 2");

public:
    // The buffer is heap-allocated (not a std::array value member) so that
    // a queue with a large capacity never silently inflates the stack
    // frame of whatever object happens to contain it -- e.g. CsvWriter
    // holds one of these, and CsvWriter is itself sometimes a stack
    // local. An inline multi-megabyte array there is exactly the kind of
    // bug that only shows up as an intermittent, environment-dependent
    // stack overflow rather than a deterministic crash.
    SpscQueue() : buffer_(Capacity) {}

    // Producer-side only. Returns false if the queue is full -- the caller
    // (the I/O thread) must never block here; see docs/architecture.md for the
    // documented backpressure policy (count the drop, don't stall).
    bool try_push(const T& item) {
        const std::size_t tail = tail_.load(std::memory_order_relaxed);
        const std::size_t next_tail = (tail + 1) & kMask;
        if (next_tail == head_.load(std::memory_order_acquire)) {
            return false; // full
        }
        buffer_[tail] = item;
        tail_.store(next_tail, std::memory_order_release);
        return true;
    }

    // Consumer-side only. Returns false if the queue is empty.
    bool try_pop(T& out) {
        const std::size_t head = head_.load(std::memory_order_relaxed);
        if (head == tail_.load(std::memory_order_acquire)) {
            return false; // empty
        }
        out = buffer_[head];
        head_.store((head + 1) & kMask, std::memory_order_release);
        return true;
    }

private:
    static constexpr std::size_t kMask = Capacity - 1;

    std::vector<T> buffer_;
    // Each index lives on its own cache line so the producer writing tail_
    // never invalidates a line the consumer is spinning on while reading
    // head_, and vice versa.
    alignas(64) std::atomic<std::size_t> head_{0};
    alignas(64) std::atomic<std::size_t> tail_{0};
};

} // namespace ticker
