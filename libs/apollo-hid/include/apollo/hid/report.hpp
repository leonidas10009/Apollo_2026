/**
 * @file include/apollo/hid/report.hpp
 * @brief Portable gamepad state and HID report encoding helpers.
 */
#pragma once

#include "protocol.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

namespace apollo::hid {

  /// HID report ID used by the generic gamepad descriptor.
  inline constexpr std::uint8_t GENERIC_REPORT_ID = 1;

  /// HID report ID used by the DualShock 4 USB descriptor.
  inline constexpr std::uint8_t DUALSHOCK4_REPORT_ID = 1;

  /// Complete DualShock 4 USB input report length, including the report ID.
  inline constexpr std::size_t DUALSHOCK4_REPORT_SIZE = 64;

  /// HID report ID used by the DualShock 4 Bluetooth input/output report.
  inline constexpr std::uint8_t DUALSHOCK4_BT_REPORT_ID = 0x11;

  /// Complete DualShock 4 Bluetooth input/output report length.
  inline constexpr std::size_t DUALSHOCK4_BT_REPORT_SIZE = 78;

  /// DualShock 4 Bluetooth output `hw_control`: HID data, CRC32 and 4 ms poll.
  inline constexpr std::uint8_t DUALSHOCK4_BT_OUTPUT_HW_CONTROL = 0xC3;

  /// HID report ID used by the DualShock 4 USB output report.
  inline constexpr std::uint8_t DUALSHOCK4_OUTPUT_REPORT_ID = 0x05;

  /// Complete DualShock 4 USB output report length.
  inline constexpr std::size_t DUALSHOCK4_OUTPUT_REPORT_SIZE = 32;

  /// HID report ID used by the DualSense USB descriptor.
  inline constexpr std::uint8_t DUALSENSE_REPORT_ID = 1;

  /// Complete DualSense USB input report length, including the report ID.
  inline constexpr std::size_t DUALSENSE_REPORT_SIZE = 64;

  /// HID report ID used by the DualSense Bluetooth input report.
  inline constexpr std::uint8_t DUALSENSE_BT_REPORT_ID = 0x31;

  /// Complete DualSense Bluetooth input report length, including the report ID.
  inline constexpr std::size_t DUALSENSE_BT_REPORT_SIZE = 78;

  /// HID report ID used by the DualSense USB output report.
  inline constexpr std::uint8_t DUALSENSE_OUTPUT_REPORT_ID = 0x02;

  /// Complete native DualSense USB output report length, including the report ID.
  inline constexpr std::size_t DUALSENSE_OUTPUT_REPORT_SIZE = 48;

  /// HID report ID used by the DualSense Bluetooth output report.
  inline constexpr std::uint8_t DUALSENSE_BT_OUTPUT_REPORT_ID = 0x31;

  /// Complete DualSense Bluetooth output report length, including the report ID.
  inline constexpr std::size_t DUALSENSE_BT_OUTPUT_REPORT_SIZE = 78;

  /// Size of one adaptive-trigger effect block: one mode byte and ten parameters.
  inline constexpr std::size_t DUALSENSE_TRIGGER_EFFECT_SIZE = 11;

  /// CRC32 seed used by PlayStation Bluetooth input reports.
  inline constexpr std::uint8_t PLAYSTATION_INPUT_CRC_SEED = 0xA1;

  /// CRC32 seed used by PlayStation Bluetooth output reports.
  inline constexpr std::uint8_t PLAYSTATION_OUTPUT_CRC_SEED = 0xA2;

  /// HID report ID used by the Xbox HID descriptor.
  inline constexpr std::uint8_t XBOX_HID_REPORT_ID = 1;

  /// Complete Xbox HID input report length, including the report ID.
  inline constexpr std::size_t XBOX_HID_REPORT_SIZE = 17;

  /// HID report ID used by the Xbox HID output report.
  inline constexpr std::uint8_t XBOX_HID_OUTPUT_REPORT_ID = 0x03;

  /// Complete Xbox HID output report length, including the report ID.
  inline constexpr std::size_t XBOX_HID_OUTPUT_REPORT_SIZE = 5;

  /// HID report ID used by the native Switch Pro full input report.
  inline constexpr std::uint8_t SWITCH_PRO_REPORT_ID = 0x30;

