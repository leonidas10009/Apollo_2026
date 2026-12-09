/**
 * @file src/core/report.cpp
 * @brief Profile-independent gamepad report encoders and feedback decoders.
 */
#include <apollo/hid/report.hpp>

#include <algorithm>
#include <array>
#include <cstdint>
#include <span>

namespace apollo::hid {
  namespace {

    // ---------------------------------------------------------------------
    // Shared helpers
    // ---------------------------------------------------------------------

    /**
     * @brief Scale a signed 16-bit axis to the unsigned 8-bit HID range.
     *
     * @param value Signed axis value.
     * @return Unsigned axis value, 0..255.
     */
    std::uint8_t scale_axis(std::int16_t value) {
      const auto clamped = std::clamp<std::int32_t>(value, -32768, 32767);
      const auto scaled = (clamped + 32768) * 255 + 32767;
      return static_cast<std::uint8_t>(std::clamp<std::int32_t>(scaled / 65535, 0, 255));
    }

    /**
     * @brief Resolve a D-pad direction from the hat or discrete buttons.
     *
     * @param state Portable gamepad state.
     * @return 0..7 clockwise from north, or 8 for neutral.
     */
    std::uint8_t hat_from_state(const GamepadState &state) {
      if (state.hat <= 7) {
        return state.hat;
      }

      const auto pressed = [&state](Button button) {
        return (state.buttons & static_cast<std::uint32_t>(button)) != 0;
      };
      const bool up = pressed(Button::dpad_up);
      const bool down = pressed(Button::dpad_down);
      const bool left = pressed(Button::dpad_left);
      const bool right = pressed(Button::dpad_right);

      if (up && right) {
        return 1;
      }
      if (right && down) {
        return 3;
      }
      if (down && left) {
        return 5;
      }
      if (left && up) {
        return 7;
      }
      if (up) {
        return 0;
      }
      if (right) {
        return 2;
      }
      if (down) {
        return 4;
      }
      if (left) {
        return 6;
      }
      return 8;
    }

    /**
     * @brief Check whether a button is pressed.
     *
     * @param state Gamepad state.
     * @param button Button to test.
     * @return True when pressed.
     */
    bool pressed(const GamepadState &state, Button button) {
      return (state.buttons & static_cast<std::uint32_t>(button)) != 0;
    }

    /**
     * @brief Write a little-endian 16-bit value.
     *
     * @param report Target report.
     * @param offset Byte offset.
     * @param value Value to write.
     */
    void write_le16(EncodedReport &report, std::size_t offset, std::uint16_t value) {
      report.data[offset] = static_cast<std::uint8_t>(value & 0xFFU);
      report.data[offset + 1] = static_cast<std::uint8_t>((value >> 8) & 0xFFU);
    }

    /**
     * @brief Write a little-endian 32-bit value.
     *
     * @param report Target report.
     * @param offset Byte offset.
     * @param value Value to write.
     */
    void write_le32(EncodedReport &report, std::size_t offset, std::uint32_t value) {
      report.data[offset] = static_cast<std::uint8_t>(value & 0xFFU);
      report.data[offset + 1] = static_cast<std::uint8_t>((value >> 8) & 0xFFU);
      report.data[offset + 2] = static_cast<std::uint8_t>((value >> 16) & 0xFFU);
      report.data[offset + 3] = static_cast<std::uint8_t>((value >> 24) & 0xFFU);
    }

    /**
     * @brief Build the shared 20-bit button mask used by Xbox, Switch and Steam.
     *
     * Bit order:
     *   0 A, 1 B, 2 X, 3 Y, 4 LB, 5 RB, 6 Back, 7 Start, 8 Guide,
     *   9 L3, 10 R3, 11 Up, 12 Down, 13 Left, 14 Right, 15 Share/misc2,
     *   16-19 paddles.
     *
     * @param state Gamepad state.
     * @param fold_triggers True when the profile has no analog trigger axes.
     * @return 20-bit button mask.
     */
    std::uint32_t common_button_mask(const GamepadState &state, bool fold_triggers) {
      std::uint32_t mask = 0;
      const auto set = [&state, &mask](Button button, std::uint32_t bit) {
        if (pressed(state, button)) {
          mask |= (1U << bit);
        }
      };

      set(Button::a, 0);
      set(Button::b, 1);
      set(Button::x, 2);
      set(Button::y, 3);
      set(Button::left_shoulder, 4);
      set(Button::right_shoulder, 5);
      set(Button::back, 6);
      set(Button::start, 7);
      set(Button::guide, 8);
      set(Button::left_stick, 9);
      set(Button::right_stick, 10);
      set(Button::dpad_up, 11);
      set(Button::dpad_down, 12);
      set(Button::dpad_left, 13);
      set(Button::dpad_right, 14);
      set(Button::misc2, 15);
      set(Button::paddle1, 16);
      set(Button::paddle2, 17);
      set(Button::paddle3, 18);
      set(Button::paddle4, 19);

      if (fold_triggers) {
        if (state.left_trigger > 0) {
          mask |= (1U << 4);
        }
        if (state.right_trigger > 0) {
          mask |= (1U << 5);
        }
      }
      return mask;
    }

    // ---------------------------------------------------------------------
    // DualShock 4
    // ---------------------------------------------------------------------

    /**
     * @brief Write the common DualShock 4 USB state.
     *
     * Offsets follow `struct dualshock4_input_report_usb`: the 32-byte common
     * block starts at byte 1, one 9-byte touch record starts at byte 34 and the
     * report ends with three reserved bytes.
     *
     * @param report Target 64-byte report.
     * @param state Gamepad state.
     */
    void write_dualshock4_state(EncodedReport &report, const GamepadState &state) {
      report.data[1] = scale_axis(state.left_x);
      report.data[2] = scale_axis(state.left_y);
      report.data[3] = scale_axis(state.right_x);
      report.data[4] = scale_axis(state.right_y);

      const auto hat = hat_from_state(state);
      std::uint8_t face_and_hat = static_cast<std::uint8_t>((hat <= 7 ? hat : 8) & 0x0F);
      if (pressed(state, Button::x)) {
        face_and_hat |= 0x10;  // Square
      }
      if (pressed(state, Button::a)) {
        face_and_hat |= 0x20;  // Cross
      }
      if (pressed(state, Button::b)) {
        face_and_hat |= 0x40;  // Circle
      }
      if (pressed(state, Button::y)) {
        face_and_hat |= 0x80;  // Triangle
      }
      report.data[5] = face_and_hat;

      std::uint8_t shoulders = 0;
      if (pressed(state, Button::left_shoulder)) {
        shoulders |= 0x01;
      }
      if (pressed(state, Button::right_shoulder)) {
        shoulders |= 0x02;
      }
      if (state.left_trigger > 0) {
        shoulders |= 0x04;
      }
      if (state.right_trigger > 0) {
        shoulders |= 0x08;
      }
      if (pressed(state, Button::back)) {
        shoulders |= 0x10;
      }
      if (pressed(state, Button::start)) {
        shoulders |= 0x20;
      }
      if (pressed(state, Button::left_stick)) {
        shoulders |= 0x40;
      }
      if (pressed(state, Button::right_stick)) {
        shoulders |= 0x80;
      }
      report.data[6] = shoulders;

      std::uint8_t system = 0;
      if (pressed(state, Button::guide)) {
        system |= 0x01;
      }
      if (pressed(state, Button::misc1) || pressed(state, Button::touchpad_click)) {
        system |= 0x02;
      }
      report.data[7] = system;

      report.data[8] = state.left_trigger;
      report.data[9] = state.right_trigger;

      write_le16(report, 10, state.timestamp);
      report.data[12] = state.temperature;
      write_le16(report, 13, static_cast<std::uint16_t>(state.imu.gyro_x));
      write_le16(report, 15, static_cast<std::uint16_t>(state.imu.gyro_y));
      write_le16(report, 17, static_cast<std::uint16_t>(state.imu.gyro_z));
      write_le16(report, 19, static_cast<std::uint16_t>(state.imu.accel_x));
      write_le16(report, 21, static_cast<std::uint16_t>(state.imu.accel_y));
      write_le16(report, 23, static_cast<std::uint16_t>(state.imu.accel_z));

      // Status block: battery capacity + cable state.
      const auto battery = static_cast<std::uint8_t>(std::min<std::uint8_t>(state.battery_level, 10));
      report.data[30] = static_cast<std::uint8_t>(battery & 0x0FU);
      if (state.battery_cable) {
        report.data[30] |= 0x10U;
      }
      report.data[31] = 0;
      report.data[32] = 0;

      // One native 9-byte touch record: timestamp, then two 4-byte points.
      report.data[33] = 1;
      report.data[34] = state.touchpad.timestamp;
      for (std::size_t index = 0; index < state.touchpad.points.size(); ++index) {
        const auto &point = state.touchpad.points[index];
        auto *event = report.data.data() + 35 + index * 4;
        event[0] = static_cast<std::uint8_t>((point.id & 0x7FU) | (point.active ? 0U : 0x80U));
        const auto x = static_cast<std::uint16_t>(std::min<std::uint16_t>(point.x, 0x0FFFU));
        const auto y = static_cast<std::uint16_t>(std::min<std::uint16_t>(point.y, 0x0FFFU));
        event[1] = static_cast<std::uint8_t>(x & 0xFFU);
        event[2] = static_cast<std::uint8_t>(((x >> 8) & 0x0FU) | ((y & 0x0FU) << 4));
        event[3] = static_cast<std::uint8_t>((y >> 4) & 0xFFU);
      }
    }

