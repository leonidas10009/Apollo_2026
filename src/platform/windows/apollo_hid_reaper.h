/**
 * @file src/platform/windows/apollo_hid_reaper.h
 * @brief Periodic cleanup of stale Apollo HID devnodes.
 *
 * A game can keep its HID handle open after the stream session ends. Apollo
 * HID then cannot retire the VHF devnode during teardown because Windows only
 * removes non-present devices, and the devnode becomes a Code 45 phantom once
 * the game finally closes. This reaper runs a cleanup pass while the host
 * service is alive so those nodes disappear without a manual tool.
 */
#pragma once

// standard includes
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <functional>
#include <mutex>
#include <stop_token>
#include <thread>
#include <utility>

namespace platf {
  /**
   * @brief Periodic callback runner used for Apollo HID stale-devnode cleanup.
   */
  class ApolloHidReaper {
  public:
    /// Callback that performs one cleanup pass.
    using ReapCallback = std::function<void()>;

    /**
     * @brief Construct a reaper without starting its worker thread.
     *
     * @param callback Cleanup callback invoked for every interval.
     * @param interval Time between cleanup passes.
     */
    explicit ApolloHidReaper(ReapCallback callback,
                             std::chrono::milliseconds interval = std::chrono::seconds {60});

    /**
     * @brief Stop the worker thread before destroying the reaper.
     */
    ~ApolloHidReaper();

    ApolloHidReaper(const ApolloHidReaper &) = delete;
    ApolloHidReaper &operator=(const ApolloHidReaper &) = delete;

    /**
     * @brief Start the worker thread if it is not already running.
     */
    void start();

    /**
     * @brief Stop and join the worker thread.
     *
     * Stops promptly even when the thread is waiting for its next interval.
     */
    void stop();

    /**
     * @brief Request a short burst of passes after a session disconnect.
     *
     * Wakes the worker. It runs one pass now and then one per second for
     * `EXPEDITED_PASSES` seconds, so a game that releases its HID handle a few
     * seconds after the client disconnects is cleaned without waiting for the
     * normal interval. The regular interval resumes afterwards.
     */
    void trigger();

    /**
     * @brief Whether the worker thread has been started and not stopped.
     *
     * @return True while the thread is joinable and not stopped.
     */
    bool running() const noexcept;

  private:
    /// Number of one-second passes requested by one disconnect trigger.
    static constexpr std::size_t EXPEDITED_PASSES = 30;

    /**
     * @brief Wait for each interval and invoke the cleanup callback.
     *
     * @param stop_token Token used to stop the loop.
     */
    void run(std::stop_token stop_token);

    ReapCallback callback_;  ///< Cleanup callback.
    std::chrono::milliseconds interval_;  ///< Interval between normal passes.
    std::atomic<std::size_t> expedited_passes_ {0};  ///< Remaining one-second passes after a trigger.
    std::mutex wait_mutex_;  ///< Protects the wait condition.
    std::condition_variable_any wait_cv_;  ///< Wakes the loop on stop or trigger.
    std::jthread thread_;  ///< Worker thread; last member so it joins before the wait state is destroyed.
  };
}  // namespace platf
