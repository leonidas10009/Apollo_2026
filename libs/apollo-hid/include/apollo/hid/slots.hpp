/**
 * @file include/apollo/hid/slots.hpp
 * @brief Controller slot helpers shared by the driver, client and tests.
 */
#pragma once

#include "protocol.hpp"

#include <optional>
#include <span>

namespace apollo::hid {

  /**
   * @brief Check whether a value requests automatic slot allocation.
   *
   * @param slot Slot value.
   * @return True for AUTO_SLOT.
   */
  constexpr bool is_auto_slot(std::uint32_t slot) noexcept {
    return slot == AUTO_SLOT;
  }

  /**
   * @brief Check whether a slot fits in the protocol range.
   *
   * @param slot Slot value.
   * @return True when slot is lower than MAX_DEVICES.
   */
  constexpr bool is_valid_slot(std::uint32_t slot) noexcept {
    return slot < MAX_DEVICES;
  }

  /**
   * @brief Allocate a controller slot inside one client namespace.
   *
   * Slots are scoped to the control handle that creates the controller, so two
   * clients may both own slot 0. The driver still enforces the global
   * MAX_DEVICES limit separately.
   *
   * @param used_slots Slots already owned by the calling client.
   * @param requested Requested slot, or AUTO_SLOT.
   * @return Assigned slot, or std::nullopt when the requested slot is invalid,
   *         already used, or every slot is in use.
   */
  std::optional<std::uint32_t> allocate_slot(std::span<const std::uint32_t> used_slots,
                                             std::uint32_t requested);

}  // namespace apollo::hid