  /// Complete Switch Pro full input report length, including the report ID.
  inline constexpr std::size_t SWITCH_PRO_REPORT_SIZE = 64;

  /// Switch Pro subcommand-reply input report ID.
  inline constexpr std::uint8_t SWITCH_PRO_SUBCOMMAND_REPORT_ID = 0x21;

  /// Complete Switch Pro subcommand-reply report length (USB transport).
  inline constexpr std::size_t SWITCH_PRO_SUBCOMMAND_REPORT_SIZE = 64;

  /// Switch Pro proprietary command ACK input report ID.
  inline constexpr std::uint8_t SWITCH_PRO_COMMAND_ACK_REPORT_ID = 0x81;

  /// Complete Switch Pro command ACK report length (USB transport).
  inline constexpr std::size_t SWITCH_PRO_COMMAND_ACK_REPORT_SIZE = 64;

  /// Switch Pro rumble+subcommand output report ID.
  inline constexpr std::uint8_t SWITCH_PRO_OUTPUT_REPORT_ID = 0x01;

  /// Switch Pro rumble-only output report ID.
  inline constexpr std::uint8_t SWITCH_PRO_RUMBLE_REPORT_ID = 0x10;

  /// Switch Pro proprietary output report ID (USB handshake/status).
  inline constexpr std::uint8_t SWITCH_PRO_PROPRIETARY_REPORT_ID = 0x80;

  /// Complete Switch Pro output report length (USB transport).
  inline constexpr std::size_t SWITCH_PRO_OUTPUT_REPORT_SIZE = 64;

  /// HID report ID used by the Steam Controller/Deck descriptor.
  inline constexpr std::uint8_t STEAM_REPORT_ID = 1;

  /// Complete Steam Controller/Deck input report length, including the report ID.
  inline constexpr std::size_t STEAM_REPORT_SIZE = 64;

  /**
   * @brief Common buttons used by the profile encoders.
   *
   * The bit positions are an internal API; profile encoders translate them to
   * their own HID button numbers.
   */
  enum class Button : std::uint32_t {
    a = 1U << 0,
    b = 1U << 1,
    x = 1U << 2,
    y = 1U << 3,
    left_shoulder = 1U << 4,
    right_shoulder = 1U << 5,
    back = 1U << 6,
    start = 1U << 7,
    guide = 1U << 8,
    left_stick = 1U << 9,
    right_stick = 1U << 10,
    dpad_up = 1U << 11,
    dpad_down = 1U << 12,
    dpad_left = 1U << 13,
    dpad_right = 1U << 14,
    misc1 = 1U << 15,
    paddle1 = 1U << 16,
    paddle2 = 1U << 17,
    paddle3 = 1U << 18,
    paddle4 = 1U << 19,
    misc2 = 1U << 20,
    touchpad_click = 1U << 21,
    mute = 1U << 22,
  };

  /**
   * @brief Adaptive trigger effect family reported by a profile.
   *
   * The raw firmware mode is not a small enumeration. Use
   * adaptive_trigger_mode_from_raw() to map a raw mode byte and
   * adaptive_trigger_mode_to_raw() for the inverse direction.
   */
  enum class AdaptiveTriggerMode : std::uint8_t {
    none = 0,
    feedback = 1,
    weapon = 2,
    vibration = 3,
    slope = 4,
    bow = 5,
    galloping = 6,
    machine = 7,
  };

  /**
   * @brief One raw DualSense adaptive-trigger effect block.
   *
   * The block is the exact 11-byte payload the controller expects: a mode byte
   * followed by ten parameter bytes. Keeping the raw block lets a consumer
   * forward a host effect to a physical DualSense without losing parameters
   * that this library does not interpret.
   */
  struct TriggerEffect {
    std::uint8_t mode {};  ///< Raw firmware mode, 0x05 is "off".
    std::array<std::uint8_t, 10> parameters {};  ///< Effect parameters.

    /**
     * @brief Check whether the effect is not the firmware "off" mode.
     *
     * @return True when a non-zero, non-off effect is present.
     */
    [[nodiscard]] bool active() const noexcept {
      return mode != 0 && mode != 0x05;
    }
  };

