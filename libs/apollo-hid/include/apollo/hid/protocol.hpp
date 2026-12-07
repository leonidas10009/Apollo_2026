/**
 * @file include/apollo/hid/protocol.hpp
 * @brief Shared IOCTL protocol between the Apollo HID driver and client.
 *
 * This header is intentionally free of Apollo headers. It must compile both in
 * user mode and in the UMDF2 driver. All structures are fixed-size so that a
 * client and driver built from different revisions can reject incompatible
 * requests cleanly.
 */
#pragma once

#include <cstdint>

namespace apollo::hid {

  /**
   * @brief Current protocol version.
   *
   * Bump when an IOCTL, structure layout or profile ID changes.
   *
   * Version 2 adds per-client slot namespaces and automatic slot allocation
   * without changing any structure layout.
   *
   * Version 3 is additive: it introduces `IOCTL_WAIT_OUTPUT`, a pending
   * (inverted-call) read that wakes when a feedback report arrives or the
   * request is cancelled. Version 2 clients remain compatible with version 3
   * drivers because `IOCTL_READ_OUTPUT` keeps its polling semantics. Version 3
   * clients detect a version 2 driver and fall back to polling.
   */
  inline constexpr std::uint32_t PROTOCOL_VERSION = 3;

  /// Oldest protocol version a current client can still use.
  inline constexpr std::uint32_t MIN_PROTOCOL_VERSION = 2;

  /// Maximum number of simultaneous virtual controllers across all clients.
  inline constexpr std::uint32_t MAX_DEVICES = 8;

  /**
   * @brief Value for CreateRequest::slot that asks the driver to allocate the
   *        lowest free slot for the calling client.
   */
  inline constexpr std::uint32_t AUTO_SLOT = 0xFFFFFFFFU;

  /// Maximum HID report size accepted by the driver.
  inline constexpr std::uint32_t MAX_REPORT_SIZE = 512;

  /**
   * @brief Per-controller output reports kept by the driver.
   *
   * Feedback is stateful (rumble, lightbar, player LEDs, adaptive triggers).
   * A bounded queue preserves short effect sequences while still coalescing
   * under overload: when full, the oldest report is dropped and the newest is
   * kept. `IOCTL_WAIT_OUTPUT` consumes one report per call.
   */
  inline constexpr std::uint32_t OUTPUT_QUEUE_DEPTH = 16;

  /// Device interface GUID string used by the client to open the driver.
  inline constexpr char DEVICE_INTERFACE_GUID[] = "{7CF83FBE-1563-4D4E-825E-87135C6803D2}";

  /**
   * @brief Virtual controller profile identifiers.
   *
   * These values are part of the ABI. Never reorder or reuse a value.
   */
  enum class Profile : std::uint32_t {
    generic = 0,
    xbox_360 = 1,
    xbox_one = 2,
    xbox_series = 3,
    xbox_elite = 4,
    dualshock4 = 5,
    dualsense = 6,
    dualsense_edge = 7,
    switch_pro = 8,
    steam_controller = 9,
    steam_deck = 10,
  };

  /**
   * @brief Capabilities a profile can expose.
   */
  enum class Capability : std::uint32_t {
    rumble = 1U << 0,
    trigger_rumble = 1U << 1,
    rgb_led = 1U << 2,
    player_leds = 1U << 3,
    battery = 1U << 4,
    imu = 1U << 5,
    touchpad = 1U << 6,
    paddles = 1U << 7,
    adaptive_triggers = 1U << 8,
  };

  /**
   * @brief Stable client-visible error codes.
   */
  enum class Status : std::uint32_t {
    ok = 0,
    invalid_parameter = 1,
    unsupported_profile = 2,
    slot_in_use = 3,
    slot_not_found = 4,
    device_limit = 5,
    driver_not_ready = 6,
    io_failed = 7,
    cancelled = 8,
  };

  /**
   * @brief Driver and protocol version information.
   */
  struct Version {
    std::uint32_t size;  ///< sizeof(Version)
    std::uint32_t protocol_version;  ///< PROTOCOL_VERSION
    std::uint32_t driver_version;  ///< Packed major/minor/patch
    std::uint32_t max_devices;  ///< Maximum simultaneous devices
    std::uint32_t max_report_size;  ///< Maximum report buffer size
  };

  /**
   * @brief Check whether a version response is compatible with this build.
   *
   * The accepted range is `[MIN_PROTOCOL_VERSION, PROTOCOL_VERSION]`. The upper
   * bound rejects a future driver whose ABI may have changed, while the lower
   * bound keeps a current client usable with a version 2 driver.
   *
   * @param version Version returned by the driver.
   * @return True when the structure and protocol version are supported.
   */
  constexpr bool is_compatible_version(const Version &version) noexcept {
    return version.size == sizeof(Version) &&
           version.protocol_version >= MIN_PROTOCOL_VERSION &&
           version.protocol_version <= PROTOCOL_VERSION;
  }

