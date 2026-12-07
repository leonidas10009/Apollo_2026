/**
 * @file include/apollo/hid/error.hpp
 * @brief Stable client-side error codes.
 */
#pragma once

#include <string_view>

namespace apollo::hid {

  /**
   * @brief Client-visible error categories.
   *
   * The values are stable and must not be reordered without bumping the
   * protocol version.
   */
  enum class Error {
    none = 0,
    invalid_argument,
    driver_unavailable,
    access_denied,
    unsupported_profile,
    device_limit,
    slot_in_use,
    slot_not_found,
    io_error,
    timeout,
    cancelled,
    unknown,
    not_supported,
    busy,
    device_not_ready,
    elevation_required,
  };

  /**
   * @brief Human-readable error text.
   *
   * @param error Error value.
   * @return Static English description.
   */
  constexpr std::string_view error_message(Error error) {
    switch (error) {
      case Error::none:
        return "no error";
      case Error::invalid_argument:
        return "invalid argument";
      case Error::driver_unavailable:
        return "Apollo HID driver is not installed or not running";
      case Error::access_denied:
        return "access denied while opening the Apollo HID driver";
      case Error::unsupported_profile:
        return "the requested profile is not implemented";
      case Error::device_limit:
        return "the maximum number of virtual controllers is already in use";
      case Error::slot_in_use:
        return "the requested controller slot or device identity is already in use";
      case Error::slot_not_found:
        return "the requested controller slot does not exist";
      case Error::io_error:
        return "Apollo HID device I/O failed";
      case Error::timeout:
        return "the Apollo HID operation timed out";
      case Error::cancelled:
        return "the Apollo HID operation was cancelled";
      case Error::unknown:
        return "unknown Apollo HID error";
      case Error::not_supported:
        return "the installed Apollo HID driver does not support this operation";
      case Error::busy:
        return "the Apollo HID slot already has a pending output wait";
      case Error::device_not_ready:
        return "the virtual controller device did not start; check the Apollo XUSB companion";
      case Error::elevation_required:
        return "creating an XUSB controller requires an elevated process or the Apollo SYSTEM service";
    }
    return "unknown Apollo HID error";
  }

}  // namespace apollo::hid