  /**
   * @brief Raw IMU values written to profiles that expose motion data.
   */
  struct ImuSample {
    std::int16_t gyro_x {};  ///< Raw gyroscope X.
    std::int16_t gyro_y {};  ///< Raw gyroscope Y.
    std::int16_t gyro_z {};  ///< Raw gyroscope Z.
    std::int16_t accel_x {};  ///< Raw accelerometer X.
    std::int16_t accel_y {};  ///< Raw accelerometer Y.
    std::int16_t accel_z {};  ///< Raw accelerometer Z.
  };

  /**
   * @brief One touchpad contact.
   */
  struct TouchPoint {
    bool active {};  ///< True while the finger is down.
    std::uint16_t x {};  ///< X coordinate in profile units.
    std::uint16_t y {};  ///< Y coordinate in profile units.
    std::uint8_t id {};  ///< Contact id.
  };

  /**
   * @brief Touchpad state for profiles that expose a touchpad.
   */
  struct TouchpadState {
    std::array<TouchPoint, 2> points {};  ///< Up to two contacts.
    std::uint8_t packet_counter {};  ///< Incremented by the producer.
    std::uint8_t timestamp {};  ///< Optional profile timestamp.
  };

  /**
   * @brief Portable feedback decoded from an output report.
   */
  struct Feedback {
    std::uint8_t low_frequency_rumble {};  ///< Large/left motor, 0..255.
    std::uint8_t high_frequency_rumble {};  ///< Small/right motor, 0..255.
    std::uint8_t left_trigger_rumble {};  ///< Left trigger motor, 0..255.
    std::uint8_t right_trigger_rumble {};  ///< Right trigger motor, 0..255.
    std::uint8_t red {};  ///< Lightbar red, 0..255.
    std::uint8_t green {};  ///< Lightbar green, 0..255.
    std::uint8_t blue {};  ///< Lightbar blue, 0..255.
    bool lightbar {};  ///< True when the output report carries lightbar data.
    std::uint8_t player_leds {};  ///< Player LED bitmask; 0 when not present.
    AdaptiveTriggerMode trigger_mode {};  ///< Adaptive trigger effect family.
    std::uint8_t trigger_strength {};  ///< Effect strength or start position, 0..255.

    /// True when the report carried a rumble update. A report with both motor
    /// values at zero is a valid stop request and must be forwarded as such.
    bool rumble {};
    /// Bitmask of adaptive-trigger blocks carried by the report.
    ///
    /// 0x04 is the right trigger block and 0x08 is the left trigger block,
    /// matching valid_flag0 of the native DualSense output report. Keeping the
    /// mask lets a consumer forward an explicit "off" effect (mode 0x05) and
    /// avoids leaving a previous resistance active on the physical controller.
    std::uint8_t trigger_valid_flags {};
    /// True when player_leds contains a valid player-indicator pattern.
    bool player_leds_valid {};
    /// True when the player-indicator pattern requested an instant change.
    bool player_leds_instant {};
    /// True when mic_led contains a valid mute-button LED state.
    bool mic_led_valid {};
    bool mic_led {};  ///< Mute-button LED state (false off, true on).
    /// True when led_brightness contains a valid brightness value.
    bool led_brightness_valid {};
    std::uint8_t led_brightness {};  ///< Lightbar brightness, 0..255.
    /// True when lightbar_setup contains a valid on/off request.
    bool lightbar_setup_valid {};
    std::uint8_t lightbar_setup {};  ///< 0x01 light on, 0x02 light off.
    TriggerEffect right_trigger_effect {};  ///< Raw right trigger block.
    TriggerEffect left_trigger_effect {};  ///< Raw left trigger block.
  };

  /**
   * @brief Portable gamepad state submitted by the host.
   *
   * Axes use the signed 16-bit range used by ApolloInput Nova. Triggers use the
   * unsigned 0-255 range. Hat uses 0-7 clockwise from north, or 8 for neutral.
   */
  struct GamepadState {
    std::uint32_t buttons {};  ///< Button bitmask.
    std::int16_t left_x {};  ///< Left stick X, -32768..32767.
    std::int16_t left_y {};  ///< Left stick Y, -32768..32767.
    std::int16_t right_x {};  ///< Right stick X, -32768..32767.
    std::int16_t right_y {};  ///< Right stick Y, -32768..32767.
    std::uint8_t left_trigger {};  ///< Left trigger, 0..255.
    std::uint8_t right_trigger {};  ///< Right trigger, 0..255.
    std::uint8_t hat { 8 };  ///< Hat switch, 0..7 or 8 for neutral.
    std::uint16_t timestamp {};  ///< DS4 report timestamp / DS5 fallback.
    std::uint8_t battery_level { 10 };  ///< 0..10 battery level.
    bool battery_cable {};  ///< True when the controller reports a cable.
    ImuSample imu {};  ///< Optional motion sample.
    TouchpadState touchpad {};  ///< Optional touchpad state.

