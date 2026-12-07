/**
 * @file src/client/devnode_cleanup_policy.hpp
 * @brief Pure PnP instance/hardware-ID policy for Apollo cleanup.
 *
 * The SetupAPI enumeration lives in devnode_cleanup_win32.cpp. Keeping the
 * matching predicates here makes it possible to test physical-controller
 * exclusion deterministically without touching a real PnP tree.
 */
#pragma once

#include <algorithm>
#include <cstddef>
#include <cwctype>
#include <span>
#include <string_view>

namespace apollo::hid::detail {

  /**
   * @brief Case-insensitive comparison for ASCII PnP identifiers.
   */
  inline bool equal_ascii(wchar_t left, wchar_t right) noexcept {
    return std::towlower(static_cast<wint_t>(left)) ==
           std::towlower(static_cast<wint_t>(right));
  }

  /**
   * @brief Check whether an identifier starts with a prefix.
   */
  inline bool starts_with_ascii(std::wstring_view text,
                                std::wstring_view prefix) noexcept {
    if (text.size() < prefix.size()) {
      return false;
    }
    return std::equal(prefix.begin(), prefix.end(), text.begin(), equal_ascii);
  }

  /**
   * @brief Check whether an identifier contains a token.
   */
  inline bool contains_ascii(std::wstring_view text,
                             std::wstring_view token) noexcept {
    if (token.empty() || text.size() < token.size()) {
      return false;
    }
    for (std::size_t index = 0; index + token.size() <= text.size(); ++index) {
      if (std::equal(token.begin(), token.end(), text.begin() + index, equal_ascii)) {
        return true;
      }
    }
    return false;
  }

  /**
   * @brief True for the VHF parent devnode enumerator.
   */
  inline bool is_vhf_parent_instance(std::wstring_view instance_id) noexcept {
    return starts_with_ascii(instance_id, L"VHF\\HID_DEVICE_SYSTEM_VHF\\");
  }

  /**
   * @brief True for the VHF HID child devnode enumerator.
   *
   * Physical controllers are `HID\VID_...`, `USB\...` or `BTHENUM\...`; they
   * must never enter the Apollo VHF child cleanup.
   */
  inline bool is_vhf_child_instance(std::wstring_view instance_id) noexcept {
    return starts_with_ascii(instance_id, L"HID\\HID_DEVICE_SYSTEM_VHF\\");
  }

  /**
   * @brief True for a non-namespaced Apollo VHF parent.
   *
   * @param instance_id PnP instance ID.
   * @param identity_filter Optional exact `APOLLO-HID-<32 hex>` substring.
   */
  inline bool is_apollo_vhf_parent_instance(std::wstring_view instance_id,
                                            std::wstring_view identity_filter = {}) noexcept {
    return is_vhf_parent_instance(instance_id) &&
           contains_ascii(instance_id, L"APOLLO-HID-") &&
           (identity_filter.empty() || contains_ascii(instance_id, identity_filter));
  }

  /**
   * @brief True for the reserved Apollo XUSB software-device namespace.
   *
   * This is only the instance-ID half of the check. Callers must also require
   * the `ROOT\APOLLO_XUSB360` hardware ID before removing anything.
   */
  inline bool is_apollo_xusb_instance(std::wstring_view instance_id) noexcept {
    return starts_with_ascii(instance_id, L"SWD\\ROOT\\APOLLO");
  }

  /**
   * @brief Check whether any hardware ID belongs to an Apollo HID profile.
   *
   * This is the only marker available for an orphan VHF child that lost its
   * namespaced parent. Another VHF product can use the same profile IDs, so
   * callers must also require `is_vhf_child_instance()` and treat orphan
   * removal as an explicit recovery operation.
   */
  inline bool has_apollo_profile_hardware_id(
    std::span<const std::wstring_view> hardware_ids) noexcept {
    constexpr std::wstring_view tokens[] = {
      L"VID_1209&PID_0001",
      L"VID_054C&PID_09CC",
      L"VID_054C&PID_0CE6",
      L"VID_054C&PID_0DF2",
      L"VID_045E&PID_02D1",
      L"VID_045E&PID_0B12",
      L"VID_045E&PID_0B00",
      L"VID_057E&PID_2009",
      L"VID_28DE&PID_1142",
      L"VID_28DE&PID_1205",
    };
    for (const auto id : hardware_ids) {
      for (const auto token : tokens) {
        if (contains_ascii(id, token)) {
          return true;
        }
      }
    }
    return false;
  }

}  // namespace apollo::hid::detail
