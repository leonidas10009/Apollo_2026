/**
 * @file include/apollo/hid/compat.hpp
 * @brief Detection-API compatibility matrix for Apollo virtual controllers.
 *
 * Windows exposes gamepads through several independent stacks. A profile that
 * is visible to DirectInput is not automatically visible to XInput, and a pad
 * that SDL enumerates through HIDAPI may be invisible to Windows.Gaming.Input
 * if it is a root-enumerated XUSB companion. This module centralises the
 * question "which detection systems can see this profile, and through which
 * backend?" so the host, the tools and the tests share one answer.
 *
 * The matrix is deliberately conservative: an API is marked covered only when
 * the profile exposes the transport and the descriptor that the API needs. It
 * is not a claim that every game will bind the pad without a user mapping.
 */
#pragma once

#include "profile.hpp"

#include <cstdint>
#include <span>
#include <string_view>

namespace apollo::hid {

  /**
   * @brief Input detection APIs available on Windows.
   *
   * Values are a bitmask so one plan can describe every covered surface.
   * `hid` means raw HID enumeration and `HidD_*`/`ReadFile` access; it is the
   * transport behind DirectInput, Raw Input and HIDAPI.
   */
  enum class InputApi : std::uint32_t {
    none = 0,
    hid = 1U << 0,
    direct_input = 1U << 1,
    raw_input = 1U << 2,
    sdl = 1U << 3,
    xinput = 1U << 4,
    windows_gaming_input = 1U << 5,
    browser_gamepad = 1U << 6,
    steam_input = 1U << 7,
    playstation_sdk = 1U << 8,
  };

  /// @brief Combine two API flags.
  constexpr InputApi operator|(InputApi left, InputApi right) noexcept {
    return static_cast<InputApi>(static_cast<std::uint32_t>(left) |
                                 static_cast<std::uint32_t>(right));
  }

  /// @brief Intersect two API flags.
  constexpr InputApi operator&(InputApi left, InputApi right) noexcept {
    return static_cast<InputApi>(static_cast<std::uint32_t>(left) &
                                 static_cast<std::uint32_t>(right));
  }

  /// @brief Add API flags in place.
  constexpr InputApi &operator|=(InputApi &left, InputApi right) noexcept {
    left = left | right;
    return left;
  }

  /**
   * @brief Check whether one API is present in a bitmask.
   *
   * @param mask API bitmask.
   * @param api API to test.
   * @return True when the API bit is set.
   */
  constexpr bool has_api(InputApi mask, InputApi api) noexcept {
    return (static_cast<std::uint32_t>(mask) & static_cast<std::uint32_t>(api)) != 0;
  }

  /**
   * @brief Device backend that exposes a profile.
   */
  enum class Backend : std::uint32_t {
    vhf_hid = 0,  ///< UMDF2 + VHF HID child (DirectInput/Raw Input/HIDAPI).
    xusb360 = 1,  ///< UMDF2 XUSB companion (XInput/WGI/GameInput).
  };

  /**
   * @brief Optional companion policy.
   *
   * `native` keeps the profile on its production backend. `hid_and_xusb`
   * creates an additional Xbox 360-compatible XUSB pad for applications that
   * only speak XInput. The extra pad is opt-in because SDL/DirectInput will
   * legitimately list both devices and the user may bind the wrong one.
   */
  enum class CompatibilityMode : std::uint32_t {
    native = 0,
    hid_and_xusb = 1,
  };

  /**
   * @brief Human-readable documentation for one detection API.
   */
  struct InputApiInfo {
    InputApi api;  ///< API flag.
    std::string_view name;  ///< Short name used by tools.
    std::string_view detection;  ///< How Windows exposes the device to this API.
    std::string_view requirement;  ///< What the profile/backend must provide.
  };

  /**
   * @brief Result of mapping one profile to the detection matrix.
   */
  struct DetectionPlan {
    Profile profile {};  ///< Profile described by this plan.
    Backend backend {Backend::vhf_hid};  ///< Production backend.
    InputApi covered_apis {InputApi::none};  ///< APIs covered by the backend.
    InputApi optional_apis {InputApi::none};  ///< APIs available with an opt-in companion.
    bool requires_elevation {};  ///< True when the backend creates a software devnode.
    bool duplicates_when_optional {};  ///< True when the opt-in companion adds a second pad.
    std::string_view note {};  ///< Profile-specific caveat.
  };

  /**
   * @brief List the detection APIs in a stable order.
   *
   * @return Span valid for the process lifetime.
   */
  std::span<const InputApiInfo> input_apis() noexcept;

  /**
   * @brief Look up documentation for one API.
   *
   * @param api API flag (must contain exactly one bit for a useful result).
   * @return Entry, or nullptr for `none`/unknown.
   */
  const InputApiInfo *input_api_info(InputApi api) noexcept;

  /**
   * @brief Get the detection plan for a profile.
   *
   * @param profile Requested profile.
   * @param mode Native or opt-in HID+XUSB companion.
   * @return Plan. An unsupported profile has an empty `covered_apis` and a
   *         note explaining why.
   */
  DetectionPlan detection_plan(Profile profile,
                               CompatibilityMode mode = CompatibilityMode::native) noexcept;

  /**
   * @brief Check whether a plan covers one API.
   *
   * Optional APIs count as covered when the caller explicitly requested the
   * opt-in companion; the plan already reflects that mode.
   *
   * @param plan Detection plan.
   * @param api API to test.
   * @return True when covered or optional.
   */
  bool plan_covers(const DetectionPlan &plan, InputApi api) noexcept;

  /**
   * @brief Get the canonical backend name.
   *
   * @param backend Backend value.
   * @return "vhf_hid", "xusb360" or "unknown".
   */
  std::string_view backend_name(Backend backend) noexcept;

  /**
   * @brief Check whether a profile uses the XUSB/XInput production path.
   *
   * @param profile Profile value.
   * @return True for Xbox 360/One/Series/Elite.
   */
  bool profile_requires_xusb(Profile profile) noexcept;

  /**
   * @brief Check whether a profile has a native PlayStation SDK layout.
   *
   * @param profile Profile value.
   * @return True for DualShock 4, DualSense and DualSense Edge.
   */
  bool profile_has_native_playstation_sdk(Profile profile) noexcept;

  /**
   * @brief Check whether Steam Input has a native HID protocol for a profile.
   *
   * Steam can still map a generic HID pad. This predicate only reports the
   * profiles whose native reports Steam recognises directly.
   *
   * @param profile Profile value.
   * @return True for DS4, DS5, Edge and Switch Pro.
   */
  bool profile_has_native_steam_input(Profile profile) noexcept;

}  // namespace apollo::hid