    /// Raw DualSense charging nibble (0x0 discharging, 0x1 charging,
    /// 0x2 full). 0xFF derives it from battery_cable and battery_level.
    std::uint8_t battery_status { 0xFF };
    std::uint8_t sequence_number {};  ///< DualSense input sequence byte.
    std::uint32_t sensor_timestamp {};  ///< DualSense 32-bit IMU timestamp.
    std::uint8_t temperature { 25 };  ///< DualSense temperature byte.
    bool headphones_connected {};  ///< DualSense headphone detect status.
    bool microphone_connected {};  ///< DualSense microphone detect status.
    bool microphone_muted {};  ///< DualSense microphone mute status.
  };

  /**
   * @brief Portable request used to build a DualShock 4 output report.
   *
   * Only fields with their valid flag set are written; the firmware keeps the
   * previous state for the rest.
   */
  struct DualShock4OutputState {
    bool rumble {};  ///< Set the motor valid flag.
    std::uint8_t low_frequency_rumble {};  ///< Left/large motor, 0..255.
    std::uint8_t high_frequency_rumble {};  ///< Right/small motor, 0..255.
    bool lightbar {};  ///< Set the lightbar valid flag.
    std::uint8_t red {};  ///< Lightbar red, 0..255.
    std::uint8_t green {};  ///< Lightbar green, 0..255.
    std::uint8_t blue {};  ///< Lightbar blue, 0..255.
    bool blink {};  ///< Set the blink valid flag.
    std::uint8_t blink_on { 255 };  ///< Blink on time.
    std::uint8_t blink_off {};  ///< Blink off time.
  };

  /**
   * @brief Encoded HID input report.
   */
  struct EncodedReport {
    std::uint8_t report_id {};  ///< HID report ID.
    std::array<std::uint8_t, MAX_REPORT_SIZE> data {};  ///< Report bytes, including the ID.
    std::size_t size {};  ///< Valid bytes in data.
  };

  /**
   * @brief Portable request used to build a native DualSense output report.
   *
   * The encoder only sets a field when its corresponding valid flag is true.
   * That mirrors the firmware contract: a rumble-only or lightbar-only report
   * must not overwrite unrelated controller state with zeroes.
   */
  struct DualSenseOutputState {
    bool rumble {};  ///< Set the compatible-vibration valid flag.
    std::uint8_t low_frequency_rumble {};  ///< Left/large motor, 0..255.
    std::uint8_t high_frequency_rumble {};  ///< Right/small motor, 0..255.
    bool lightbar {};  ///< Set the lightbar valid flag.
    std::uint8_t red {};  ///< Lightbar red, 0..255.
    std::uint8_t green {};  ///< Lightbar green, 0..255.
    std::uint8_t blue {};  ///< Lightbar blue, 0..255.
    bool release_leds {};  ///< Take the LEDs from the Bluetooth firmware (BT only).
    bool player_leds {};  ///< Set the player-indicator valid flag.
    std::uint8_t player_leds_pattern {};  ///< Player LED bits 0..4.
    bool player_leds_instant {};  ///< Request an instant player-LED change.
    bool mic_led {};  ///< Set the mute-button LED valid flag.
    bool mic_led_on {};  ///< Mute-button LED state.
    bool led_brightness {};  ///< Set the LED-brightness valid flag.
    std::uint8_t led_brightness_value { 0xFF };  ///< 0..255.
    bool lightbar_setup {};  ///< Set the lightbar on/off valid flag.
    std::uint8_t lightbar_setup_value {};  ///< 0x01 on, 0x02 off.
    bool right_trigger {};  ///< Set the right trigger-motor valid flag.
    TriggerEffect right_trigger_effect {};  ///< Right trigger block.
    bool left_trigger {};  ///< Set the left trigger-motor valid flag.
    TriggerEffect left_trigger_effect {};  ///< Left trigger block.
    std::uint8_t sequence {};  ///< Bluetooth output sequence number.
  };

