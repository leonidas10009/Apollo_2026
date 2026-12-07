/**
 * @file include/apollo/hid/output_queue.hpp
 * @brief Bounded, allocation-free queue of HID output reports.
 *
 * The driver receives feedback through `EvtVhfWriteReport`, which can run at an
 * arbitrary rate. Keeping only the latest report collapses adaptive-trigger
 * sequences; keeping every report without a bound lets a client that stops
 * reading grow kernel-adjacent memory forever. This queue keeps the newest
 * `Capacity` reports and drops the oldest one on overflow.
 *
 * The type is intentionally not thread-safe. The driver protects each instance
 * with the owning controller mutex, which also keeps the queue usable from
 * passive and dispatch-level callbacks without allocation.
 */
#pragma once

#include "protocol.hpp"

#include <array>
#include <cstddef>
#include <optional>

namespace apollo::hid {

  /**
   * @brief Fixed-capacity FIFO of output reports.
   *
   * @tparam Capacity Number of reports to keep. Must be greater than zero.
   */
  template <std::size_t Capacity>
  class BoundedOutputQueue {
    static_assert(Capacity > 0, "BoundedOutputQueue needs a non-zero capacity");

  public:
    /// Number of reports the queue can hold.
    static constexpr std::size_t capacity = Capacity;

    /**
     * @brief Append one report, dropping the oldest one when full.
     *
     * @param event Report to append.
     * @return True when an older report was dropped, false otherwise.
     */
    bool push(const OutputEvent &event) {
      bool dropped = false;
      if (size_ == Capacity) {
        head_ = (head_ + 1) % Capacity;
        --size_;
        ++dropped_;
        dropped = true;
      }
      storage_[(head_ + size_) % Capacity] = event;
      ++size_;
      return dropped;
    }

    /**
     * @brief Remove the oldest report.
     *
     * @return Report, or std::nullopt when empty.
     */
    std::optional<OutputEvent> pop() {
      if (size_ == 0) {
        return std::nullopt;
      }
      const auto event = storage_[head_];
      head_ = (head_ + 1) % Capacity;
      --size_;
      return event;
    }

    /**
     * @brief Inspect the oldest report without removing it.
     *
     * @return Report, or std::nullopt when empty.
     */
    const OutputEvent *front() const {
      return size_ == 0 ? nullptr : &storage_[head_];
    }

    /// @return Number of queued reports.
    std::size_t size() const noexcept {
      return size_;
    }

    /// @return True when no report is queued.
    bool empty() const noexcept {
      return size_ == 0;
    }

    /// @return Number of reports dropped since the last clear().
    std::size_t dropped() const noexcept {
      return dropped_;
    }

    /// @brief Remove every queued report. Keeps the dropped counter.
    void clear() noexcept {
      head_ = 0;
      size_ = 0;
    }

    /// @brief Remove every report and reset the dropped counter.
    void reset() noexcept {
      clear();
      dropped_ = 0;
    }

  private:
    std::array<OutputEvent, Capacity> storage_ {};  ///< Ring storage.
    std::size_t head_ {};  ///< Index of the oldest report.
    std::size_t size_ {};  ///< Number of valid reports.
    std::size_t dropped_ {};  ///< Reports discarded by overflow.
  };

}  // namespace apollo::hid