  /**
   * @brief Check whether the driver implements the pending output read.
   *
   * @param version Version returned by the driver.
   * @return True when `IOCTL_WAIT_OUTPUT` is available.
   */
  constexpr bool supports_output_wait(const Version &version) noexcept {
    return is_compatible_version(version) && version.protocol_version >= 3;
  }

  /**
   * @brief Request a new virtual controller.
   *
   * Slots are scoped to the control handle that sends the request. Two clients
   * may own the same slot number; each client only sees its own controllers.
   * Use AUTO_SLOT to let the driver pick the lowest free slot.
   */
  struct CreateRequest {
    std::uint32_t size;  ///< sizeof(CreateRequest)
    std::uint32_t profile;  ///< Profile value
    std::uint32_t slot;  ///< Slot for this client, or AUTO_SLOT
    std::uint32_t flags;  ///< Reserved, must be 0
    std::uint8_t serial[16];  ///< Optional stable serial, zero-padded
  };

  /**
   * @brief Result of a create request.
   */
  struct CreateResponse {
    std::uint32_t size;  ///< sizeof(CreateResponse)
    std::uint32_t slot;  ///< Slot assigned by the driver
    std::uint32_t profile;  ///< Profile assigned by the driver
    std::uint32_t status;  ///< Status value
    std::uint8_t instance_id[16];  ///< Stable instance identifier (serial or generated)
  };

  /**
   * @brief Identify one controller slot.
   */
  struct SlotRequest {
    std::uint32_t size;  ///< sizeof(SlotRequest)
    std::uint32_t slot;  ///< Controller slot
  };

  /**
   * @brief Destroy one virtual controller.
   */
  struct DestroyRequest {
    std::uint32_t size;  ///< sizeof(DestroyRequest)
    std::uint32_t slot;  ///< Slot to destroy
  };

  /**
   * @brief Complete HID input report for one controller.
   *
   * The client encodes the profile-specific report. The driver forwards it to
   * VHF without reinterpreting the bytes.
   */
  struct InputRequest {
    std::uint32_t size;  ///< sizeof(InputRequest)
    std::uint32_t slot;  ///< Target slot
    std::uint32_t report_id;  ///< HID report ID, 0 when unnumbered
    std::uint32_t report_size;  ///< Valid bytes in report
    std::uint8_t report[MAX_REPORT_SIZE];  ///< HID input report bytes
  };

  /**
   * @brief Output report emitted by the virtual device.
   *
   * The client decodes rumble, LEDs and trigger effects from these bytes.
   */
  struct OutputEvent {
    std::uint32_t size;  ///< sizeof(OutputEvent)
    std::uint32_t slot;  ///< Source slot
    std::uint32_t report_id;  ///< HID report ID, 0 when unnumbered
    std::uint32_t report_size;  ///< Valid bytes in report
    std::uint8_t report[MAX_REPORT_SIZE];  ///< HID output report bytes
  };

  /**
   * @brief Wait for the next output report of one controller.
   *
   * The call stays pending in the driver until either feedback arrives or the
   * request is cancelled (client timeout, slot destroy or handle close). There
   * is at most one pending wait per `(client, slot)`; a second request returns
   * `STATUS_DEVICE_BUSY`.
   *
   * The timeout is a client-side concern: the client arms an overlapped wait
   * and calls `CancelIoEx` when it expires. Keeping the timeout out of the
   * driver avoids a timer per controller and makes cancellation deterministic.
   */
  struct OutputWaitRequest {
    std::uint32_t size;  ///< sizeof(OutputWaitRequest)
    std::uint32_t slot;  ///< Controller slot owned by the caller
    std::uint32_t flags;  ///< Reserved, must be 0
  };

  /**
   * @brief Description of a created virtual controller.
   */
  struct DeviceInfo {
    std::uint32_t size;  ///< sizeof(DeviceInfo)
    std::uint32_t slot;  ///< Slot
    std::uint32_t profile;  ///< Profile value
    std::uint32_t capabilities;  ///< Capability bitmask
    std::uint32_t vendor_id;  ///< HID vendor ID
    std::uint32_t product_id;  ///< HID product ID
    std::uint32_t version;  ///< HID device version
    std::uint8_t serial[16];  ///< Stable controller identity returned to the client
  };

  /**
   * @brief Build a Windows IOCTL code without including <winioctl.h>.
   *
   * The formula is the documented CTL_CODE macro. Keeping it here makes the
   * protocol header portable to the user-mode tests and to non-Windows hosts.
   *
   * @param device_type FILE_DEVICE_* value.
   * @param function Vendor function number.
   * @param method Transfer method.
   * @param access Required access.
   * @return Encoded IOCTL code.
   */
  inline constexpr std::uint32_t make_ioctl(std::uint32_t device_type,
                                            std::uint32_t function,
                                            std::uint32_t method,
                                            std::uint32_t access) {
    return (device_type << 16) | (access << 14) | (function << 2) | method;
  }