    // ---------------------------------------------------------------------
    // DualSense input
    // ---------------------------------------------------------------------

    /// Byte offsets of the native DualSense 0x01 input payload (excluding ID).
    namespace ds5_input {
      inline constexpr std::size_t left_x = 0;
      inline constexpr std::size_t left_y = 1;
      inline constexpr std::size_t right_x = 2;
      inline constexpr std::size_t right_y = 3;
      inline constexpr std::size_t left_trigger = 4;
      inline constexpr std::size_t right_trigger = 5;
      inline constexpr std::size_t sequence = 6;
      inline constexpr std::size_t buttons = 7;
      inline constexpr std::size_t reserved1 = 11;
      inline constexpr std::size_t gyro = 15;
      inline constexpr std::size_t accel = 21;
      inline constexpr std::size_t sensor_timestamp = 27;
      inline constexpr std::size_t temperature = 31;
      inline constexpr std::size_t touch = 32;
      inline constexpr std::size_t reserved2 = 40;
      inline constexpr std::size_t status = 52;
      inline constexpr std::size_t reserved3 = 55;
      inline constexpr std::size_t payload_size = 63;
    }  // namespace ds5_input

    static_assert(ds5_input::reserved3 + 8 == ds5_input::payload_size);

    /**
     * @brief Build one native 4-byte DualSense touch point.
     *
     * @param point Portable touch point.
     * @param destination Destination bytes.
     */
    void write_dualsense_touch(const TouchPoint &point, std::uint8_t *destination) {
      const auto x = static_cast<std::uint16_t>(std::min<std::uint16_t>(point.x, 0x0FFFU));
      const auto y = static_cast<std::uint16_t>(std::min<std::uint16_t>(point.y, 0x0FFFU));
      destination[0] = static_cast<std::uint8_t>((point.id & 0x7FU) | (point.active ? 0U : 0x80U));
      destination[1] = static_cast<std::uint8_t>(x & 0xFFU);
      destination[2] = static_cast<std::uint8_t>(((x >> 8) & 0x0FU) | ((y & 0x0FU) << 4));
      destination[3] = static_cast<std::uint8_t>((y >> 4) & 0xFFU);
    }

    /**
     * @brief Write the native DualSense common input payload after the report ID.
     *
     * @param report Target 64-byte report.
     * @param state Gamepad state.
     * @param edge True for DualSense Edge extra buttons.
     */
    void write_dualsense_state(EncodedReport &report, const GamepadState &state, bool edge) {
      auto &data = report.data;
      data[1 + ds5_input::left_x] = scale_axis(state.left_x);
      data[1 + ds5_input::left_y] = scale_axis(state.left_y);
      data[1 + ds5_input::right_x] = scale_axis(state.right_x);
      data[1 + ds5_input::right_y] = scale_axis(state.right_y);
      data[1 + ds5_input::left_trigger] = state.left_trigger;
      data[1 + ds5_input::right_trigger] = state.right_trigger;
      data[1 + ds5_input::sequence] = state.sequence_number;

      auto *buttons = data.data() + 1 + ds5_input::buttons;
      const auto hat = hat_from_state(state);
      buttons[0] = static_cast<std::uint8_t>((hat <= 7 ? hat : 8) & 0x0F);
      if (pressed(state, Button::x)) {
        buttons[0] |= 0x10;  // Square
      }
      if (pressed(state, Button::a)) {
        buttons[0] |= 0x20;  // Cross
      }
      if (pressed(state, Button::b)) {
        buttons[0] |= 0x40;  // Circle
      }
      if (pressed(state, Button::y)) {
        buttons[0] |= 0x80;  // Triangle
      }

      if (pressed(state, Button::left_shoulder)) {
        buttons[1] |= 0x01;
      }
      if (pressed(state, Button::right_shoulder)) {
        buttons[1] |= 0x02;
      }
      if (state.left_trigger > 0) {
        buttons[1] |= 0x04;
      }
      if (state.right_trigger > 0) {
        buttons[1] |= 0x08;
      }
      if (pressed(state, Button::back)) {
        buttons[1] |= 0x10;
      }
      if (pressed(state, Button::start)) {
        buttons[1] |= 0x20;
      }
      if (pressed(state, Button::left_stick)) {
        buttons[1] |= 0x40;
      }
      if (pressed(state, Button::right_stick)) {
        buttons[1] |= 0x80;
      }

      if (pressed(state, Button::guide)) {
        buttons[2] |= 0x01;
      }
      if (pressed(state, Button::misc1) || pressed(state, Button::touchpad_click)) {
        buttons[2] |= 0x02;
      }
      if (pressed(state, Button::mute)) {
        buttons[2] |= 0x04;
      }
      if (edge) {
        // DualSense Edge: bits 4-7 carry Fn1, Fn2 and the two back paddles.
        if (pressed(state, Button::paddle3)) {
          buttons[2] |= 0x10;
        }
        if (pressed(state, Button::paddle4)) {
          buttons[2] |= 0x20;
        }
        if (pressed(state, Button::paddle1)) {
          buttons[2] |= 0x40;
        }
        if (pressed(state, Button::paddle2)) {
          buttons[2] |= 0x80;
        }
      }
      buttons[3] = 0;

      write_le16(report, 1 + ds5_input::gyro, static_cast<std::uint16_t>(state.imu.gyro_x));
      write_le16(report, 1 + ds5_input::gyro + 2, static_cast<std::uint16_t>(state.imu.gyro_y));
      write_le16(report, 1 + ds5_input::gyro + 4, static_cast<std::uint16_t>(state.imu.gyro_z));
      write_le16(report, 1 + ds5_input::accel, static_cast<std::uint16_t>(state.imu.accel_x));
      write_le16(report, 1 + ds5_input::accel + 2, static_cast<std::uint16_t>(state.imu.accel_y));
      write_le16(report, 1 + ds5_input::accel + 4, static_cast<std::uint16_t>(state.imu.accel_z));
      write_le32(report, 1 + ds5_input::sensor_timestamp, state.sensor_timestamp);
      data[1 + ds5_input::temperature] = state.temperature;

      write_dualsense_touch(state.touchpad.points[0], data.data() + 1 + ds5_input::touch);
      write_dualsense_touch(state.touchpad.points[1],
                            data.data() + 1 + ds5_input::touch + 4);

      // Status bytes: battery/charging, jack/microphone detection, mic mute.
      const auto battery = static_cast<std::uint8_t>(std::min<std::uint8_t>(state.battery_level, 10));
      std::uint8_t charging = 0;
      if (state.battery_status <= 0x0FU) {
        charging = state.battery_status;
      } else if (state.battery_cable) {
        charging = battery >= 10 ? 0x02 : 0x01;
      }
      data[1 + ds5_input::status] = static_cast<std::uint8_t>(battery | (charging << 4));
      std::uint8_t status1 = 0;
      if (state.headphones_connected) {
        status1 |= 0x01;
      }
      if (state.microphone_connected) {
        status1 |= 0x02;
      }
      if (state.microphone_muted) {
        status1 |= 0x04;
      }
      data[1 + ds5_input::status + 1] = status1;
      data[1 + ds5_input::status + 2] = 0;
    }

    // ---------------------------------------------------------------------
    // DualSense output
    // ---------------------------------------------------------------------