  /**
   * @brief Portable request used to build an Xbox HID output report.
   *
   * The compatibility descriptor exposes one 4-byte vendor output report
   * (ID 0x03). Unlike the PlayStation reports there are no valid flags: every
   * call carries the complete motor state, so zero means "stop".
   */
  struct XboxOutputState {
    std::uint8_t low_frequency_rumble {};  ///< Left/large motor, 0..255.
    std::uint8_t high_frequency_rumble {};  ///< Right/small motor, 0..255.
    std::uint8_t left_trigger_rumble {};  ///< Left trigger motor, 0..255.
    std::uint8_t right_trigger_rumble {};  ///< Right trigger motor, 0..255.
  };

  /**
   * @brief Encode a state for the generic gamepad profile.
   *
   * The generic descriptor exposes eight buttons, a hat switch, X/Y and two
   * trigger axes. The report layout is:
   *
   *   [report ID][buttons][hat + padding][X][Y][Z][Rz]
   *
   * @param state Portable gamepad state.
   * @return Encoded report with REPORT_ID_GENERIC.
   */
  EncodedReport encode_generic_gamepad(const GamepadState &state);

  /**
   * @brief Encode a state for the DualShock 4 USB profile.
   *
   * The report follows the public USB report 0x01 layout:
   *
   *   [ID][LX][LY][RX][RY][dpad/face][shoulders][PS/touchpad][LT][RT][...]
   *
   * Timestamp, temperature, gyro, accelerometer, battery and touchpad are
   * written at their native offsets. Touch reports start at byte 34, matching
   * `struct dualshock4_input_report_usb` from the Linux `hid-playstation` driver.
   *
   * @param state Portable gamepad state.
   * @return Encoded report with DUALSHOCK4_REPORT_ID and 64 bytes.
   */
  EncodedReport encode_dualshock4(const GamepadState &state);

  /**
   * @brief Encode a state as a DualShock 4 Bluetooth input report (0x11).
   *
   * The 78-byte report has a two-byte header, the 32-byte common section, one
   * 9-byte touch record at byte 36 and a CRC32 at the end (seed 0xA1).
   *
   * @param state Portable gamepad state.
   * @return Encoded report with DUALSHOCK4_BT_REPORT_ID and 78 bytes.
   */
  EncodedReport encode_dualshock4_bluetooth(const GamepadState &state);

  /**
   * @brief Build a DualShock 4 output report.
   *
   * USB is 32 bytes (report ID 0x05); Bluetooth is 78 bytes (0x11) with a
   * two-byte header, the 10-byte common section and a CRC32 (seed 0xA2).
   *
   * @param state Fields to write and their valid flags.
   * @param bluetooth True for a Bluetooth 0x11 report, false for USB 0x05.
   * @return Encoded output report.
   */
  EncodedReport encode_dualshock4_output(const DualShock4OutputState &state,
                                         bool bluetooth = false);

  /**
   * @brief Build a feature report for a DualShock 4 or DualSense profile.
   *
   * Supported reports:
   *
   * | Profile | ID | Size including ID | Content |
   * |---|---|---:|---|
   * | dualshock4 | 0x02 | 37 | calibration |
   * | dualshock4 | 0x12 | 16 | pairing/MAC |
   * | dualshock4 | 0xA3 | 49 | firmware |
   * | dualsense/edge | 0x05 | 41 | calibration |
   * | dualsense/edge | 0x09 | 20 | pairing/MAC |
   * | dualsense/edge | 0x20 | 64 | firmware |
   * | dualsense/edge | 0x22 | 64 | Bluetooth patch information (empty) |
   *
   * The report includes the report ID at byte 0, matching the Windows HID
   * feature-report buffer convention. Unsupported IDs/profiles return
   * std::nullopt.
   *
   * @param profile Controller profile.
   * @param report_id Feature report ID.
   * @param mac Optional 6-byte MAC; a stable locally administered default is
   *            used when empty.
   * @return Encoded feature report, or std::nullopt.
   */
  std::optional<EncodedReport> encode_feature_report(Profile profile,
                                                     std::uint8_t report_id,
                                                     std::span<const std::uint8_t> mac = {});

