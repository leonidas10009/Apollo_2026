/**
 * @file src/platform/windows/apollo_hid_reaper.cpp
 * @brief Periodic cleanup of stale Apollo HID devnodes.
 */
#include "apollo_hid_reaper.h"

// standard includes
#include <exception>
#include <utility>

namespace platf {
  ApolloHidReaper::ApolloHidReaper(ReapCallback callback, const std::chrono::milliseconds interval):
      callback_(std::move(callback)),
      interval_(interval) {
  }

  ApolloHidReaper::~ApolloHidReaper() {
    stop();
  }

  void ApolloHidReaper::start() {
    if (thread_.joinable()) {
      return;
    }

    thread_ = std::jthread([this](const std::stop_token stop_token) {
      run(stop_token);
    });
  }

  void ApolloHidReaper::stop() {
    if (!thread_.joinable()) {
      return;
    }

    thread_.request_stop();
    wait_cv_.notify_all();
    thread_.join();
  }

  void ApolloHidReaper::trigger() {
    expedited_passes_.store(EXPEDITED_PASSES, std::memory_order_relaxed);
    wait_cv_.notify_all();
  }

  bool ApolloHidReaper::running() const noexcept {
    return thread_.joinable() && !thread_.get_stop_token().stop_requested();
  }

  void ApolloHidReaper::run(const std::stop_token stop_token) {
    std::unique_lock lock(wait_mutex_);
    while (!stop_token.stop_requested()) {
      const auto expedited = expedited_passes_.load(std::memory_order_relaxed) != 0;
      wait_cv_.wait_for(lock, expedited ? std::chrono::seconds {1} : interval_);
      if (stop_token.stop_requested()) {
        break;
      }

      lock.unlock();
      try {
        callback_();
      } catch (...) {
        // Cleanup is best effort. A failure must not terminate the host.
      }
      lock.lock();

      if (expedited) {
        auto remaining = expedited_passes_.load(std::memory_order_relaxed);
        while (remaining != 0 &&
               !expedited_passes_.compare_exchange_weak(
                 remaining, remaining - 1, std::memory_order_relaxed)) {
        }
      }
    }
  }
}  // namespace platf
