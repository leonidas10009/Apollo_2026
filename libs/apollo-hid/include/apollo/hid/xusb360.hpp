/**
 * @file include/apollo/hid/xusb360.hpp
 * @brief Experimental Xbox 360 XUSB/XInput pad.
 *
 * This is the client side of the XUSB companion: it creates a software device
 * that the companion driver binds, publishes the pad state through a shared
 * section, and reads rumble/LED feedback. It is deliberately independent from
 * the HID `Client` API and from the profile registry.
 *
 * Requirements:
 * - `apollohid.inf` installed (admin); it contains the HID service and the XUSB
 *   companion;
 * - the caller can create a software device (admin, or the Apollo service
 *   running as SYSTEM).
 *
 * See docs/XUSB360.md.
 */
#pragma once

#ifdef _WIN32

  #include "error.hpp"
  #include "profile.hpp"
  #include "report.hpp"
  #include "xusb360_contract.h"

  #include <guiddef.h>

  #include <cstdint>
  #include <memory>
  #include <optional>

namespace apollo::hid {

  /**
   * @brief Translate Apollo button bits to XInput `wButtons`.
   *
   * Guide/mute/touchpad buttons have no XInput equivalent and are ignored.
   *
   * @param buttons Apollo Button bitmask.
   * @return XInput `wButtons` value.
   */
  std::uint16_t xusb360_buttons(std::uint32_t buttons) noexcept;

  /**
   * @brief Fill the shared input state from a portable gamepad state.
   *
   * Y axes are inverted: Apollo uses the DirectInput convention (positive
   * down), XInput uses positive up.
   *
   * @param state Portable gamepad state.
   * @param input Destination input block. `input_sequence` is not touched.
   */
  void xusb360_write_state(const GamepadState &state, APOLLO_XUSB360_INPUT &input) noexcept;

  /**
   * @brief Reset a shared section for a new owner.
   *
   * The owner token guarantees that no other process is writing the section.
   * Zeroing the complete block also clears a stale odd seqlock left by a
   * crashed writer; without this reset the companion would reject every
   * subsequent input report while the pad still looked connected.
   *
   * @param shared Shared section to initialize.
   * @param identity Packed XUSB identity, or zero for the default.
   */
  void xusb360_reset_shared(APOLLO_XUSB360_SHARED &shared,
                            std::uint32_t identity) noexcept;

  /**
   * @brief Compare two shared input blocks without sequence or packet fields.
   *
   * The packet number must advance only when the controller state changes,
   * matching a physical xusb22 pad. Sequence counters, identity and reserved
   * fields do not represent input.
   *
   * @param left First input block.
   * @param right Second input block.
   * @return True when the controls and connection state are equal.
   */
  bool xusb360_pad_state_equal(const APOLLO_XUSB360_INPUT &left,
                               const APOLLO_XUSB360_INPUT &right) noexcept;

  /**
   * @brief Stable non-null ContainerID for one Apollo XUSB pad.
   *
   * Windows assigns the null-sentinel container to a software device when
   * `SwDeviceCreate` receives no `pContainerId`. On current Windows builds
   * xinput1_4 then skips slot 0 for that device (the "slot-1-skip" bug), so a
   * virtual pad can appear at slot 1 while slot 0 stays empty. Every Apollo
   * XUSB pad therefore passes an explicit container derived from its index.
   *
   * @param index XInput slot/index, 0..APOLLO_XUSB360_MAX_PADS-1.
   * @return Non-null, stable, per-index container GUID.
   */
  GUID xusb360_container_id(std::uint32_t index) noexcept;

  /**
   * @brief Map a profile to the XUSB VID/PID identity.
   *
   * @param profile Apollo profile.
   * @return Packed XUSB identity (VID low word, PID high word).
   */
  std::uint32_t xusb360_identity_for_profile(Profile profile) noexcept;

  /**
   * @brief Convert companion output feedback to the portable Feedback type.
   *
   * @param output Shared output block.
   * @return Feedback, or std::nullopt when no flag is set.
   */
  std::optional<Feedback> xusb360_feedback(const APOLLO_XUSB360_OUTPUT &output) noexcept;

  /**
   * @brief One virtual Xbox 360 pad backed by the XUSB companion.
   *
   * Move-only. The software device is removed when the object is closed or
   * destroyed.
   */
  class Xusb360Pad {
  public:
    Xusb360Pad() noexcept;
    ~Xusb360Pad();

    Xusb360Pad(const Xusb360Pad &) = delete;
    Xusb360Pad &operator=(const Xusb360Pad &) = delete;
    Xusb360Pad(Xusb360Pad &&other) noexcept;
    Xusb360Pad &operator=(Xusb360Pad &&other) noexcept;

    /**
     * @brief Create the shared section and the XUSB software device.
     *
     * @param index XInput slot/index, 0..APOLLO_XUSB360_MAX_PADS-1.
     * @param error Optional error detail.
     * @param identity Optional XUSB identity packed with APOLLO_XUSB_IDENTITY.
     *        Zero keeps the default Xbox 360 identity 045E:028E.
     * @param container Optional container GUID shared with a HID sibling.
     *        Null keeps the stable per-index container.
     * @param restart_for_wgi Restart the devnode once after it starts so
     *        Windows.Gaming.Input re-evaluates the `xinputhid` upper-filter
     *        gate. WGI ignores the gate on the first arrival; a re-arrival is
     *        the documented technique that admits the companion to WGI's XUSB
     *        dispatch. The restart is transparent to XInput and is skipped
     *        when the caller passes false.
     * @return Pad, or std::nullopt on failure.
     */
    static std::optional<Xusb360Pad> create(std::uint32_t index,
                                            Error *error = nullptr,
                                            std::uint32_t identity = 0,
                                            const GUID *container = nullptr,
                                            bool restart_for_wgi = true);

    /// @return True when the section and device are open.
    bool is_open() const noexcept;

    /// @return XInput slot index.
    std::uint32_t index() const noexcept;

    /**
     * @brief Whether the WGI re-arrival was attempted and succeeded.
     *
     * Diagnostics only. A false value does not mean XInput is broken; it means
     * Windows.Gaming.Input may still skip the pad until the device is
     * restarted or the package is reinstalled.
     *
     * @return True when the post-create WGI restart completed.
     */
    bool wgi_restart_succeeded() const noexcept;

    /**
     * @brief Whether the live XUSB instance carries the xinputhid filter.
     *
     * @return True when `UpperFilters` contains `xinputhid`.
     */
    bool upper_filter_present() const noexcept;

    /**
     * @brief Publish one pad state.
     *
     * @param state Portable gamepad state.
     * @param error Optional error detail.
     * @return True on success.
     */
    bool submit(const GamepadState &state, Error *error = nullptr);

    /**
     * @brief Read the latest rumble/LED feedback.
     *
     * @param error Optional error detail.
     * @return Feedback when a new output report is available.
     */
    std::optional<Feedback> read_feedback(Error *error = nullptr);

    /// @brief Remove the software device and release the section.
    void close() noexcept;

  private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
  };

}  // namespace apollo::hid

#endif