  /**
   * @brief Check whether a profile accepts one writable feature report.
   *
   * The current implementation accepts DualSense/Edge `0x08`
   * (Set Bluetooth Control) with a 47-byte payload (48 bytes including the
   * report ID). The payload configures the physical Bluetooth link and has no
   * effect on a virtual USB device, so the driver stores it for diagnostics
   * instead of silently dropping it.
   *
   * @param profile Controller profile.
   * @param report_id Feature report ID.
   * @param payload_size Payload bytes excluding the report ID.
   * @return True when the report is known and the size is valid.
   */
  bool supports_feature_set(Profile profile,
                            std::uint8_t report_id,
                            std::size_t payload_size) noexcept;

  /**
   * @brief Derive a stable, locally administered pairing MAC from an identity.
   *
   * Controller identities such as "APOLLO-HID-..." share a long constant
   * prefix. Deriving the MAC from the first bytes would make every generated
   * pad advertise the same address. This helper hashes the complete identity
   * and forces the locally-administered/unicast bits, so two pads receive
   * different stable addresses.
   *
   * @param instance_id Complete controller identity, usually 16 bytes.
   * @return 6-byte MAC with the locally administered bit set.
   */
  std::array<std::uint8_t, 6> make_pairing_mac(
    std::span<const std::uint8_t> instance_id) noexcept;

  /**
   * @brief Copy a feature report into a caller-provided HID buffer.
   *
   * Accepts either a buffer large enough for the full report (report ID at
   * byte 0, tail zeroed) or an exact payload-only buffer (size - 1). Any other
   * size is rejected.
   *
   * @param report Encoded feature report.
   * @param buffer Destination buffer.
   * @return Bytes written, or 0 when the buffer is too small/mismatched.
   */
  std::size_t copy_feature_report(const EncodedReport &report,
                                  std::span<std::uint8_t> buffer) noexcept;

  /**
   * @brief Encode a state for the native DualSense USB profile.
   *
   * The report follows `struct dualsense_input_report` (USB report 0x01):
   *
   *   [ID][LX][LY][RX][RY][L2][R2][seq][buttons 0..3][reserved 4]
   *   [gyro x/y/z][accel x/y/z][timestamp][temperature][touch 0][touch 1]
   *   [reserved 12][status 3][reserved 8]
   *
   * Two 12-bit touch contacts live at bytes 33-40. Status is at 53-55:
   * battery/charging, jack/microphone detection, and microphone mute.
   *
   * @param state Portable gamepad state.
   * @return Encoded report with DUALSENSE_REPORT_ID and 64 bytes.
   */
  EncodedReport encode_dualsense(const GamepadState &state);

  /**
   * @brief Encode a state for the DualSense Edge USB profile.
   *
   * Same native layout as encode_dualsense(); the Edge extra buttons are
   * mapped as paddle1 -> left back paddle, paddle2 -> right back paddle,
   * paddle3 -> left function, paddle4 -> right function.
   *
   * @param state Portable gamepad state.
   * @return Encoded report with DUALSENSE_REPORT_ID and 64 bytes.
   */
  EncodedReport encode_dualsense_edge(const GamepadState &state);

  /**
   * @brief Encode a state as a DualSense Bluetooth input report (0x31).
   *
   * The 78-byte report has a two-byte Bluetooth header, the same 63-byte common
   * payload as USB, nine reserved bytes and a CRC32 at the end. The virtual
   * profile remains USB; this encoder is for consumers that bridge a physical
   * DualSense over Bluetooth or replay captured reports.
   *
   * @param state Portable gamepad state.
   * @return Encoded report with DUALSENSE_BT_REPORT_ID and 78 bytes.
   */
  EncodedReport encode_dualsense_bluetooth(const GamepadState &state);

  /**
   * @brief Build a native DualSense output report.
   *
   * USB reports are 48 bytes (report ID 0x02 plus the 47-byte common section).
   * Bluetooth reports are 78 bytes with the 0x10 tag,
   * a sequence number and a CRC32.
   *
   * @param state Fields to write and their valid flags.
   * @param bluetooth True for a Bluetooth 0x31 report, false for USB 0x02.
   * @return Encoded output report.
   */
  EncodedReport encode_dualsense_output(const DualSenseOutputState &state, bool bluetooth = false);

