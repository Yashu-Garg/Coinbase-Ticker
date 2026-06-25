#pragma once
// Power-of-2 ring deque. Grows, never shrinks; steady-state zero alloc after warmup.
//
#include <vector>
#include <cstddef>
#include <stdexcept>

namespace ticker {

template <typename T>
class RingBuffer {
public:
    explicit RingBuffer(std::size_t initial_capacity = 64)
        : buf_(initial_capacity), capacity_(initial_capacity) {}

    bool empty() const { return size_ == 0; }
    std::size_t size() const { return size_; }

    const T& front() const {
        if (size_ == 0) throw std::out_of_range("front() on empty RingBuffer");
        return buf_[head_];
    }
    const T& back() const {
        if (size_ == 0) throw std::out_of_range("back() on empty RingBuffer");
        return buf_[(head_ + size_ - 1) % capacity_];
    }

    void push_back(const T& v) {
        grow_if_full();
        buf_[(head_ + size_) % capacity_] = v;
        ++size_;
    }
    void pop_back() {
        if (size_ == 0) throw std::out_of_range("pop_back() on empty RingBuffer");
        --size_;
    }
    void pop_front() {
        if (size_ == 0) throw std::out_of_range("pop_front() on empty RingBuffer");
        head_ = (head_ + 1) % capacity_;
        --size_;
    }

private:
    void grow_if_full() {
        if (size_ < capacity_) return;
        std::vector<T> new_buf(capacity_ * 2);
        for (std::size_t i = 0; i < size_; ++i) {
            new_buf[i] = buf_[(head_ + i) % capacity_];
        }
        buf_ = std::move(new_buf);
        head_ = 0;
        capacity_ *= 2;
    }

    std::vector<T> buf_;
    std::size_t capacity_;
    std::size_t head_ = 0;
    std::size_t size_ = 0;
};

} // namespace ticker
