/**
 * @file include/apollo/hid/version.hpp
 * @brief Compile-time versions of the Apollo HID client and driver.
 *
 * This header is the single source of truth for both versions. The driver
 * CMake project parses the driver macros to stamp the INF and DLL resources, so
 * the version reported by IOCTL_GET_VERSION cannot drift from the package.
 */
#pragma once

#include <cstdint>

/// Apollo HID client/core version. Bumped for client-visible changes.
#define APOLLO_HID_VERSION_MAJOR 0
#define APOLLO_HID_VERSION_MINOR 8
#define APOLLO_HID_VERSION_PATCH 0
#define APOLLO_HID_VERSION_STRING "0.8.0"

/// Driver package version. Bumped for every driver build.
#define APOLLO_HID_DRIVER_VERSION_MAJOR 0
#define APOLLO_HID_DRIVER_VERSION_MINOR 1
#define APOLLO_HID_DRIVER_VERSION_PATCH 6
#define APOLLO_HID_DRIVER_VERSION_BUILD 0
#define APOLLO_HID_DRIVER_VERSION_STRING "0.1.6.0"

namespace apollo::hid {

  /**
   * @brief Pack a four-part version the same way IOCTL_GET_VERSION does.
   *
   * @param major Major version.
   * @param minor Minor version.
   * @param patch Patch version.
   * @param build Build version.
   * @return Packed major/minor/patch/build value.
   */
  constexpr std::uint32_t pack_version(std::uint32_t major,
                                       std::uint32_t minor,
                                       std::uint32_t patch,
                                       std::uint32_t build) noexcept {
    return (major << 24) | (minor << 16) | (patch << 8) | build;
  }

  /// Driver version reported by this build, packed as 0xMMmmppbb.
  inline constexpr std::uint32_t DRIVER_VERSION_PACKED = pack_version(
    APOLLO_HID_DRIVER_VERSION_MAJOR,
    APOLLO_HID_DRIVER_VERSION_MINOR,
    APOLLO_HID_DRIVER_VERSION_PATCH,
    APOLLO_HID_DRIVER_VERSION_BUILD);

  /// Client/core version reported by this build, packed as 0xMMmmppbb.
  inline constexpr std::uint32_t CLIENT_VERSION_PACKED = pack_version(
    APOLLO_HID_VERSION_MAJOR,
    APOLLO_HID_VERSION_MINOR,
    APOLLO_HID_VERSION_PATCH,
    0);

}  // namespace apollo::hid