    /// Byte offsets of the native DualSense output report, including the ID.
    namespace ds5_output {
      inline constexpr std::size_t report_id = 0;
      inline constexpr std::size_t valid_flag0 = 1;
      inline constexpr std::size_t valid_flag1 = 2;
      inline constexpr std::size_t right_motor = 3;
      inline constexpr std::size_t left_motor = 4;
      inline constexpr std::size_t mute_led = 9;
      inline constexpr std::size_t right_trigger = 11;
      inline constexpr std::size_t left_trigger = 22;
      inline constexpr std::size_t valid_flag2 = 39;
      inline constexpr std::size_t lightbar_setup = 42;
      inline constexpr std::size_t led_brightness = 43;
      inline constexpr std::size_t player_leds = 44;
      inline constexpr std::size_t lightbar = 45;
      inline constexpr std::size_t usb_size = 48;
      inline constexpr std::size_t bt_size = 78;
      inline constexpr std::size_t bt_crc = 74;
    }  // namespace ds5_output

    static_assert(ds5_output::lightbar + 3 == 48);

    // ---------------------------------------------------------------------
    // PlayStation Bluetooth CRC
    // ---------------------------------------------------------------------

    /**
     * @brief Update a standard reflected CRC-32.
     *
     * @param crc Running CRC.
     * @param data Input bytes.
     * @return Updated CRC.
     */
    std::uint32_t crc32_update(std::uint32_t crc, std::span<const std::uint8_t> data) noexcept {
      for (const auto byte : data) {
        crc ^= byte;
        for (int bit = 0; bit < 8; ++bit) {
          crc = (crc >> 1) ^ (0xEDB88320U & (0U - (crc & 1U)));
        }
      }
      return crc;
    }

    /**
     * @brief Clamp a trigger zone to the 0..9 range.
     *
     * @param value Input zone.
     * @return Clamped zone.
     */
    std::uint8_t clamp_zone(std::uint8_t value) noexcept {
      return std::min<std::uint8_t>(value, 9);
    }

    /**
     * @brief Clamp a motor/effect strength to 1..8.
     *
     * @param value Input strength.
     * @return Clamped strength.
     */
    std::uint8_t clamp_strength(std::uint8_t value) noexcept {
      return std::clamp<std::uint8_t>(value, 1, 8);
    }

    /**
     * @brief Pack ten zone strengths into a feedback/vibration effect block.
     *
     * @param effect Effect to fill.
     * @param strengths Per-zone strengths, 0 disables a zone.
     * @param frequency Vibration frequency, 0 for feedback.
     */
    void pack_trigger_zones(TriggerEffect &effect,
                            const std::array<std::uint8_t, 10> &strengths,
                            std::uint8_t frequency) noexcept {
      std::uint16_t active_zones = 0;
      std::uint32_t strength_zones = 0;
      for (std::size_t index = 0; index < strengths.size(); ++index) {
        const auto strength = std::min<std::uint8_t>(strengths[index], 8);
        if (strength > 0) {
          active_zones |= static_cast<std::uint16_t>(1U << index);
          strength_zones |= static_cast<std::uint32_t>(strength - 1) << (3 * index);
        }
      }
      effect.parameters[0] = static_cast<std::uint8_t>(active_zones & 0xFFU);
      effect.parameters[1] = static_cast<std::uint8_t>((active_zones >> 8) & 0xFFU);
      effect.parameters[2] = static_cast<std::uint8_t>(strength_zones & 0xFFU);
      effect.parameters[3] = static_cast<std::uint8_t>((strength_zones >> 8) & 0xFFU);
      effect.parameters[4] = static_cast<std::uint8_t>((strength_zones >> 16) & 0xFFU);
      effect.parameters[5] = static_cast<std::uint8_t>((strength_zones >> 24) & 0xFFU);
      effect.parameters[9] = frequency;
    }

    /**
     * @brief Encode a D-pad/face/trigger family report shared by Xbox/Switch/Steam.
     *
     * @param report Target report.
     * @param state Gamepad state.
     * @param fold_triggers True when the profile has no analog trigger axes.
     * @param offset Offset of the hat/button block.
     */
    void write_common_dpad_and_buttons(EncodedReport &report,
                                       const GamepadState &state,
                                       bool fold_triggers,
                                       std::size_t offset) {
      const auto hat = hat_from_state(state);
      const auto mask = common_button_mask(state, fold_triggers);
      report.data[offset] = static_cast<std::uint8_t>((hat <= 7 ? hat : 0x0F) |
                                                      ((mask & 0x0F) << 4));
      report.data[offset + 1] = static_cast<std::uint8_t>((mask >> 4) & 0xFF);
      report.data[offset + 2] = static_cast<std::uint8_t>((mask >> 12) & 0xFF);
    }

  }  // namespace

  // -----------------------------------------------------------------------
  // Input encoders
  // -----------------------------------------------------------------------

  EncodedReport encode_generic_gamepad(const GamepadState &state) {
    EncodedReport report {};
    report.report_id = GENERIC_REPORT_ID;
    report.data[0] = GENERIC_REPORT_ID;
    report.data[1] = static_cast<std::uint8_t>(state.buttons & 0xFFU);
    report.data[2] = static_cast<std::uint8_t>(state.hat <= 7 ? state.hat : 0x0FU);
    report.data[3] = scale_axis(state.left_x);
    report.data[4] = scale_axis(state.left_y);
    report.data[5] = state.left_trigger;
    report.data[6] = state.right_trigger;
    report.size = 7;
    return report;
  }

  EncodedReport encode_dualshock4(const GamepadState &state) {
    EncodedReport report {};
    report.report_id = DUALSHOCK4_REPORT_ID;
    report.data[0] = DUALSHOCK4_REPORT_ID;
    write_dualshock4_state(report, state);
    report.size = DUALSHOCK4_REPORT_SIZE;
    return report;
  }

  EncodedReport encode_dualshock4_bluetooth(const GamepadState &state) {
    const auto usb = encode_dualshock4(state);

    EncodedReport report {};
    report.report_id = DUALSHOCK4_BT_REPORT_ID;
    report.data[0] = DUALSHOCK4_BT_REPORT_ID;
    // Real DualShock 4 Bluetooth reports use the 0xC0 0x00 header.
    report.data[1] = 0xC0;
    report.data[2] = 0x00;
    // The 32-byte common section starts at byte 3.
    std::copy(usb.data.begin() + 1, usb.data.begin() + 33, report.data.begin() + 3);
    // One 9-byte touch record at bytes 36-44 and a CRC at 74-77.
    report.data[35] = 1;
    std::copy(usb.data.begin() + 34, usb.data.begin() + 43, report.data.begin() + 36);
    const auto crc = playstation_crc32(
      PLAYSTATION_INPUT_CRC_SEED,
      std::span<const std::uint8_t>(report.data.data(), DUALSHOCK4_BT_REPORT_SIZE - 4));
    report.data[DUALSHOCK4_BT_REPORT_SIZE - 4] = static_cast<std::uint8_t>(crc & 0xFFU);
    report.data[DUALSHOCK4_BT_REPORT_SIZE - 3] = static_cast<std::uint8_t>((crc >> 8) & 0xFFU);
    report.data[DUALSHOCK4_BT_REPORT_SIZE - 2] = static_cast<std::uint8_t>((crc >> 16) & 0xFFU);
    report.data[DUALSHOCK4_BT_REPORT_SIZE - 1] = static_cast<std::uint8_t>((crc >> 24) & 0xFFU);
    report.size = DUALSHOCK4_BT_REPORT_SIZE;
    return report;
  }

