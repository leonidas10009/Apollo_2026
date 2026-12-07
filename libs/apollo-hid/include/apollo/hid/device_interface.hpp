/**
 * @file include/apollo/hid/device_interface.hpp
 * @brief Windows device interface used by the Apollo HID client.
 */
#pragma once

#ifdef _WIN32
  #include <guiddef.h>

namespace apollo::hid {

  /// Device interface exposed by the Apollo HID UMDF driver.
  inline constexpr GUID GUID_DEVINTERFACE_APOLLO_HID = {
    0x7cf83fbe,
    0x1563,
    0x4d4e,
    {0x82, 0x5e, 0x87, 0x13, 0x5c, 0x68, 0x03, 0xd2}
  };

}  // namespace apollo::hid

#endif
