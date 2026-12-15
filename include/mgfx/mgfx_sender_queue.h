#pragma once

#include <array>
#include <atomic>
#include <cstddef>

#ifdef _MSC_VER
#pragma warning(push)
#pragma warning(disable: 4324)
#endif

namespace mgfx {

// ─────────────────────────────────────────────────────────────────────────────
// Generic Sender - Lock-Free SPSC Queue
// ─────────────────────────────────────────────────────────────────────────────

/// Generic lock-free sender for audio→UI communication.
///
/// @tparam T Data packet type (should be trivially copyable)
/// @tparam Capacity Maximum number of items in the queue (must be power of 2)
template<typename T, size_t Capacity = 64>
class Sender {
    static_assert((Capacity & (Capacity - 1)) == 0, "Capacity must be power of 2");

public:
    Sender() : mHead(0), mTail(0) {}

    /// Push a data packet (audio thread).
    /// @return true if successful, false if queue is full.
    /// @note Lock-free, real-time safe.
    bool push(const T& item) {
        size_t head = mHead.load(std::memory_order_relaxed);
        size_t next = (head + 1) & (Capacity - 1);
        if (next == mTail.load(std::memory_order_acquire)) {
            return false;  // Full - drop the data
        }
        mData[head] = item;
        mHead.store(next, std::memory_order_release);
        return true;
    }

    /// Process all queued items (UI thread).
    /// @param func Callback for each item
    /// @return Number of items processed
    /// @note Call this once per frame from the UI thread.
    template<typename Func>
    size_t process(Func&& func) {
        size_t count = 0;
        T item;
        while (pop(item)) {
            func(item);
            ++count;
        }
        return count;
    }

    /// Check if queue has any data (UI thread).
    bool hasData() const {
        return mTail.load(std::memory_order_relaxed) !=
               mHead.load(std::memory_order_acquire);
    }

    /// Clear all queued items (UI thread).
    void clear() {
        mTail.store(mHead.load(std::memory_order_relaxed),
                    std::memory_order_relaxed);
    }

    /// Remove one queued item (consumer thread).
    bool pop(T& item) {
        size_t tail = mTail.load(std::memory_order_relaxed);
        if (tail == mHead.load(std::memory_order_acquire)) {
            return false;  // Empty
        }
        item = mData[tail];
        mTail.store((tail + 1) & (Capacity - 1), std::memory_order_release);
        return true;
    }

private:
    alignas(64) std::array<T, Capacity> mData;  // Cache line aligned
    alignas(64) std::atomic<size_t> mHead;
    alignas(64) std::atomic<size_t> mTail;
};

} // namespace mgfx

#ifdef _MSC_VER
#pragma warning(pop)
#endif
