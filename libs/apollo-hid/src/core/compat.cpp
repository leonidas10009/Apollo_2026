/**
 * @file src/core/compat.cpp
 * @brief Detection-API compatibility matrix.
 */
#include <apollo/hid/compat.hpp>

#include <algorithm>
#include <array>

namespace apollo::hid {
  namespace {

    constexpr InputApi hid_surfaces =
      InputApi::hid | InputApi::direct_input | InputApi::raw_input |
      InputApi::sdl | InputApi::windows_gaming_input | InputApi::browser_gamepad;

    constexpr InputApi playstation_surfaces =
      hid_surfaces | InputApi::steam_input | InputApi::playstation_sdk;

    constexpr InputApi switch_surfaces =
      InputApi::hid | InputApi::direct_input | InputApi::raw_input |
      InputApi::sdl | InputApi::browser_gamepad;

    constexpr InputApi xusb_surfaces =
      InputApi::xinput | InputApi::windows_gaming_input | InputApi::sdl |
      InputApi::browser_gamepad | InputApi::steam_input;

    constexpr std::array<InputApiInfo, 9> api_table {{
      {
        InputApi::hid,
        "hid",
        "SetupAPI HIDClass enumeration, HidD_* attributes and ReadFile.",
        "A HID gamepad collection (Usage Page 1, Usage 5) with a valid report descriptor.",
      },
      {
        InputApi::direct_input,
        "direct_input",
        "DirectInput 8 enumeration through the HID game controller class.",
        "Axes, buttons and a POV exposed by the HID descriptor.",
      },
      {
        InputApi::raw_input,
        "raw_input",
        "Raw Input device list and WM_INPUT reports.",
        "A HID collection registered by the application; the report bytes are delivered unchanged.",
      },
      {
        InputApi::sdl,
        "sdl",
        "SDL2/SDL3 gamepad enumeration (HIDAPI or the XInput backend).",
        "A recognised HID identity or a real XUSB/XInput slot.",
      },
      {
        InputApi::xinput,
        "xinput",
        "xinput1_3/xinput1_4 XInputGetState and XInputGetCapabilities.",
        "A GUID_DEVINTERFACE_XUSB device answered by xusb22.sys or the Apollo companion.",
      },
      {
        InputApi::windows_gaming_input,
        "windows_gaming_input",
        "Windows.Gaming.Input Gamepad/RawGameController enumeration.",
        "A HIDClass/XnaComposite device or an XUSB device with the xinputhid filter.",
      },
      {
        InputApi::browser_gamepad,
        "browser_gamepad",
        "Chromium/Firefox gamepad API (XInput or Raw Input under the hood).",
        "The same transport that XInput or Raw Input exposes.",
      },
      {
        InputApi::steam_input,
        "steam_input",
        "Steam Input controller detection and binding.",
        "A native HID report set or a standard XInput pad with a stable identity.",
      },
      {
        InputApi::playstation_sdk,
        "playstation_sdk",
        "Sony libScePad native DualShock 4/DualSense detection.",
        "The native PlayStation report, feature reports and a stable pairing identity.",
      },
    }};

  }  // namespace

  std::span<const InputApiInfo> input_apis() noexcept {
    return api_table;
  }

  const InputApiInfo *input_api_info(InputApi api) noexcept {
    const auto iter = std::find_if(api_table.begin(), api_table.end(), [api](const InputApiInfo &info) {
      return info.api == api;
    });
    return iter == api_table.end() ? nullptr : &*iter;
  }

  bool profile_requires_xusb(Profile profile) noexcept {
    switch (profile) {
      case Profile::xbox_360:
      case Profile::xbox_one:
      case Profile::xbox_series:
      case Profile::xbox_elite:
        return true;
      case Profile::generic:
      case Profile::dualshock4:
      case Profile::dualsense:
      case Profile::dualsense_edge:
      case Profile::switch_pro:
      case Profile::steam_controller:
      case Profile::steam_deck:
        return false;
    }
    return false;
  }

  bool profile_has_native_playstation_sdk(Profile profile) noexcept {
    switch (profile) {
      case Profile::dualshock4:
      case Profile::dualsense:
      case Profile::dualsense_edge:
        return true;
      case Profile::generic:
      case Profile::xbox_360:
      case Profile::xbox_one:
      case Profile::xbox_series:
      case Profile::xbox_elite:
      case Profile::switch_pro:
      case Profile::steam_controller:
      case Profile::steam_deck:
        return false;
    }
    return false;
  }

