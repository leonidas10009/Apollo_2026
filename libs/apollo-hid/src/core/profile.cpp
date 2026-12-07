/**
 * @file src/core/profile.cpp
 * @brief Static profile registry and name translation.
 */
#include <apollo/hid/profile.hpp>

#include "descriptors.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <string>

namespace apollo::hid {
  namespace {

    /// Native Switch Pro auxiliary reports: subcommand reply and command ACK.
    constexpr std::array<ReportFormat, 2> switch_input_reports {{
      {0x21, 64},
      {0x81, 64},
    }};

    /// Native Switch Pro output reports: rumble-only and USB proprietary commands.
    constexpr std::array<ReportFormat, 2> switch_output_reports {{
      {0x10, 64},
      {0x80, 64},
    }};

    /// Profiles implemented in this build.
    const std::array<ProfileInfo, 10> profiles {{
      {
        Profile::generic,
        "generic",
        0x1209,
        0x0001,
        0x0100,
        detail::generic_gamepad_descriptor(),
        Capability {},
        1,
        7,
        0,
        0,
      },
      {
        Profile::dualshock4,
        "dualshock4",
        0x054C,
        0x09CC,
        0x0100,
        detail::dualshock4_descriptor(),
        Capability::rumble | Capability::rgb_led | Capability::touchpad | Capability::imu |
          Capability::battery,
        1,
        64,
        0x05,
        32,
      },
      {
        Profile::dualsense,
        "dualsense",
        0x054C,
        0x0CE6,
        0x8111,
        detail::dualsense_descriptor(),
        Capability::rumble | Capability::rgb_led | Capability::player_leds |
          Capability::touchpad | Capability::imu | Capability::battery |
          Capability::adaptive_triggers,
        1,
        64,
        0x02,
        48,
      },
      {
        Profile::dualsense_edge,
        "dualsense_edge",
        0x054C,
        0x0DF2,
        0x8111,
        detail::dualsense_descriptor(),
        Capability::rumble | Capability::rgb_led | Capability::player_leds |
          Capability::touchpad | Capability::imu | Capability::battery |
          Capability::adaptive_triggers | Capability::paddles,
        1,
        64,
        0x02,
        48,
      },
      {
        Profile::xbox_one,
        "xbox_one",
        0x045E,
        0x02D1,
        0x0408,
        detail::xbox_hid_descriptor(),
        Capability::rumble | Capability::trigger_rumble | Capability::battery,
        1,
        17,
        0x03,
        5,
      },
      {
        Profile::xbox_series,
        "xbox_series",
        0x045E,
        0x0B12,
        0x0500,
        detail::xbox_hid_descriptor(),
        Capability::rumble | Capability::trigger_rumble | Capability::battery,
        1,
        17,
        0x03,
        5,
      },
      {
        Profile::xbox_elite,
        "xbox_elite",
        0x045E,
        0x0B00,
        0x0903,
        detail::xbox_hid_descriptor(),
        Capability::rumble | Capability::trigger_rumble | Capability::battery |
          Capability::paddles,
        1,
        17,
        0x03,
        5,
      },
      {
        Profile::switch_pro,
        "switch_pro",
        0x057E,
        0x2009,
        0x0210,
        detail::switch_pro_descriptor(),
        Capability::rumble | Capability::player_leds | Capability::imu |
          Capability::battery,
        0x30,
        64,
        0x01,
        64,
        switch_input_reports,
        switch_output_reports,
      },
      {
        Profile::steam_controller,
        "steam_controller",
        0x28DE,
        0x1142,
        0x0001,
        detail::steam_descriptor(),
        Capability::rumble | Capability::touchpad | Capability::imu |
          Capability::battery | Capability::paddles,
        1,
        64,
        0x02,
        6,
      },
      {
        Profile::steam_deck,
        "steam_deck",
        0x28DE,
        0x1205,
        0x0001,
        detail::steam_descriptor(),
        Capability::rumble | Capability::touchpad | Capability::imu |
          Capability::battery | Capability::paddles,
        1,
        64,
        0x02,
        6,
      },
    }};

    /**
     * @brief Lowercase an ASCII profile name.
     *
     * @param name Input name.
     * @return Lowercase copy.
     */
    std::string lowercase(std::string_view name) {
      std::string result(name);
      std::transform(result.begin(), result.end(), result.begin(), [](unsigned char ch) {
        return static_cast<char>(std::tolower(ch));
      });
      return result;
    }

  }  // namespace

  const ProfileInfo *profile_info(Profile profile) {
    const auto iter = std::find_if(profiles.begin(), profiles.end(), [profile](const ProfileInfo &info) {
      return info.profile == profile;
    });
    return iter == profiles.end() ? nullptr : &*iter;
  }

  std::span<const ProfileInfo> supported_profiles() {
    return profiles;
  }

  std::optional<Profile> profile_from_string(std::string_view name) {
    const auto value = lowercase(name);

    if (value == "generic" || value == "hid") {
      return Profile::generic;
    }
    if (value == "xbox360" || value == "x360" || value == "xbox_360") {
      return Profile::xbox_360;
    }
    if (value == "xboxone" || value == "xone" || value == "xbox_one") {
      return Profile::xbox_one;
    }
    if (value == "xboxseries" || value == "xseries" || value == "xbox_series") {
      return Profile::xbox_series;
    }
    if (value == "xboxelite" || value == "elite" || value == "elite_2" ||
        value == "xbox_elite") {
      return Profile::xbox_elite;
    }
    if (value == "dualshock4" || value == "dualshock_4" || value == "ds4" ||
        value == "ps4") {
      return Profile::dualshock4;
    }
    if (value == "dualsense" || value == "ds5" || value == "ps5") {
      return Profile::dualsense;
    }
    if (value == "dualsense_edge" || value == "dualsenseedge" ||
        value == "ds5_edge" || value == "ps5_edge" || value == "edge") {
      return Profile::dualsense_edge;
    }
    if (value == "switch_pro" || value == "switchpro" || value == "switch" ||
        value == "pro_controller") {
      return Profile::switch_pro;
    }
    if (value == "steam_controller" || value == "steamcontroller" ||
        value == "steam" || value == "valve_steam_controller") {
      return Profile::steam_controller;
    }
    if (value == "steam_deck" || value == "deck" || value == "steamdeck") {
      return Profile::steam_deck;
    }
    return std::nullopt;
  }

  std::string_view profile_name(Profile profile) {
    switch (profile) {
      case Profile::generic:
        return "generic";
      case Profile::xbox_360:
        return "xbox_360";
      case Profile::xbox_one:
        return "xbox_one";
      case Profile::xbox_series:
        return "xbox_series";
      case Profile::xbox_elite:
        return "xbox_elite";
      case Profile::dualshock4:
        return "dualshock4";
      case Profile::dualsense:
        return "dualsense";
      case Profile::dualsense_edge:
        return "dualsense_edge";
      case Profile::switch_pro:
        return "switch_pro";
      case Profile::steam_controller:
        return "steam_controller";
      case Profile::steam_deck:
        return "steam_deck";
    }
    return "unknown";
  }

}  // namespace apollo::hid
