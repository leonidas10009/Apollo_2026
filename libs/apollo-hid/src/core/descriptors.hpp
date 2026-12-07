/**
 * @file src/core/descriptors.hpp
 * @brief HID report descriptors implemented by Apollo HID.
 */
#pragma once

#include <cstdint>
#include <span>

namespace apollo::hid::detail {

  /**
   * @brief Generic gamepad HID descriptor.
   *
   * @return Report descriptor bytes.
   */
  std::span<const std::uint8_t> generic_gamepad_descriptor();

  /**
   * @brief DualShock 4 USB HID descriptor.
   *
   * @return Report descriptor bytes.
   */
  std::span<const std::uint8_t> dualshock4_descriptor();

  /**
   * @brief DualSense/DualSense Edge compatibility HID descriptor.
   *
   * @return Report descriptor bytes.
   */
  std::span<const std::uint8_t> dualsense_descriptor();

  /**
   * @brief Xbox One/Series/Elite HID descriptor.
   *
   * @return Report descriptor bytes.
   */
  std::span<const std::uint8_t> xbox_hid_descriptor();

  /**
   * @brief Switch Pro compatibility HID descriptor.
   *
   * @return Report descriptor bytes.
   */
  std::span<const std::uint8_t> switch_pro_descriptor();

  /**
   * @brief Steam Controller/Deck compatibility HID descriptor.
   *
   * @return Report descriptor bytes.
   */
  std::span<const std::uint8_t> steam_descriptor();

}  // namespace apollo::hid::detail