  /**
   * @brief Build an Xbox HID output report.
   *
   * The compatibility descriptor declares output report 0x03 with four vendor
   * bytes. The layout matches parse_xbox_output():
   *
   *   [ID 0x03][low rumble][high rumble][left trigger][right trigger]
   *
   * @param state Complete motor state.
   * @return Encoded report with XBOX_HID_OUTPUT_REPORT_ID and 5 bytes.
   */
  EncodedReport encode_xbox_output(const XboxOutputState &state);

  /**
   * @brief Compute the CRC32 used by PlayStation Bluetooth reports.
   *
   * The seed is 0xA1 for input reports and 0xA2 for output reports. The CRC
   * covers every byte before the four CRC bytes.
   *
   * @param seed Report-type seed.
   * @param data Covered bytes.
   * @return Little-endian CRC value.
   */
  std::uint32_t playstation_crc32(std::uint8_t seed, std::span<const std::uint8_t> data) noexcept;

  /**
   * @brief Map a raw DualSense trigger mode byte to a portable family.
   *
   * @param mode Raw firmware mode.
   * @return Portable family, AdaptiveTriggerMode::none when unknown.
   */
  AdaptiveTriggerMode adaptive_trigger_mode_from_raw(std::uint8_t mode) noexcept;

  /**
   * @brief Map a portable trigger family to the standard firmware mode byte.
   *
   * @param mode Portable family.
   * @return Raw firmware mode; 0x05 for none/unknown.
   */
  std::uint8_t adaptive_trigger_mode_to_raw(AdaptiveTriggerMode mode) noexcept;

  /**
   * @brief Estimate the strength of a raw trigger effect.
   *
   * Feedback and vibration pack ten 3-bit zone strengths; this returns the
   * highest active zone strength (1..8). Weapon, bow and machine store their
   * strength in the parameter block. The value is informative; consumers that
   * need fidelity should forward the raw parameters.
   *
   * @param effect Raw effect block.
   * @return Strength, or 0 for an inactive/unknown effect.
   */
  std::uint8_t trigger_effect_strength(const TriggerEffect &effect) noexcept;

  /// Build the firmware "off" effect.
  TriggerEffect make_trigger_effect_off() noexcept;
  /// Build a feedback (rigid) effect from a start zone and strength 1..8.
  TriggerEffect make_trigger_effect_feedback(std::uint8_t position,
                                             std::uint8_t strength) noexcept;
  /// Build a weapon effect between two zones with strength 1..8.
  TriggerEffect make_trigger_effect_weapon(std::uint8_t start_position,
                                           std::uint8_t end_position,
                                           std::uint8_t strength) noexcept;
  /// Build a vibration effect from a start zone, amplitude 1..8 and frequency.
  TriggerEffect make_trigger_effect_vibration(std::uint8_t position,
                                              std::uint8_t amplitude,
                                              std::uint8_t frequency) noexcept;
  /// Build a bow effect between two zones with strength and snap force.
  TriggerEffect make_trigger_effect_bow(std::uint8_t start_position,
                                        std::uint8_t end_position,
                                        std::uint8_t strength,
                                        std::uint8_t snap_force) noexcept;
  /// Build a galloping effect between two zones.
  TriggerEffect make_trigger_effect_galloping(std::uint8_t start_position,
                                              std::uint8_t end_position,
                                              std::uint8_t first_foot,
                                              std::uint8_t second_foot,
                                              std::uint8_t frequency) noexcept;
  /// Build a machine effect between two zones.
  TriggerEffect make_trigger_effect_machine(std::uint8_t start_position,
                                            std::uint8_t end_position,
                                            std::uint8_t strength_a,
                                            std::uint8_t strength_b,
                                            std::uint8_t frequency,
                                            std::uint8_t period) noexcept;

  /**
   * @brief Encode a state for the Xbox HID profile family.
   *
   * This is a HID gamepad with Xbox identity. It is visible to DirectInput and
   * Steam, but it is **not** an XInput/XUSB device. Use ViGEmBus when XInput
   * identity is required.
   *
   * @param state Portable gamepad state.
   * @return Encoded report with XBOX_HID_REPORT_ID and 17 bytes.
   */
  EncodedReport encode_xbox_hid(const GamepadState &state);