  EncodedReport encode_dualshock4_output(const DualShock4OutputState &state, bool bluetooth) {
    std::array<std::uint8_t, 10> common {};
    std::uint8_t valid0 = 0;
    if (state.rumble) {
      valid0 |= 0x01;
    }
    if (state.lightbar) {
      valid0 |= 0x02;
    }
    if (state.blink) {
      valid0 |= 0x04;
    }
    common[0] = valid0;
    common[1] = 0;  // valid_flag1: no audio/LED extensions
    common[2] = 0;  // reserved
    common[3] = state.high_frequency_rumble;
    common[4] = state.low_frequency_rumble;
    common[5] = state.red;
    common[6] = state.green;
    common[7] = state.blue;
    common[8] = state.blink_on;
    common[9] = state.blink_off;

    EncodedReport report {};
    if (!bluetooth) {
      report.report_id = DUALSHOCK4_OUTPUT_REPORT_ID;
      report.data[0] = DUALSHOCK4_OUTPUT_REPORT_ID;
      std::copy(common.begin(), common.end(), report.data.begin() + 1);
      report.size = DUALSHOCK4_OUTPUT_REPORT_SIZE;
      return report;
    }

    report.report_id = DUALSHOCK4_BT_REPORT_ID;
    report.data[0] = DUALSHOCK4_BT_REPORT_ID;
    // The controller ignores Bluetooth output reports unless hw_control says
    // that the packet carries HID data and a CRC32 trailer.
    report.data[1] = DUALSHOCK4_BT_OUTPUT_HW_CONTROL;
    report.data[2] = 0;  // audio_control
    std::copy(common.begin(), common.end(), report.data.begin() + 3);
    const auto crc = playstation_crc32(
      PLAYSTATION_OUTPUT_CRC_SEED,
      std::span<const std::uint8_t>(report.data.data(), DUALSHOCK4_BT_REPORT_SIZE - 4));
    report.data[DUALSHOCK4_BT_REPORT_SIZE - 4] = static_cast<std::uint8_t>(crc & 0xFFU);
    report.data[DUALSHOCK4_BT_REPORT_SIZE - 3] = static_cast<std::uint8_t>((crc >> 8) & 0xFFU);
    report.data[DUALSHOCK4_BT_REPORT_SIZE - 2] = static_cast<std::uint8_t>((crc >> 16) & 0xFFU);
    report.data[DUALSHOCK4_BT_REPORT_SIZE - 1] = static_cast<std::uint8_t>((crc >> 24) & 0xFFU);
    report.size = DUALSHOCK4_BT_REPORT_SIZE;
    return report;
  }

  std::optional<EncodedReport> encode_feature_report(Profile profile,
                                                     std::uint8_t report_id,
                                                     std::span<const std::uint8_t> mac) {
    // Neutral calibration values used by inputino/WinUHid (MIT). The report
    // includes the report ID at byte 0, following the Windows HID buffer
    // convention. Unsupported bytes stay zero.
    constexpr std::array<std::uint8_t, 35> calibration {
      0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,  // ID + gyro biases
      0x10, 0x27, 0xF0, 0xD8,                    // pitch plus/minus
      0x10, 0x27, 0xF0, 0xD8,                    // yaw plus/minus
      0x10, 0x27, 0xF0, 0xD8,                    // roll plus/minus
      0xF4, 0x01, 0xF4, 0x01,                    // speed plus/minus
      0x10, 0x27, 0xF0, 0xD8,                    // acc X plus/minus
      0x10, 0x27, 0xF0, 0xD8,                    // acc Y plus/minus
      0x10, 0x27, 0xF0, 0xD8,                    // acc Z plus/minus
    };

    constexpr std::array<std::uint8_t, 64> dualsense_firmware {
      0x20, 0x4A, 0x61, 0x6E, 0x20, 0x32, 0x39, 0x20,
      0x32, 0x30, 0x32, 0x34, 0x30, 0x39, 0x3A, 0x31,
      0x33, 0x3A, 0x35, 0x39, 0x02, 0x00, 0x04, 0x00,
      0x14, 0x04, 0x00, 0x00, 0x0A, 0x00, 0x0C, 0x01,
      0x51, 0x0A, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
      0x00, 0x00, 0x00, 0x00, 0x58, 0x04, 0x00, 0x00,
      0x2A, 0x00, 0x01, 0x00, 0x09, 0x00, 0x02, 0x00,
      0x06, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    };

    constexpr std::array<std::uint8_t, 49> dualshock4_firmware {
      0xA3, 0x41, 0x75, 0x67, 0x20, 0x20, 0x33, 0x20,
      0x32, 0x30, 0x31, 0x33, 0x00, 0x00, 0x00, 0x00,
      0x00, 0x30, 0x37, 0x3A, 0x30, 0x31, 0x3A, 0x31,
      0x32, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
      0x00, 0x00, 0x01, 0x00, 0x31, 0x03, 0x00, 0x00,
      0x00, 0x49, 0x00, 0x05, 0x00, 0x00, 0x80, 0x03,
      0x00,
    };

    const auto make = [](std::span<const std::uint8_t> bytes,
                         std::size_t total_size) -> std::optional<EncodedReport> {
      if (bytes.empty() || bytes.size() > total_size || total_size > MAX_REPORT_SIZE) {
        return std::nullopt;
      }
      EncodedReport report {};
      report.report_id = bytes[0];
      report.size = total_size;
      std::copy(bytes.begin(), bytes.end(), report.data.begin());
      return report;
    };

    const auto make_calibration = [&](std::uint8_t id,
                                      std::size_t total_size) -> std::optional<EncodedReport> {
      std::array<std::uint8_t, 41> report {};
      std::copy(calibration.begin(), calibration.end(), report.begin());
      report[0] = id;
      return make(std::span<const std::uint8_t>(report.data(), total_size), total_size);
    };

    const auto make_pairing = [&make, mac](std::uint8_t id,
                                            std::size_t total_size) -> std::optional<EncodedReport> {
      constexpr std::array<std::uint8_t, 6> default_mac {0x02, 0x00, 0x00, 0x00, 0x00, 0x01};
      const auto source = mac.size() == 6 ? mac : std::span<const std::uint8_t>(default_mac);
      std::array<std::uint8_t, 20> report {};
      report[0] = id;
      for (std::size_t index = 0; index < 6; ++index) {
        report[1 + index] = source[5 - index];
      }
      return make(std::span<const std::uint8_t>(report.data(), total_size), total_size);
    };

    const auto make_zero_feature = [&make](std::uint8_t id,
                                           std::size_t total_size) -> std::optional<EncodedReport> {
      if (total_size == 0 || total_size > MAX_REPORT_SIZE) {
        return std::nullopt;
      }
      std::array<std::uint8_t, MAX_REPORT_SIZE> report {};
      report[0] = id;
      return make(std::span<const std::uint8_t>(report.data(), total_size), total_size);
    };

    if (profile == Profile::dualshock4) {
      switch (report_id) {
        case 0x02:
          return make_calibration(0x02, 37);
        case 0x12:
          return make_pairing(0x12, 16);
        case 0xA3:
          return make(dualshock4_firmware, 49);
        default:
          return std::nullopt;
      }
    }

    if (profile == Profile::dualsense || profile == Profile::dualsense_edge) {
      switch (report_id) {
        case 0x05:
          return make_calibration(0x05, 41);
        case 0x09:
          return make_pairing(0x09, 20);
        case 0x20:
          return make(dualsense_firmware, 64);
        case 0x22: {
          // Bluetooth patch information. A virtual USB DualSense has no patch,
          // so the honest response is the report ID followed by zeroes. The
          // descriptor declares 64 bytes and libScePad consumers may probe it.
          EncodedReport report {};
          report.report_id = 0x22;
          report.data[0] = 0x22;
          report.size = 64;
          return report;
        }
        default:
          break;
      }

      // The real DualSense descriptor declares many feature reports that have
      // no meaning for a virtual USB pad. Windows.Gaming.Input enumerates the
      // HID collection and probes some of them during device arrival; a
      // STATUS_NOT_SUPPORTED answer makes the provider drop the controller even
      // though the input descriptor is valid. Answer every declared feature
      // report with a neutral, correctly sized body. Known reports above keep
      // their calibrated/pairing/firmware payloads.
      switch (report_id) {
        case 0x0A:
          return make_zero_feature(0x0A, 27);
        case 0x21:
          return make_zero_feature(0x21, 5);
        case 0x80:
          return make_zero_feature(0x80, 64);
        case 0x81:
          return make_zero_feature(0x81, 64);
        case 0x82:
          return make_zero_feature(0x82, 10);
        case 0x83:
          return make_zero_feature(0x83, 64);
        case 0x84:
          return make_zero_feature(0x84, 64);
        case 0x85:
          return make_zero_feature(0x85, 3);
        case 0xA0:
          return make_zero_feature(0xA0, 2);
        case 0xE0:
          return make_zero_feature(0xE0, 64);
        case 0xF0:
          return make_zero_feature(0xF0, 64);
        case 0xF1:
          return make_zero_feature(0xF1, 64);
        case 0xF2:
          return make_zero_feature(0xF2, 16);
        case 0xF4:
          return make_zero_feature(0xF4, 64);
        case 0xF5:
          return make_zero_feature(0xF5, 4);
        default:
          return std::nullopt;
      }
    }

    return std::nullopt;
  }