  /// FILE_DEVICE_UNKNOWN from the Windows SDK.
  inline constexpr std::uint32_t FILE_DEVICE_UNKNOWN_VALUE = 0x00000022;
  /// METHOD_BUFFERED from the Windows SDK.
  inline constexpr std::uint32_t METHOD_BUFFERED_VALUE = 0;
  /// FILE_READ_DATA from the Windows SDK.
  inline constexpr std::uint32_t FILE_READ_DATA_VALUE = 0x0001;
  /// FILE_WRITE_DATA from the Windows SDK.
  inline constexpr std::uint32_t FILE_WRITE_DATA_VALUE = 0x0002;

  /// Retrieve protocol and driver version information.
  inline constexpr std::uint32_t IOCTL_GET_VERSION =
    make_ioctl(FILE_DEVICE_UNKNOWN_VALUE, 0x800, METHOD_BUFFERED_VALUE, FILE_READ_DATA_VALUE);

  /// Create a virtual controller.
  inline constexpr std::uint32_t IOCTL_CREATE_DEVICE =
    make_ioctl(FILE_DEVICE_UNKNOWN_VALUE, 0x801, METHOD_BUFFERED_VALUE, FILE_WRITE_DATA_VALUE);

  /// Destroy a virtual controller.
  inline constexpr std::uint32_t IOCTL_DESTROY_DEVICE =
    make_ioctl(FILE_DEVICE_UNKNOWN_VALUE, 0x802, METHOD_BUFFERED_VALUE, FILE_WRITE_DATA_VALUE);

  /// Submit one HID input report.
  inline constexpr std::uint32_t IOCTL_SUBMIT_INPUT =
    make_ioctl(FILE_DEVICE_UNKNOWN_VALUE, 0x803, METHOD_BUFFERED_VALUE, FILE_WRITE_DATA_VALUE);

  /// Wait for one HID output report.
  inline constexpr std::uint32_t IOCTL_READ_OUTPUT =
    make_ioctl(FILE_DEVICE_UNKNOWN_VALUE, 0x804, METHOD_BUFFERED_VALUE, FILE_READ_DATA_VALUE);

  /// Retrieve information about one slot.
  inline constexpr std::uint32_t IOCTL_GET_DEVICE_INFO =
    make_ioctl(FILE_DEVICE_UNKNOWN_VALUE, 0x805, METHOD_BUFFERED_VALUE, FILE_READ_DATA_VALUE);

  /// Wait for the next output report (pending/inverted call, protocol 3).
  inline constexpr std::uint32_t IOCTL_WAIT_OUTPUT =
    make_ioctl(FILE_DEVICE_UNKNOWN_VALUE, 0x806, METHOD_BUFFERED_VALUE, FILE_READ_DATA_VALUE);

  /**
   * @brief Convert a capability bitmask value to a typed enum.
   *
   * @param value Raw bitmask.
   * @return Capability bitmask.
   */
  inline constexpr Capability capabilities_from_bits(std::uint32_t value) {
    return static_cast<Capability>(value);
  }

  /**
   * @brief Convert a capability enum to a raw bitmask.
   *
   * @param value Capability bitmask.
   * @return Raw bitmask.
   */
  inline constexpr std::uint32_t capabilities_to_bits(Capability value) {
    return static_cast<std::uint32_t>(value);
  }

  /**
   * @brief Check whether a capability bitmask contains a capability.
   *
   * @param value Capability bitmask.
   * @param capability Capability to test.
   * @return True when present.
   */
  inline constexpr bool has_capability(Capability value, Capability capability) {
    return (capabilities_to_bits(value) & capabilities_to_bits(capability)) != 0;
  }

  /**
   * @brief Combine two capability masks.
   *
   * @param left First mask.
   * @param right Second mask.
   * @return Combined mask.
   */
  inline constexpr Capability operator|(Capability left, Capability right) {
    return capabilities_from_bits(capabilities_to_bits(left) | capabilities_to_bits(right));
  }

  /**
   * @brief Intersect two capability masks.
   *
   * @param left First mask.
   * @param right Second mask.
   * @return Intersection.
   */
  inline constexpr Capability operator&(Capability left, Capability right) {
    return capabilities_from_bits(capabilities_to_bits(left) & capabilities_to_bits(right));
  }

}  // namespace apollo::hid

static_assert(sizeof(apollo::hid::Version) == 20);
static_assert(sizeof(apollo::hid::CreateRequest) == 32);
static_assert(sizeof(apollo::hid::CreateResponse) == 32);
static_assert(sizeof(apollo::hid::SlotRequest) == 8);
static_assert(sizeof(apollo::hid::DestroyRequest) == 8);
static_assert(sizeof(apollo::hid::InputRequest) == 16 + apollo::hid::MAX_REPORT_SIZE);
static_assert(sizeof(apollo::hid::OutputEvent) == 16 + apollo::hid::MAX_REPORT_SIZE);
static_assert(sizeof(apollo::hid::OutputWaitRequest) == 12);
static_assert(sizeof(apollo::hid::DeviceInfo) == 44);
