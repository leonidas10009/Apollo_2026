/**
 * @file include/apollo/hid/client.hpp
 * @brief RAII user-mode client for the Apollo HID driver.
 */
#pragma once

#ifdef _WIN32

  #ifndef NOMINMAX
    #define NOMINMAX
  #endif
  #ifndef WIN32_LEAN_AND_MEAN
    #define WIN32_LEAN_AND_MEAN
  #endif

  #include "error.hpp"
  #include "protocol.hpp"
  #include "report.hpp"
  #include "version.hpp"

  #include <windows.h>

  #include <array>
  #include <cstdint>
  #include <map>
  #include <optional>
  #include <span>

namespace apollo::hid {

  /**
   * @brief Move-only handle to the Apollo HID control device.
   *
   * The client owns one file handle. Slots are scoped to that handle, so one
   * Client can create up to MAX_DEVICES controllers and another Client (or
   * process) can use the same slot numbers without interfering.
   *
   * The handle is opened for overlapped I/O. Each call owns its OVERLAPPED
   * structure, so one Client may be used from an input thread and a feedback
   * thread at the same time. close() and the move operations require every
   * other call to have finished; the intended multi-controller pattern remains
   * one Client per virtual device, which makes cleanup deterministic when a
   * device owner exits.
   *
   * Create/destroy/submit operations are synchronous IOCTLs. Feedback can be
   * polled with read_output() or awaited with wait_output(), which uses the
   * protocol 3 inverted-call IOCTL and falls back cleanly when the installed
   * driver is older.
   */
  class Client {
  public:
    Client() noexcept = default;
    ~Client();

    Client(const Client &) = delete;
    Client &operator=(const Client &) = delete;
    Client(Client &&other) noexcept;
    Client &operator=(Client &&other) noexcept;

    /**
     * @brief Open the first present Apollo HID device interface.
     *
     * @param error Optional error detail.
     * @return Client, or std::nullopt on failure.
     */
    static std::optional<Client> open(Error *error = nullptr);

    /**
     * @brief Check whether the handle is open.
     *
     * @return True when open.
     */
    bool is_open() const noexcept;

    /**
     * @brief Close the handle and release all driver-owned controllers.
     */
    void close() noexcept;

    /**
     * @brief Query protocol and driver version.
     *
     * @param error Optional error detail.
     * @return Version, or std::nullopt on failure.
     */
    std::optional<Version> version(Error *error = nullptr) const;

    /**
     * @brief Create a virtual controller.
     *
     * @param request Create request.
     * @param error Optional error detail.
     * @return Response, or std::nullopt on failure.
     */
    std::optional<CreateResponse> create(const CreateRequest &request, Error *error = nullptr);

    /**
     * @brief Create a virtual controller with a profile and optional slot.
     *
     * @param profile Requested profile.
     * @param slot Slot inside this client namespace, or AUTO_SLOT.
     * @param serial Optional stable serial, at most 16 bytes.
     * @param error Optional error detail.
     * @return Response, or std::nullopt on failure.
     */
    std::optional<CreateResponse> create_pad(Profile profile,
                                             std::uint32_t slot = AUTO_SLOT,
                                             std::span<const std::uint8_t> serial = {},
                                             Error *error = nullptr);

    /**
     * @brief Destroy a virtual controller.
     *
     * @param slot Controller slot.
     * @param error Optional error detail.
     * @return True on success.
     */
    bool destroy(std::uint32_t slot, Error *error = nullptr);

    /**
     * @brief Submit an encoded HID input report.
     *
     * @param slot Controller slot.
     * @param report Encoded report, including the report ID.
     * @param error Optional error detail.
     * @return True on success.
     */
    bool submit(std::uint32_t slot, const EncodedReport &report, Error *error = nullptr);

    /**
     * @brief Read the next queued output report without waiting.
     *
     * Do not mix this call with wait_output() on the same slot concurrently:
     * both consume the same queue.
     *
     * @param slot Controller slot.
     * @param error Returns Error::none when no report is pending. Protocol 2
     *              cannot distinguish this from a missing slot.
     * @return Output event, or std::nullopt when no report is available.
     */
    std::optional<OutputEvent> read_output(std::uint32_t slot, Error *error = nullptr);

    /**
     * @brief Wait for the next output report of a controller.
     *
     * Uses `IOCTL_WAIT_OUTPUT` (protocol 3). The request stays pending in the
     * driver until feedback arrives, the slot is destroyed or the handle is
     * closed. A client-side timeout cancels the request with `CancelIoEx`, so
     * the driver never needs a timer and the call releases the handle for
     * concurrent input submissions.
     *
     * `timeout_ms == 0` degenerates to read_output(). When the installed
     * driver does not implement protocol 3, the call fails with
     * Error::not_supported; callers that support older drivers should fall
     * back to polling. A second concurrent wait on the same slot fails
     * immediately with Error::busy and does not disturb the first wait.
     *
     * @param slot Controller slot.
     * @param timeout_ms Maximum time to wait in milliseconds.
     * @param error Optional error detail.
     * @return Output event, or std::nullopt on timeout/cancellation/error.
     */
    std::optional<OutputEvent> wait_output(std::uint32_t slot,
                                           std::uint32_t timeout_ms,
                                           Error *error = nullptr);

    /**
     * @brief Query controller information.
     *
     * @param slot Controller slot.
     * @param error Optional error detail.
     * @return Device info, or std::nullopt on failure.
     */
    std::optional<DeviceInfo> device_info(std::uint32_t slot, Error *error = nullptr);

  private:
    explicit Client(HANDLE handle) noexcept;

    HANDLE handle_ { INVALID_HANDLE_VALUE };

    /**
     * @brief Instance ID returned by create for each live slot.
     *
     * destroy()/close() use it to remove the non-present VHF devnode that VHF
     * leaves behind. Keeping the driver-provided value avoids duplicating the
     * driver's identity derivation in the client.
     */
    std::map<std::uint32_t, std::array<std::uint8_t, 16>> identities_;
  };

}  // namespace apollo::hid

#endif
