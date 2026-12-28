#pragma once
#include <cstdint>
#include <vector>
#include <optional>
#include <atomic>
#include <array>

namespace scamscaler::pipeline {

/**
 * Lock-free bounded frame slot pool implementing newest-frame-wins low-latency policy.
 * Guarantees VRAM/RAM usage never grows unboundedly when interpolation or GPU load spikes.
 */
template <typename FrameT, std::size_t Capacity = 3>
class BoundedFrameQueue {
    static_assert(Capacity >= 2 && Capacity <= 4, "Low-latency queue must stay small (2-4 slots).");
public:
    bool pushLatest(FrameT frame) noexcept {
        const std::size_t writeIdx = writeIndex_.load(std::memory_order_relaxed);
        const std::size_t nextIdx = (writeIdx + 1) % Capacity;
        if (nextIdx == readIndex_.load(std::memory_order_acquire)) {
            // Queue full: drop oldest frame to prevent accumulating input latency.
            readIndex_.store((readIndex_.load(std::memory_order_relaxed) + 1) % Capacity,
                             std::memory_order_release);
            droppedCount_.fetch_add(1, std::memory_order_relaxed);
        }
        slots_[writeIdx] = std::move(frame);
        writeIndex_.store(nextIdx, std::memory_order_release);
        return true;
    }

    std::optional<FrameT> pop() noexcept {
        const std::size_t readIdx = readIndex_.load(std::memory_order_relaxed);
        if (readIdx == writeIndex_.load(std::memory_order_acquire)) {
            return std::nullopt;
        }
        FrameT out = std::move(slots_[readIdx]);
        readIndex_.store((readIdx + 1) % Capacity, std::memory_order_release);
        return out;
    }

    std::uint64_t droppedFrames() const noexcept {
        return droppedCount_.load(std::memory_order_relaxed);
    }

private:
    std::array<FrameT, Capacity> slots_{};
    std::atomic<std::size_t> writeIndex_{0};
    std::atomic<std::size_t> readIndex_{0};
    std::atomic<std::uint64_t> droppedCount_{0};
};

} // namespace scamscaler::pipeline
