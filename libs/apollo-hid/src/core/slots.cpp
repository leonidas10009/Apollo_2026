/**
 * @file src/core/slots.cpp
 * @brief Controller slot allocation policy.
 */
#include <apollo/hid/slots.hpp>

#include <algorithm>

namespace apollo::hid {

  std::optional<std::uint32_t> allocate_slot(std::span<const std::uint32_t> used_slots,
                                             std::uint32_t requested) {
    const auto in_use = [used_slots](std::uint32_t slot) {
      return std::find(used_slots.begin(), used_slots.end(), slot) != used_slots.end();
    };

    if (!is_auto_slot(requested)) {
      if (!is_valid_slot(requested) || in_use(requested)) {
        return std::nullopt;
      }
      return requested;
    }

    for (std::uint32_t slot = 0; slot < MAX_DEVICES; ++slot) {
      if (!in_use(slot)) {
        return slot;
      }
    }
    return std::nullopt;
  }

}  // namespace apollo::hid
