/**
 * @file include/apollo/hid/device_identity.hpp
 * @brief Windows HID identity enumeration and physical/virtual conflict checks.
 *
 * The driver cannot see physical controllers. The client can: it enumerates
 * HID top-level collections through SetupAPI and the HID API, classifies Apollo
 * virtual controllers from their reserved namespace, and reports identity
 * collisions before a virtual pad is created.
 *
 * This is a diagnostic and policy helper, not an enforcement boundary. The
 * driver still rejects duplicate identities on its own.
 *
 * The implementation is built with the MSVC SDK surface (DEVPKEY_* and
 * SetupDiGetDevicePropertyW). MinGW builds keep the core client and omit this
 * optional diagnostic; check the CMake target before calling it from a MinGW
 * consumer.
 */
#pragma once

#ifdef _WIN32

  #ifndef NOMINMAX
    #define NOMINMAX
  #endif
  #ifndef WIN32_LEAN_AND_MEAN
    #define WIN32_LEAN_AND_MEAN
  #endif

  #include <windows.h>

  #include <apollo/hid/identity.hpp>

  #include <cstdint>
  #include <string>
  #include <string_view>
  #include <vector>

namespace apollo::hid {

  /**
   * @brief One HID top-level collection visible to the client.
   */
  struct HidDeviceIdentity {
    std::wstring device_path;  ///< HID interface path.
    std::wstring instance_id;  ///< PnP device instance ID.
    std::wstring parent_instance_id;  ///< Parent devnode, usually the VHF source.
    std::wstring product;  ///< HID product string, when available.
    std::wstring manufacturer;  ///< HID manufacturer string, when available.
    std::wstring serial;  ///< HID serial string, when available.
    std::wstring friendly_name;  ///< PnP friendly name, when available.
    std::uint16_t vendor_id {};  ///< HID vendor ID.
    std::uint16_t product_id {};  ///< HID product ID.
    std::uint16_t version {};  ///< HID version/revision.
    std::uint16_t usage_page {};  ///< Top-level usage page.
    std::uint16_t usage {};  ///< Top-level usage.
    GUID container_id {};  ///< Device container, when available.
    GUID bus_type {};  ///< Bus type GUID, when available.
    bool has_container_id {false};  ///< True when container_id is valid.
    bool has_bus_type {false};  ///< True when bus_type is valid.
    bool present {true};  ///< False for a non-present (phantom) devnode.
    bool gamepad {false};  ///< Generic desktop gamepad/joystick/multi-axis.
    bool apollo_virtual {false};  ///< Apollo namespace or Apollo VHF parent.
    SerialKind serial_kind {SerialKind::unknown};  ///< Serial classification.
  };

  /**
   * @brief Why two devices are considered ambiguous.
   */
  enum class IdentityConflictKind {
    duplicate_virtual_serial = 0,  ///< Two Apollo pads share a serial.
    physical_serial_reused,  ///< A virtual pad copied a physical serial.
    same_vid_pid_without_serial,  ///< Physical and virtual pad cannot be told apart.
    ambiguous_virtual_identity,  ///< Two Apollo pads share VID/PID and have no HID serial.
    duplicate_instance,  ///< Two entries report the same PnP instance.
  };

  /**
   * @brief One identity conflict between two HID devices.
   */
  struct IdentityConflict {
    IdentityConflictKind kind {IdentityConflictKind::duplicate_instance};  ///< Kind.
    HidDeviceIdentity first;  ///< First device.
    HidDeviceIdentity second;  ///< Second device.
    std::wstring reason;  ///< Human-readable explanation.
  };

  /**
   * @brief Enumerate HID top-level collections.
   *
   * @param present_only When false, include non-present (phantom) devnodes.
   * @param gamepads_only When true, keep only generic-desktop gamepad/joystick
   *        collections (usage page 1, usage 4, 5 or 8).
   * @return Enumerated collections.
   */
  std::vector<HidDeviceIdentity> enumerate_hid_devices(bool present_only = true,
                                                       bool gamepads_only = true);

  /**
   * @brief Check whether an instance ID belongs to an Apollo HID devnode.
   *
   * Apollo VHF parents and XUSB companions carry a reserved namespace. HID
   * children are classified from their parent chain.
   *
   * @param instance_id PnP instance ID.
   * @return True for Apollo-owned devnodes.
   */
  bool is_apollo_instance_id(std::wstring_view instance_id) noexcept;

  /**
   * @brief Find identity conflicts in an enumerated device list.
   *
   * @param devices Enumerated devices.
   * @return Conflicts, ordered by enumeration order.
   */
  std::vector<IdentityConflict> find_identity_conflicts(
    const std::vector<HidDeviceIdentity> &devices);

  /**
   * @brief Find a present device with an exact serial.
   *
   * @param devices Enumerated devices.
   * @param serial Serial string to match.
   * @return Matching device, or nullptr.
   */
  const HidDeviceIdentity *find_present_device_by_serial(
    const std::vector<HidDeviceIdentity> &devices,
    std::wstring_view serial) noexcept;

  /**
   * @brief Human-readable name for a conflict kind.
   *
   * @param kind Conflict kind.
   * @return Static English text.
   */
  std::wstring_view identity_conflict_name(IdentityConflictKind kind) noexcept;

}  // namespace apollo::hid

#endif  // _WIN32