  bool supports_feature_set(Profile profile,
                            std::uint8_t report_id,
                            std::size_t payload_size) noexcept {
    // DualSense feature 0x08 is "Set Bluetooth Control". Its descriptor
    // declares 47 payload bytes (48 with the report ID). The virtual device is
    // USB-only, so the write has no physical effect, but accepting it keeps the
    // native PlayStation handshake alive instead of failing at SET_FEATURE.
    return (profile == Profile::dualsense || profile == Profile::dualsense_edge) &&
           report_id == 0x08 && payload_size == 47;
  }

  std::size_t copy_feature_report(const EncodedReport &report,
                                  std::span<std::uint8_t> buffer) noexcept {
    if (report.size == 0 || report.size > MAX_REPORT_SIZE || buffer.empty()) {
      return 0;
    }
    if (buffer.size() >= report.size) {
      std::copy_n(report.data.begin(), report.size, buffer.begin());
      std::fill(buffer.begin() + report.size, buffer.end(), std::uint8_t {0});
      return report.size;
    }
    if (buffer.size() == report.size - 1) {
      std::copy_n(report.data.begin() + 1, report.size - 1, buffer.begin());
      return report.size - 1;
    }
    return 0;
  }

  std::array<std::uint8_t, 6> make_pairing_mac(
    std::span<const std::uint8_t> instance_id) noexcept {
    // FNV-1a over the complete identity. The generated serials share the
    // "APOLLO-HID-" prefix, so hashing only the first bytes would collide.
    std::uint64_t hash = 1469598103934665603ULL;
    for (const auto byte : instance_id) {
      hash ^= byte;
      hash *= 1099511628211ULL;
    }

    std::array<std::uint8_t, 6> mac {};
    for (std::size_t index = 0; index < mac.size(); ++index) {
      mac[index] = static_cast<std::uint8_t>((hash >> (8 * index)) & 0xFFU);
    }
    // Unicast + locally administered, as required for a virtual controller.
    mac[0] = static_cast<std::uint8_t>((mac[0] & 0xFCU) | 0x02U);
    return mac;
  }

  EncodedReport encode_dualsense(const GamepadState &state) {
    EncodedReport report {};
    report.report_id = DUALSENSE_REPORT_ID;
    report.data[0] = DUALSENSE_REPORT_ID;
    write_dualsense_state(report, state, false);
    report.size = DUALSENSE_REPORT_SIZE;
    return report;
  }

  EncodedReport encode_dualsense_edge(const GamepadState &state) {
    EncodedReport report {};
    report.report_id = DUALSENSE_REPORT_ID;
    report.data[0] = DUALSENSE_REPORT_ID;
    write_dualsense_state(report, state, true);
    report.size = DUALSENSE_REPORT_SIZE;
    return report;
  }

  EncodedReport encode_dualsense_bluetooth(const GamepadState &state) {
    const auto usb = encode_dualsense(state);

    EncodedReport report {};
    report.report_id = DUALSENSE_BT_REPORT_ID;
    report.data[0] = DUALSENSE_BT_REPORT_ID;
    report.data[1] = state.sequence_number;
    // The 63-byte common report starts at byte 2; the last four bytes are CRC.
    std::copy(usb.data.begin() + 1, usb.data.begin() + DUALSENSE_REPORT_SIZE,
              report.data.begin() + 2);
    const auto crc = playstation_crc32(
      PLAYSTATION_INPUT_CRC_SEED,
      std::span<const std::uint8_t>(report.data.data(), DUALSENSE_BT_REPORT_SIZE - 4));
    report.data[DUALSENSE_BT_REPORT_SIZE - 4] = static_cast<std::uint8_t>(crc & 0xFFU);
    report.data[DUALSENSE_BT_REPORT_SIZE - 3] = static_cast<std::uint8_t>((crc >> 8) & 0xFFU);
    report.data[DUALSENSE_BT_REPORT_SIZE - 2] = static_cast<std::uint8_t>((crc >> 16) & 0xFFU);
    report.data[DUALSENSE_BT_REPORT_SIZE - 1] = static_cast<std::uint8_t>((crc >> 24) & 0xFFU);
    report.size = DUALSENSE_BT_REPORT_SIZE;
    return report;
  }

  EncodedReport encode_dualsense_output(const DualSenseOutputState &state, bool bluetooth) {
    // Payload offsets match struct dualsense_output_report_common (47 bytes,
    // excluding the report ID and the trailing reserved area).
    std::array<std::uint8_t, 47> common {};

    std::uint8_t valid0 = 0;
    if (state.rumble) {
      valid0 |= 0x01;  // Compatible vibration (v1).
      valid0 |= 0x02;  // Haptics select; needed by recent firmware.
    }
    if (state.right_trigger) {
      valid0 |= 0x04;
    }
    if (state.left_trigger) {
      valid0 |= 0x08;
    }
    common[0] = valid0;

    std::uint8_t valid1 = 0;
    if (state.mic_led) {
      valid1 |= 0x01;
    }
    if (state.lightbar) {
      valid1 |= 0x04;
    }
    if (state.player_leds) {
      valid1 |= 0x10;
    }
    if (state.release_leds) {
      valid1 |= 0x08;  // Take the LEDs from the Bluetooth firmware.
    }
    common[1] = valid1;

    common[2] = state.high_frequency_rumble;
    common[3] = state.low_frequency_rumble;
    common[8] = state.mic_led_on ? 1 : 0;

    if (state.right_trigger) {
      common[10] = state.right_trigger_effect.mode;
      std::copy(state.right_trigger_effect.parameters.begin(),
                state.right_trigger_effect.parameters.end(),
                common.begin() + 11);
    }
    if (state.left_trigger) {
      common[21] = state.left_trigger_effect.mode;
      std::copy(state.left_trigger_effect.parameters.begin(),
                state.left_trigger_effect.parameters.end(),
                common.begin() + 22);
    }

    std::uint8_t valid2 = 0;
    if (state.led_brightness) {
      valid2 |= 0x01;
    }
    if (state.lightbar_setup) {
      valid2 |= 0x02;
    }
    if (state.rumble) {
      valid2 |= 0x04;  // Compatible vibration v2 (newer firmware).
    }
    common[38] = valid2;
    common[41] = state.lightbar_setup_value;
    common[42] = state.led_brightness_value;
    common[43] = static_cast<std::uint8_t>((state.player_leds_pattern & 0x1FU) |
                                           (state.player_leds_instant ? 0x20U : 0U));
    common[44] = state.red;
    common[45] = state.green;
    common[46] = state.blue;

    EncodedReport report {};
    if (!bluetooth) {
      report.report_id = DUALSENSE_OUTPUT_REPORT_ID;
      report.data[0] = DUALSENSE_OUTPUT_REPORT_ID;
      std::copy(common.begin(), common.end(), report.data.begin() + 1);
      report.size = ds5_output::usb_size;
      return report;
    }

    report.report_id = DUALSENSE_BT_OUTPUT_REPORT_ID;
    report.data[0] = DUALSENSE_BT_OUTPUT_REPORT_ID;
    report.data[1] = static_cast<std::uint8_t>((state.sequence & 0x0FU) << 4);
    report.data[2] = 0x10;  // Required Bluetooth tag.
    std::copy(common.begin(), common.end(), report.data.begin() + 3);
    const auto crc = playstation_crc32(
      PLAYSTATION_OUTPUT_CRC_SEED,
      std::span<const std::uint8_t>(report.data.data(), ds5_output::bt_crc));
    report.data[ds5_output::bt_crc] = static_cast<std::uint8_t>(crc & 0xFFU);
    report.data[ds5_output::bt_crc + 1] = static_cast<std::uint8_t>((crc >> 8) & 0xFFU);
    report.data[ds5_output::bt_crc + 2] = static_cast<std::uint8_t>((crc >> 16) & 0xFFU);
    report.data[ds5_output::bt_crc + 3] = static_cast<std::uint8_t>((crc >> 24) & 0xFFU);
    report.size = ds5_output::bt_size;
    return report;
  }

