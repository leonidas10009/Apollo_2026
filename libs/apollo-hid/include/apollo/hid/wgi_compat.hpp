/**
 * @file include/apollo/hid/wgi_compat.hpp
 * @brief Scoped Windows.Gaming.Input compatibility shim for virtual DualSense.
 *
 * Windows ships a GameInput mapping for the physical DualSense
 * (`054C:0CE6`) that carries DualSense haptics and vendor sensor metadata.
 * Windows.Gaming.Input tries to build a Gamepad through that mapping before it
 * falls back to the generic HID RawGameController provider. A VHF virtual pad
 * has no USB audio/haptics endpoints, so that provider drops it completely.
 *
 * The shim writes a **per-VIN/PID priority mapping** under
 * `HKLM\SYSTEM\CurrentControlSet\Control\GameInput\Devices\...` with a neutral
 * DS4-style haptic hint and no sensor claims. WGI then enumerates the virtual
 * pad as a RawGameController, which is enough for input discovery. The key is
 * marked as Apollo-owned and is removed when the session ends or on the next
 * startup after a crash.
 *
 * Safety rules:
 * - only DualSense/DualSense Edge;
 * - never overwrite an existing key that Apollo did not create;
 * - never enable while a physical DualSense of the same identity is present;
 * - requires administrator/SYSTEM (the Apollo service already runs as SYSTEM);
 * - enable before creating the virtual pad so WGI sees the mapping at arrival.
 */
#pragma once

#ifdef _WIN32

  #include "error.hpp"
  #include "protocol.hpp"

  #include <memory>

namespace apollo::hid {

  /**
   * @brief Why the WGI shim could not be enabled.
   */
  enum class WgiCompatReason {
    none = 0,
    unsupported_profile,
    physical_controller_present,
    conflict,
    elevation_required,
    io_error,
  };

  /**
   * @brief Human-readable text for a shim result.
   *
   * @param reason Result code.
   * @return Static English description.
   */
  constexpr const char *wgi_compat_reason_text(WgiCompatReason reason) noexcept {
    switch (reason) {
      case WgiCompatReason::none:
        return "enabled";
      case WgiCompatReason::unsupported_profile:
        return "profile has no WGI compatibility mapping";
      case WgiCompatReason::physical_controller_present:
        return "a physical DualSense is present; the shim is skipped";
      case WgiCompatReason::conflict:
        return "another product already owns the GameInput priority mapping";
      case WgiCompatReason::elevation_required:
        return "administrator or SYSTEM rights are required";
      case WgiCompatReason::io_error:
        return "the GameInput mapping could not be written";
    }
    return "unknown";
  }

  /**
   * @brief Owns one scoped WGI compatibility mapping.
   *
   * Move-only. The mapping is reference-counted inside the process, so several
   * virtual DualSense pads can share it. The last session removes the key.
   */
  class WgiCompatSession {
  public:
    WgiCompatSession() noexcept;
    ~WgiCompatSession();

    WgiCompatSession(const WgiCompatSession &) = delete;
    WgiCompatSession &operator=(const WgiCompatSession &) = delete;
    WgiCompatSession(WgiCompatSession &&other) noexcept;
    WgiCompatSession &operator=(WgiCompatSession &&other) noexcept;

    /**
     * @brief Enable the shim for one profile.
     *
     * Call before creating the virtual pad. If the profile is not a DualSense,
     * or a physical controller is present, the returned session is inactive
     * and `reason` explains why.
     *
     * @param profile Requested profile.
     * @param reason Optional detailed reason.
     * @return Session. An inactive session is still a valid object.
     */
    static WgiCompatSession enable(Profile profile, WgiCompatReason *reason = nullptr);

    /**
     * @brief Check whether this session owns an active mapping.
     *
     * @return True when the mapping is present.
     */
    bool active() const noexcept;

    /**
     * @brief Remove Apollo-owned stale mappings from a previous crash.
     *
     * Safe to call at service startup. It only deletes keys whose
     * `ApolloWgiCompat` marker is 1.
     *
     * @return Number of stale keys removed.
     */
    static unsigned recover_stale() noexcept;

  private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
  };

}  // namespace apollo::hid

#endif