  /**
   * @brief Encode a state for the Switch Pro profile.
   *
   * The report uses the Switch Pro report ID 0x30 and an opaque vendor blob for
   * IMU/battery data. It is an experimental HID compatibility profile.
   *
   * @param state Portable gamepad state.
   * @return Encoded report with SWITCH_PRO_REPORT_ID and 49 bytes.
   */
  EncodedReport encode_switch_pro(const GamepadState &state);

  /**
   * @brief Encode a state for the Steam Controller/Deck profile.
   *
   * The descriptor exposes a HID gamepad with Steam identity and an opaque
   * vendor blob for touchpads/IMU. It is an experimental compatibility profile.
   *
   * @param state Portable gamepad state.
   * @return Encoded report with STEAM_REPORT_ID and 64 bytes.
   */
  EncodedReport encode_steam(const GamepadState &state);

  /**
   * @brief Encode a state for the given profile.
   *
   * @param profile Profile identifier.
   * @param state Portable gamepad state.
   * @return Encoded report.
   */
  EncodedReport encode_report(Profile profile, const GamepadState &state);

  /**
   * @brief Decode a DualShock 4 USB output report payload (report ID 0x05).
   *
   * The offset table matches the public USB layout used by the Linux
   * `hid-playstation` driver: valid flags at 0-1, a reserved byte at 2,
   * motors at 3-4 and lightbar RGB at 5-7.
   *
   * @param payload Report bytes excluding the report ID.
   * @return Feedback, or std::nullopt when the payload is too short.
   */
  std::optional<Feedback> parse_dualshock4_output(std::span<const std::uint8_t> payload);

  /**
   * @brief Decode a native DualSense USB output report payload (report ID 0x02).
   *
   * Payload offsets match `struct dualsense_output_report_common` from the Linux
   * `hid-playstation` driver:
   *
   *   [0] valid_flag0, [1] valid_flag1, [2] right motor, [3] left motor,
   *   [4..9] audio controls, [10..20] right trigger block,
   *   [21..31] left trigger block, [32..37] host timestamp/motor power,
   *   [38] valid_flag2, [39..40] haptics/reserved, [41] lightbar setup,
   *   [42] brightness, [43] player LEDs, [44..46] red/green/blue.
   *
   * Valid flags gate every optional field so a rumble-only report does not
   * turn the lightbar black and a lightbar-only report does not stop the
   * motors. Both trigger blocks are preserved verbatim, including the
   * firmware "off" mode 0x05, and `trigger_valid_flags` reports which blocks
   * the output report actually carried. A rumble report with zero motors is a
   * stop request and sets `rumble`. Truncated payloads return std::nullopt
   * instead of reading past the buffer.
   *
   * @param payload Report bytes excluding the report ID.
   * @return Feedback, or std::nullopt when the payload is too short.
   */
  std::optional<Feedback> parse_dualsense_output(std::span<const std::uint8_t> payload);

  /**
   * @brief Decode an Xbox HID output report payload (report ID 0x03).
   *
   * @param payload Report bytes excluding the report ID.
   * @return Feedback, or std::nullopt when the payload is too short.
   */
  std::optional<Feedback> parse_xbox_output(std::span<const std::uint8_t> payload);

  /**
   * @brief Decode a Switch Pro output report payload (report ID 0x01).
   *
   * @param payload Report bytes excluding the report ID.
   * @return Feedback, or std::nullopt when the payload is too short.
   */
  std::optional<Feedback> parse_switch_pro_output(std::span<const std::uint8_t> payload);

  /**
   * @brief Decode a Steam Controller/Deck output report payload.
   *
   * @param payload Report bytes excluding the report ID.
   * @return Feedback, or std::nullopt when the payload is too short.
   */
  std::optional<Feedback> parse_steam_output(std::span<const std::uint8_t> payload);

  /**
   * @brief Decode feedback for the given profile.
   *
   * @param profile Profile identifier.
   * @param payload Output report payload, excluding the report ID.
   * @return Feedback, or std::nullopt when the profile has no output reports or
   *         the payload is too short.
   */
  std::optional<Feedback> parse_feedback(Profile profile, std::span<const std::uint8_t> payload);

  /**
   * @brief Create a centered, neutral state.
   *
   * @return Neutral state.
   */
  constexpr GamepadState neutral_gamepad_state() {
    GamepadState state {};
    state.hat = 8;
    return state;
  }

}  // namespace apollo::hid