  EncodedReport encode_xbox_output(const XboxOutputState &state) {
    EncodedReport report {};
    report.report_id = XBOX_HID_OUTPUT_REPORT_ID;
    report.data[0] = XBOX_HID_OUTPUT_REPORT_ID;
    report.data[1] = state.low_frequency_rumble;
    report.data[2] = state.high_frequency_rumble;
    report.data[3] = state.left_trigger_rumble;
    report.data[4] = state.right_trigger_rumble;
    report.size = XBOX_HID_OUTPUT_REPORT_SIZE;
    return report;
  }

  EncodedReport encode_xbox_hid(const GamepadState &state) {
    EncodedReport report {};
    report.report_id = XBOX_HID_REPORT_ID;
    report.data[0] = XBOX_HID_REPORT_ID;
    report.data[1] = scale_axis(state.left_x);
    report.data[2] = scale_axis(state.left_y);
    report.data[3] = scale_axis(state.right_x);
    report.data[4] = scale_axis(state.right_y);
    report.data[5] = state.left_trigger;
    report.data[6] = state.right_trigger;
    write_common_dpad_and_buttons(report, state, false, 7);
    report.data[10] = static_cast<std::uint8_t>((state.battery_level & 0x0FU) |
                                                 (state.battery_cable ? 0x10U : 0U));
    report.size = XBOX_HID_REPORT_SIZE;
    return report;
  }

  EncodedReport encode_switch_pro(const GamepadState &state) {
    EncodedReport report {};
    report.report_id = SWITCH_PRO_REPORT_ID;
    report.data[0] = SWITCH_PRO_REPORT_ID;

    // Native Switch Pro full-state layout (USB/Bluetooth report 0x30):
    //   [ID][timer][battery/connection][buttons 3][left stick 3]
    //   [right stick 3][vibration][3 x (accel xyz + gyro xyz)]
    const auto stick12 = [](std::int16_t value) {
      const auto scaled = static_cast<std::int32_t>(value) / 16 + 2048;
      return static_cast<std::uint16_t>(std::clamp(scaled, 0, 4095));
    };
    const auto set_button = [&state](Button button) {
      return (state.buttons & static_cast<std::uint32_t>(button)) != 0;
    };

    report.data[1] = static_cast<std::uint8_t>(state.timestamp & 0xFFU);
    const auto battery = static_cast<std::uint8_t>(std::clamp<int>(state.battery_level, 0, 9) & 0x0FU);
    report.data[2] = static_cast<std::uint8_t>((battery << 4) | (state.battery_cable ? 0x01U : 0x00U));

    std::uint8_t right = 0;
    std::uint8_t shared = 0;
    std::uint8_t left = 0;
    const auto set = [](std::uint8_t &byte, std::uint8_t bit, bool value) {
      if (value) {
        byte = static_cast<std::uint8_t>(byte | bit);
      }
    };
    set(right, 0x01, set_button(Button::y));
    set(right, 0x02, set_button(Button::x));
    set(right, 0x04, set_button(Button::b));
    set(right, 0x08, set_button(Button::a));
    set(right, 0x40, set_button(Button::right_shoulder));
    set(right, 0x80, state.right_trigger > 0);
    set(shared, 0x01, set_button(Button::back));
    set(shared, 0x02, set_button(Button::start));
    set(shared, 0x04, set_button(Button::right_stick));
    set(shared, 0x08, set_button(Button::left_stick));
    set(shared, 0x10, set_button(Button::guide));
    set(shared, 0x20, set_button(Button::misc2));
    set(shared, 0x80, state.battery_cable);
    set(left, 0x01, set_button(Button::dpad_down));
    set(left, 0x02, set_button(Button::dpad_up));
    set(left, 0x04, set_button(Button::dpad_right));
    set(left, 0x08, set_button(Button::dpad_left));
    set(left, 0x40, set_button(Button::left_shoulder));
    set(left, 0x80, state.left_trigger > 0);
    report.data[3] = right;
    report.data[4] = shared;
    report.data[5] = left;

    const auto left_x = stick12(state.left_x);
    const auto left_y = stick12(state.left_y);
    const auto right_x = stick12(state.right_x);
    const auto right_y = stick12(state.right_y);
    report.data[6] = static_cast<std::uint8_t>(left_x & 0xFFU);
    report.data[7] = static_cast<std::uint8_t>(((left_x >> 8) & 0x0FU) | ((left_y & 0x0FU) << 4));
    report.data[8] = static_cast<std::uint8_t>((left_y >> 4) & 0xFFU);
    report.data[9] = static_cast<std::uint8_t>(right_x & 0xFFU);
    report.data[10] = static_cast<std::uint8_t>(((right_x >> 8) & 0x0FU) | ((right_y & 0x0FU) << 4));
    report.data[11] = static_cast<std::uint8_t>((right_y >> 4) & 0xFFU);
    report.data[12] = 0;

    for (std::size_t sample = 0; sample < 3; ++sample) {
      const auto base = 13 + sample * 12;
      write_le16(report, base, static_cast<std::uint16_t>(state.imu.accel_x));
      write_le16(report, base + 2, static_cast<std::uint16_t>(state.imu.accel_y));
      write_le16(report, base + 4, static_cast<std::uint16_t>(state.imu.accel_z));
      write_le16(report, base + 6, static_cast<std::uint16_t>(state.imu.gyro_x));
      write_le16(report, base + 8, static_cast<std::uint16_t>(state.imu.gyro_y));
      write_le16(report, base + 10, static_cast<std::uint16_t>(state.imu.gyro_z));
    }

    report.size = SWITCH_PRO_REPORT_SIZE;
    return report;
  }

  EncodedReport encode_steam(const GamepadState &state) {
    EncodedReport report {};
    report.report_id = STEAM_REPORT_ID;
    report.data[0] = STEAM_REPORT_ID;
    report.data[1] = scale_axis(state.left_x);
    report.data[2] = scale_axis(state.left_y);
    report.data[3] = scale_axis(state.right_x);
    report.data[4] = scale_axis(state.right_y);
    report.data[5] = state.left_trigger;
    report.data[6] = state.right_trigger;
    write_common_dpad_and_buttons(report, state, false, 7);
    report.data[10] = static_cast<std::uint8_t>((state.battery_level & 0x0FU) |
                                                 (state.battery_cable ? 0x10U : 0U));
    write_le16(report, 13, static_cast<std::uint16_t>(state.imu.gyro_x));
    write_le16(report, 15, static_cast<std::uint16_t>(state.imu.gyro_y));
    write_le16(report, 17, static_cast<std::uint16_t>(state.imu.gyro_z));
    write_le16(report, 19, static_cast<std::uint16_t>(state.imu.accel_x));
    write_le16(report, 21, static_cast<std::uint16_t>(state.imu.accel_y));
    write_le16(report, 23, static_cast<std::uint16_t>(state.imu.accel_z));
    report.data[33] = state.touchpad.packet_counter;
    report.data[34] = state.touchpad.points[0].active ? 0x00 : 0x80;
    report.data[35] = static_cast<std::uint8_t>(state.touchpad.points[0].x & 0xFFU);
    report.data[36] = static_cast<std::uint8_t>(
      ((state.touchpad.points[0].x >> 8) & 0x0FU) |
      ((state.touchpad.points[0].y & 0x0FU) << 4));
    report.data[37] = static_cast<std::uint8_t>((state.touchpad.points[0].y >> 4) & 0xFFU);
    report.size = STEAM_REPORT_SIZE;
    return report;
  }

  EncodedReport encode_report(Profile profile, const GamepadState &state) {
    switch (profile) {
      case Profile::dualshock4:
        return encode_dualshock4(state);
      case Profile::dualsense:
        return encode_dualsense(state);
      case Profile::dualsense_edge:
        return encode_dualsense_edge(state);
      case Profile::xbox_one:
      case Profile::xbox_series:
      case Profile::xbox_elite:
        return encode_xbox_hid(state);
      case Profile::switch_pro:
        return encode_switch_pro(state);
      case Profile::steam_controller:
      case Profile::steam_deck:
        return encode_steam(state);
      case Profile::generic:
      case Profile::xbox_360:
      default:
        return encode_generic_gamepad(state);
    }
  }

  // -----------------------------------------------------------------------
  // PlayStation CRC and trigger effects
  // -----------------------------------------------------------------------

  std::uint32_t playstation_crc32(std::uint8_t seed,
                                  std::span<const std::uint8_t> data) noexcept {
    std::uint32_t crc = crc32_update(0xFFFFFFFFU, std::span<const std::uint8_t>(&seed, 1));
    return ~crc32_update(crc, data);
  }

