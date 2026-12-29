#pragma once

#include "audio/command.h"

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>

namespace epic::audio {

// Single-producer/single-consumer bounded ring. The producer and consumer each
// own one monotonic index; acquire/release publishes the trivial command slot.
// Neither side allocates or takes a lock. Producers must be serialised by the
// caller if more than one control thread can submit commands.
template <std::size_t Capacity = 1024>
class SpscCommandQueue {
    static_assert(Capacity > 1 && (Capacity & (Capacity - 1U)) == 0,
                  "SPSC queue capacity must be a power of two");

public:
    // Returns false without modifying the ring when full.
    bool push(const AudioCommand& command) noexcept {
        const std::uint64_t head = head_.load(std::memory_order_relaxed);
        const std::uint64_t tail = tail_.load(std::memory_order_acquire);
        if (head - tail >= Capacity) {
            dropped_.fetch_add(1, std::memory_order_relaxed);
            return false;
        }
        slots_[head & mask] = command;
        head_.store(head + 1U, std::memory_order_release);
        return true;
    }

    bool pop(AudioCommand& command) noexcept {
        const std::uint64_t tail = tail_.load(std::memory_order_relaxed);
        const std::uint64_t head = head_.load(std::memory_order_acquire);
        if (tail == head) {
            return false;
        }
        command = slots_[tail & mask];
        tail_.store(tail + 1U, std::memory_order_release);
        return true;
    }

    std::uint64_t dropped() const noexcept { return dropped_.load(std::memory_order_relaxed); }
    std::size_t capacity() const noexcept { return Capacity; }

private:
    static constexpr std::size_t mask = Capacity - 1U;
    std::array<AudioCommand, Capacity> slots_{};
    std::atomic<std::uint64_t> head_{0};
    std::atomic<std::uint64_t> tail_{0};
    std::atomic<std::uint64_t> dropped_{0};
};

} // namespace epic::audio