  bool profile_has_native_steam_input(Profile profile) noexcept {
    switch (profile) {
      case Profile::dualshock4:
      case Profile::dualsense:
      case Profile::dualsense_edge:
      case Profile::switch_pro:
        return true;
      case Profile::generic:
      case Profile::xbox_360:
      case Profile::xbox_one:
      case Profile::xbox_series:
      case Profile::xbox_elite:
      case Profile::steam_controller:
      case Profile::steam_deck:
        return false;
    }
    return false;
  }

  DetectionPlan detection_plan(Profile profile, CompatibilityMode mode) noexcept {
    DetectionPlan plan;
    plan.profile = profile;

    switch (profile) {
      case Profile::generic:
        plan.backend = Backend::vhf_hid;
        plan.covered_apis = hid_surfaces;
        plan.optional_apis = InputApi::xinput | InputApi::steam_input;
        plan.note = "minimal 4-axis/8-button gamepad; generic third-party pads use it by design";
        break;

      case Profile::dualshock4:
        plan.backend = Backend::vhf_hid;
        plan.covered_apis = playstation_surfaces;
        plan.optional_apis = InputApi::xinput;
        plan.note = "native USB/BT DualShock 4 reports and feature reports";
        break;

      case Profile::dualsense:
        plan.backend = Backend::vhf_hid;
        plan.covered_apis = playstation_surfaces;
        plan.optional_apis = InputApi::xinput;
        plan.note = "native USB 0x01/0x02 DualSense reports, feature reports and adaptive triggers";
        break;

      case Profile::dualsense_edge:
        plan.backend = Backend::vhf_hid;
        plan.covered_apis = playstation_surfaces;
        plan.optional_apis = InputApi::xinput;
        plan.note = "DualSense layout with raw Edge paddle/Fn bits; Edge-specific firmware reports are deferred";
        break;

      case Profile::switch_pro:
        plan.backend = Backend::vhf_hid;
        plan.covered_apis = switch_surfaces | InputApi::steam_input;
        plan.optional_apis = InputApi::windows_gaming_input | InputApi::xinput;
        plan.note = "native 0x30/0x21/0x81 Nintendo reports; SDL/Steam native protocol";
        break;

      case Profile::steam_controller:
      case Profile::steam_deck:
        plan.backend = Backend::vhf_hid;
        plan.covered_apis = InputApi::hid | InputApi::direct_input |
                            InputApi::raw_input | InputApi::browser_gamepad;
        plan.optional_apis = InputApi::sdl | InputApi::windows_gaming_input |
                             InputApi::steam_input | InputApi::xinput;
        plan.note = "compatibility HID descriptor, not the native Valve protocol; use a native profile for Steam";
        break;

      case Profile::xbox_360:
      case Profile::xbox_one:
      case Profile::xbox_series:
      case Profile::xbox_elite:
        plan.backend = Backend::xusb360;
        plan.covered_apis = xusb_surfaces;
        plan.optional_apis = InputApi::hid | InputApi::direct_input | InputApi::raw_input;
        plan.note = "production XInput path through the Apollo XUSB companion; the HID Xbox profile is diagnostic";
        break;
    }

    // The Xbox HID profiles exist in the registry but are not the production
    // path. Keep the optional APIs honest: they are available only when the
    // caller explicitly creates the diagnostic HID profile.
    if (!profile_requires_xusb(profile) && mode == CompatibilityMode::hid_and_xusb) {
      plan.optional_apis |= InputApi::xinput;
      plan.duplicates_when_optional = true;
      plan.note = "opt-in HID+XUSB: an extra Xbox 360 XUSB pad mirrors this profile for XInput-only apps";
    }

    if (profile_requires_xusb(profile)) {
      plan.requires_elevation = true;
      if (mode == CompatibilityMode::hid_and_xusb) {
        // The XUSB path is already the production backend. The HID diagnostic
        // profile is an optional second device, not a requirement.
        plan.duplicates_when_optional = true;
        plan.note = "XUSB is already active; an additional diagnostic HID pad can be requested separately";
      }
    }

    if (mode == CompatibilityMode::hid_and_xusb && !profile_requires_xusb(profile)) {
      plan.requires_elevation = true;
    }

    return plan;
  }

  bool plan_covers(const DetectionPlan &plan, InputApi api) noexcept {
    if (api == InputApi::none) {
      return false;
    }
    return has_api(plan.covered_apis, api) || has_api(plan.optional_apis, api);
  }

  std::string_view backend_name(Backend backend) noexcept {
    switch (backend) {
      case Backend::vhf_hid:
        return "vhf_hid";
      case Backend::xusb360:
        return "xusb360";
    }
    return "unknown";
  }

}  // namespace apollo::hid