  AdaptiveTriggerMode adaptive_trigger_mode_from_raw(std::uint8_t mode) noexcept {
    switch (mode) {
      case 0x21:
        return AdaptiveTriggerMode::feedback;
      case 0x22:
        return AdaptiveTriggerMode::bow;
      case 0x23:
        return AdaptiveTriggerMode::galloping;
      case 0x25:
        return AdaptiveTriggerMode::weapon;
      case 0x26:
        return AdaptiveTriggerMode::vibration;
      case 0x27:
        return AdaptiveTriggerMode::machine;
      // Legacy/simple modes used by early firmware and synthetic tools.
      case 0x01:
        return AdaptiveTriggerMode::feedback;
      case 0x02:
        return AdaptiveTriggerMode::weapon;
      case 0x03:
      case 0x04:
        return AdaptiveTriggerMode::slope;
      default:
        return AdaptiveTriggerMode::none;
    }
  }

  std::uint8_t adaptive_trigger_mode_to_raw(AdaptiveTriggerMode mode) noexcept {
    switch (mode) {
      case AdaptiveTriggerMode::feedback:
        return 0x21;
      case AdaptiveTriggerMode::weapon:
        return 0x25;
      case AdaptiveTriggerMode::vibration:
        return 0x26;
      case AdaptiveTriggerMode::slope:
        return 0x03;
      case AdaptiveTriggerMode::bow:
        return 0x22;
      case AdaptiveTriggerMode::galloping:
        return 0x23;
      case AdaptiveTriggerMode::machine:
        return 0x27;
      case AdaptiveTriggerMode::none:
      default:
        return 0x05;
    }
  }

  std::uint8_t trigger_effect_strength(const TriggerEffect &effect) noexcept {
    switch (adaptive_trigger_mode_from_raw(effect.mode)) {
      case AdaptiveTriggerMode::feedback:
      case AdaptiveTriggerMode::vibration: {
        const std::uint16_t active = static_cast<std::uint16_t>(effect.parameters[0]) |
                                     (static_cast<std::uint16_t>(effect.parameters[1]) << 8);
        const std::uint32_t strengths =
          static_cast<std::uint32_t>(effect.parameters[2]) |
          (static_cast<std::uint32_t>(effect.parameters[3]) << 8) |
          (static_cast<std::uint32_t>(effect.parameters[4]) << 16) |
          (static_cast<std::uint32_t>(effect.parameters[5]) << 24);
        std::uint8_t maximum = 0;
        for (std::size_t index = 0; index < 10; ++index) {
          if ((active & (1U << index)) != 0) {
            const auto strength = static_cast<std::uint8_t>(((strengths >> (3 * index)) & 0x07U) + 1U);
            maximum = std::max(maximum, strength);
          }
        }
        return maximum;
      }
      case AdaptiveTriggerMode::weapon:
      case AdaptiveTriggerMode::bow:
        return static_cast<std::uint8_t>((effect.parameters[2] & 0x07U) + 1U);
      case AdaptiveTriggerMode::galloping:
        return static_cast<std::uint8_t>((effect.parameters[2] & 0x07U) + 1U);
      case AdaptiveTriggerMode::machine:
        return static_cast<std::uint8_t>(
          std::max(effect.parameters[2] & 0x07U, (effect.parameters[2] >> 3) & 0x07U) + 1U);
      case AdaptiveTriggerMode::none:
      case AdaptiveTriggerMode::slope:
      default:
        return 0;
    }
  }

  TriggerEffect make_trigger_effect_off() noexcept {
    TriggerEffect effect {};
    effect.mode = adaptive_trigger_mode_to_raw(AdaptiveTriggerMode::none);
    return effect;
  }

  TriggerEffect make_trigger_effect_feedback(std::uint8_t position,
                                             std::uint8_t strength) noexcept {
    TriggerEffect effect {};
    effect.mode = adaptive_trigger_mode_to_raw(AdaptiveTriggerMode::feedback);
    std::array<std::uint8_t, 10> strengths {};
    const auto start = clamp_zone(position);
    const auto value = clamp_strength(strength);
    for (std::size_t index = start; index < strengths.size(); ++index) {
      strengths[index] = value;
    }
    pack_trigger_zones(effect, strengths, 0);
    return effect;
  }

  TriggerEffect make_trigger_effect_weapon(std::uint8_t start_position,
                                           std::uint8_t end_position,
                                           std::uint8_t strength) noexcept {
    TriggerEffect effect {};
    effect.mode = adaptive_trigger_mode_to_raw(AdaptiveTriggerMode::weapon);
    const auto start = std::clamp<std::uint8_t>(start_position, 2, 7);
    const auto end = std::clamp<std::uint8_t>(end_position,
                                              static_cast<std::uint8_t>(start + 1),
                                              8);
    const auto zones = static_cast<std::uint16_t>((1U << start) | (1U << end));
    effect.parameters[0] = static_cast<std::uint8_t>(zones & 0xFFU);
    effect.parameters[1] = static_cast<std::uint8_t>((zones >> 8) & 0xFFU);
    effect.parameters[2] = static_cast<std::uint8_t>(clamp_strength(strength) - 1);
    return effect;
  }

  TriggerEffect make_trigger_effect_vibration(std::uint8_t position,
                                              std::uint8_t amplitude,
                                              std::uint8_t frequency) noexcept {
    TriggerEffect effect {};
    effect.mode = adaptive_trigger_mode_to_raw(AdaptiveTriggerMode::vibration);
    std::array<std::uint8_t, 10> strengths {};
    const auto start = clamp_zone(position);
    const auto value = clamp_strength(amplitude);
    for (std::size_t index = start; index < strengths.size(); ++index) {
      strengths[index] = value;
    }
    pack_trigger_zones(effect, strengths, frequency);
    return effect;
  }

  TriggerEffect make_trigger_effect_bow(std::uint8_t start_position,
                                        std::uint8_t end_position,
                                        std::uint8_t strength,
                                        std::uint8_t snap_force) noexcept {
    TriggerEffect effect {};
    effect.mode = adaptive_trigger_mode_to_raw(AdaptiveTriggerMode::bow);
    const auto start = std::clamp<std::uint8_t>(start_position, 1, 7);
    const auto end = std::clamp<std::uint8_t>(end_position,
                                              static_cast<std::uint8_t>(start + 1),
                                              8);
    const auto zones = static_cast<std::uint16_t>((1U << start) | (1U << end));
    effect.parameters[0] = static_cast<std::uint8_t>(zones & 0xFFU);
    effect.parameters[1] = static_cast<std::uint8_t>((zones >> 8) & 0xFFU);
    effect.parameters[2] = static_cast<std::uint8_t>(
      ((clamp_strength(strength) - 1) & 0x07U) |
      (((clamp_strength(snap_force) - 1) & 0x07U) << 3));
    return effect;
  }

  TriggerEffect make_trigger_effect_galloping(std::uint8_t start_position,
                                              std::uint8_t end_position,
                                              std::uint8_t first_foot,
                                              std::uint8_t second_foot,
                                              std::uint8_t frequency) noexcept {
    TriggerEffect effect {};
    effect.mode = adaptive_trigger_mode_to_raw(AdaptiveTriggerMode::galloping);
    const auto start = std::min<std::uint8_t>(start_position, 8);
    const auto end = std::clamp<std::uint8_t>(end_position,
                                              static_cast<std::uint8_t>(start + 1),
                                              9);
    const auto zones = static_cast<std::uint16_t>((1U << start) | (1U << end));
    effect.parameters[0] = static_cast<std::uint8_t>(zones & 0xFFU);
    effect.parameters[1] = static_cast<std::uint8_t>((zones >> 8) & 0xFFU);
    effect.parameters[2] = static_cast<std::uint8_t>(
      ((second_foot & 0x07U)) | ((first_foot & 0x07U) << 3));
    effect.parameters[3] = frequency;
    return effect;
  }

  TriggerEffect make_trigger_effect_machine(std::uint8_t start_position,
                                            std::uint8_t end_position,
                                            std::uint8_t strength_a,
                                            std::uint8_t strength_b,
                                            std::uint8_t frequency,
                                            std::uint8_t period) noexcept {
    TriggerEffect effect {};
    effect.mode = adaptive_trigger_mode_to_raw(AdaptiveTriggerMode::machine);
    const auto start = std::clamp<std::uint8_t>(start_position, 1, 8);
    const auto end = std::clamp<std::uint8_t>(end_position,
                                              static_cast<std::uint8_t>(start + 1),
                                              9);
    const auto zones = static_cast<std::uint16_t>((1U << start) | (1U << end));
    effect.parameters[0] = static_cast<std::uint8_t>(zones & 0xFFU);
    effect.parameters[1] = static_cast<std::uint8_t>((zones >> 8) & 0xFFU);
    effect.parameters[2] = static_cast<std::uint8_t>((strength_a & 0x07U) |
                                                     ((strength_b & 0x07U) << 3));
    effect.parameters[3] = frequency;
    effect.parameters[4] = period;
    return effect;
  }

  // -----------------------------------------------------------------------
  // Feedback decoders
  // -----------------------------------------------------------------------

  std::optional<Feedback> parse_dualshock4_output(std::span<const std::uint8_t> payload) {
    // USB output report 0x05, payload excluding the report ID:
    //   0 valid_flag0, 1 valid_flag1, 2 reserved,
    //   3 motor_right, 4 motor_left, 5 red, 6 green, 7 blue,
    //   8 blink_on, 9 blink_off, ...
    // See drivers/hid/hid-playstation.c (struct dualshock4_output_report_common).
    if (payload.size() < 8) {
      return std::nullopt;
    }

    Feedback feedback {};
    feedback.high_frequency_rumble = payload[3];
    feedback.low_frequency_rumble = payload[4];
    // Only VALID_FLAG0_RUMBLE enables the motors. VALID_FLAG0_LED (bit 1)
    // must not turn an LED-only report into a rumble update; otherwise a
    // lightbar change would forward a zero rumble and stop an active effect.
    feedback.rumble = (payload[0] & 0x01U) != 0;
    feedback.red = payload[5];
    feedback.green = payload[6];
    feedback.blue = payload[7];
    feedback.lightbar = (payload[0] & 0x02U) != 0;  // DS4_OUTPUT_VALID_FLAG0_LED
    return feedback;
  }

  std::optional<Feedback> parse_dualsense_output(std::span<const std::uint8_t> payload) {
    if (payload.size() < 4) {
      return std::nullopt;
    }

    Feedback feedback {};
    const auto valid0 = payload[0];
    const auto valid1 = payload[1];
    const auto valid2 = payload.size() >= 39 ? payload[38] : std::uint8_t {0};

    feedback.high_frequency_rumble = payload[2];
    feedback.low_frequency_rumble = payload[3];
    // Compatible vibration v1 is gated by valid_flag0 and the newer v2 by
    // valid_flag2. Games use either form; both carry the same motor bytes.
    feedback.rumble = (valid0 & 0x03U) != 0 || (valid2 & 0x04U) != 0;

    if ((valid1 & 0x01U) != 0 && payload.size() >= 9) {  // MIC_MUTE_LED_CONTROL_ENABLE
      feedback.mic_led_valid = true;
      feedback.mic_led = payload[8] != 0;
    }

    if ((valid1 & 0x04U) != 0 && payload.size() >= 47) {  // LIGHTBAR_CONTROL_ENABLE
      feedback.red = payload[44];
      feedback.green = payload[45];
      feedback.blue = payload[46];
      feedback.lightbar = true;
    }

    if ((valid1 & 0x10U) != 0 && payload.size() >= 44) {  // PLAYER_INDICATOR_CONTROL_ENABLE
      feedback.player_leds = payload[43] & 0x1FU;
      feedback.player_leds_valid = true;
      feedback.player_leds_instant = (payload[43] & 0x20U) != 0;
    }

    if (payload.size() >= 39) {
      if ((valid2 & 0x01U) != 0 && payload.size() >= 43) {  // LED_BRIGHTNESS_CONTROL_ENABLE
        feedback.led_brightness_valid = true;
        feedback.led_brightness = payload[42];
      }
      if ((valid2 & 0x02U) != 0 && payload.size() >= 42) {  // LIGHTBAR_SETUP_CONTROL_ENABLE
        feedback.lightbar_setup_valid = true;
        feedback.lightbar_setup = payload[41];
      }
    }

    if ((valid0 & 0x04U) != 0 && payload.size() >= 21) {  // RIGHT_TRIGGER_MOTOR_ENABLE
      feedback.right_trigger_effect.mode = payload[10];
      std::copy_n(payload.begin() + 11,
                  feedback.right_trigger_effect.parameters.size(),
                  feedback.right_trigger_effect.parameters.begin());
      feedback.trigger_valid_flags |= 0x04U;
    }
    if ((valid0 & 0x08U) != 0 && payload.size() >= 32) {  // LEFT_TRIGGER_MOTOR_ENABLE
      feedback.left_trigger_effect.mode = payload[21];
      std::copy_n(payload.begin() + 22,
                  feedback.left_trigger_effect.parameters.size(),
                  feedback.left_trigger_effect.parameters.begin());
      feedback.trigger_valid_flags |= 0x08U;
    }

    const auto &primary = feedback.right_trigger_effect.active()
                            ? feedback.right_trigger_effect
                            : feedback.left_trigger_effect;
    feedback.trigger_mode = adaptive_trigger_mode_from_raw(primary.mode);
    feedback.trigger_strength = trigger_effect_strength(primary);

    return feedback;
  }

  std::optional<Feedback> parse_xbox_output(std::span<const std::uint8_t> payload) {
    if (payload.size() < 2) {
      return std::nullopt;
    }

    Feedback feedback {};
    feedback.low_frequency_rumble = payload[0];
    feedback.high_frequency_rumble = payload[1];
    feedback.rumble = true;
    if (payload.size() > 2) {
      feedback.left_trigger_rumble = payload[2];
    }
    if (payload.size() > 3) {
      feedback.right_trigger_rumble = payload[3];
    }
    return feedback;
  }

  std::optional<Feedback> parse_switch_pro_output(std::span<const std::uint8_t> payload) {
    // Native output 0x01/0x10 payload:
    //   [packet][left rumble 4][right rumble 4][subcommand + data]
    // Rumble blocks are encoded (HF frequency/amplitude, LF frequency/amplitude).
    if (payload.size() < 9) {
      return std::nullopt;
    }

    Feedback feedback {};
    const auto high = payload[2];  // left HF amplitude, 0..0xC8
    const auto low = payload[4];   // left LF amplitude, 0x40..0x72
    feedback.high_frequency_rumble = static_cast<std::uint8_t>(
      std::clamp<int>((static_cast<int>(high) * 255) / 0xC8, 0, 255));
    feedback.low_frequency_rumble = static_cast<std::uint8_t>(
      std::clamp<int>((static_cast<int>(low) - 0x40) * 255 / (0x72 - 0x40), 0, 255));
    // The rumble block is always present in a complete 0x01/0x10 output
    // report. A neutral block (0x00, 0x40) is an explicit stop, not the
    // absence of feedback.
    feedback.rumble = true;
    if (payload.size() > 10 && payload[9] == 0x30) {
      feedback.player_leds = payload[10];
      feedback.player_leds_valid = true;
    }
    return feedback;
  }

  std::optional<Feedback> parse_steam_output(std::span<const std::uint8_t> payload) {
    if (payload.size() < 2) {
      return std::nullopt;
    }

    Feedback feedback {};
    feedback.low_frequency_rumble = payload[0];
    feedback.high_frequency_rumble = payload[1];
    feedback.rumble = true;
    if (payload.size() > 4) {
      feedback.red = payload[2];
      feedback.green = payload[3];
      feedback.blue = payload[4];
      feedback.lightbar = true;
    }
    if (payload.size() > 5) {
      feedback.player_leds = payload[5];
      feedback.player_leds_valid = true;
    }
    return feedback;
  }

  std::optional<Feedback> parse_feedback(Profile profile, std::span<const std::uint8_t> payload) {
    switch (profile) {
      case Profile::dualshock4:
        return parse_dualshock4_output(payload);
      case Profile::dualsense:
      case Profile::dualsense_edge:
        return parse_dualsense_output(payload);
      case Profile::xbox_one:
      case Profile::xbox_series:
      case Profile::xbox_elite:
        return parse_xbox_output(payload);
      case Profile::switch_pro:
        return parse_switch_pro_output(payload);
      case Profile::steam_controller:
      case Profile::steam_deck:
        return parse_steam_output(payload);
      case Profile::generic:
      case Profile::xbox_360:
      default:
        return std::nullopt;
    }
  }

}  // namespace apollo::hid
