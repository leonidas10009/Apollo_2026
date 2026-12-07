/**
 * @file src/core/switch_pro.cpp
 * @brief Portable Switch Pro encoder and subcommand responder.
 */
#include <apollo/hid/switch_pro.hpp>

#include <algorithm>
#include <array>
#include <cstring>

namespace apollo::hid {
  namespace {

    /// Pack two 12-bit calibration values into the Switch three-byte format.
    void pack12(std::uint8_t *output, std::uint16_t first, std::uint16_t second) {
      output[0] = static_cast<std::uint8_t>(first & 0xFFU);
      output[1] = static_cast<std::uint8_t>(((first >> 8) & 0x0FU) | ((second & 0x0FU) << 4));
      output[2] = static_cast<std::uint8_t>((second >> 4) & 0xFFU);
    }

    /// Build the 9-byte factory/user stick calibration block.
    std::array<std::uint8_t, 9> make_stick_calibration(bool right) {
      constexpr std::uint16_t center = 2048;
      constexpr std::uint16_t extent = 2047;
      std::array<std::uint8_t, 9> block {};
      if (right) {
        pack12(&block[0], center, center);  // X/Y center
        pack12(&block[3], extent, extent);  // X/Y min below center
        pack12(&block[6], extent, extent);  // X/Y max above center
      } else {
        pack12(&block[0], extent, extent);  // X/Y max above center
        pack12(&block[3], center, center);  // X/Y center
        pack12(&block[6], extent, extent);  // X/Y min below center
      }
      return block;
    }

    /// Write a little-endian 16-bit value.
    void write16(std::uint8_t *output, std::uint16_t value) {
      output[0] = static_cast<std::uint8_t>(value & 0xFFU);
      output[1] = static_cast<std::uint8_t>((value >> 8) & 0xFFU);
    }

    /// Write a little-endian 32-bit value.
    void write32(std::uint8_t *output, std::uint32_t value) {
      output[0] = static_cast<std::uint8_t>(value & 0xFFU);
      output[1] = static_cast<std::uint8_t>((value >> 8) & 0xFFU);
      output[2] = static_cast<std::uint8_t>((value >> 16) & 0xFFU);
      output[3] = static_cast<std::uint8_t>((value >> 24) & 0xFFU);
    }

  }  // namespace

  SwitchProController::SwitchProController(std::array<std::uint8_t, 6> mac) noexcept : mac_(mac) {
    if (std::all_of(mac_.begin(), mac_.end(), [](std::uint8_t value) { return value == 0; })) {
      mac_ = {0x02, 0x00, 0x00, 0x00, 0x00, 0x01};
    }
    mac_[0] = static_cast<std::uint8_t>((mac_[0] & 0xFCU) | 0x02U);
  }

  EncodedReport SwitchProController::encode_state(const GamepadState &state) {
    last_state_ = state;
    last_state_.timestamp = static_cast<std::uint16_t>(++timer_);
    return encode_switch_pro(last_state_);
  }

  std::optional<EncodedReport> SwitchProController::handle_output(const OutputEvent &event) {
    if (event.report_id == SWITCH_PRO_RUMBLE_REPORT_ID) {
      // Rumble-only packet; playback is handled from parse_feedback by the host.
      return std::nullopt;
    }

    if (event.report_id == SWITCH_PRO_PROPRIETARY_REPORT_ID) {
      if (event.report_size == 0) {
        return std::nullopt;
      }
      return make_command_ack(event.report[0]);
    }

    if (event.report_id != SWITCH_PRO_OUTPUT_REPORT_ID || event.report_size < 10) {
      return std::nullopt;
    }

    const auto subcommand = event.report[9];
    const auto data = std::span<const std::uint8_t>(event.report + 10, event.report_size - 10);

    switch (subcommand) {
      case 0x01:  // Bluetooth manual pairing
      case 0x06:  // Set HCI state
      case 0x03:  // Set input report mode
      case 0x38:  // Set home LED
      case 0x40:  // Enable IMU
      case 0x41:  // Set IMU sensitivity
      case 0x48:  // Enable vibration
        if (subcommand == 0x03 && !data.empty()) {
          input_mode_ = data[0];
        }
        if (subcommand == 0x40 && !data.empty()) {
          imu_enabled_ = data[0] != 0;
        }
        if (subcommand == 0x48 && !data.empty()) {
          vibration_enabled_ = data[0] != 0;
        }
        return make_subcommand_reply(subcommand, {});
      case 0x02: {  // Request device info
        std::array<std::uint8_t, 12> info {};
        info[0] = 0x03;  // firmware major
        info[1] = 0x00;  // firmware minor
        info[2] = 0x03;  // device type: Pro Controller
        std::memcpy(&info[4], mac_.data(), mac_.size());
        return make_subcommand_reply(subcommand, info);
      }
      case 0x10: {  // SPI flash read
        if (data.size() < 5) {
          return make_subcommand_reply(subcommand, {});
        }
        const auto address = static_cast<std::uint32_t>(data[0]) |
                             (static_cast<std::uint32_t>(data[1]) << 8) |
                             (static_cast<std::uint32_t>(data[2]) << 16) |
                             (static_cast<std::uint32_t>(data[3]) << 24);
        const auto length = data[4];
        std::array<std::uint8_t, 34> reply {};
        write32(&reply[0], address);
        reply[4] = length;
        const auto payload = read_spi(address, length);
        const auto count = std::min<std::size_t>(payload.size(), reply.size() - 5);
        std::memcpy(&reply[5], payload.data(), count);
        return make_subcommand_reply(subcommand, reply);
      }
      case 0x30:  // Set player lights
        if (!data.empty()) {
          player_leds_ = data[0];
        }
        return make_subcommand_reply(subcommand, {});
      default:
        // The controller ACKs unknown subcommands so host initialization does
        // not stall; unsupported data reads return zero-filled payloads.
        return make_subcommand_reply(subcommand, {});
    }
  }

  EncodedReport SwitchProController::make_subcommand_reply(std::uint8_t subcommand,
                                                           std::span<const std::uint8_t> data) {
    auto report = encode_state(last_state_);
    report.report_id = SWITCH_PRO_SUBCOMMAND_REPORT_ID;
    report.data[0] = SWITCH_PRO_SUBCOMMAND_REPORT_ID;
    report.data[12] = 0;
    report.data[13] = 0x80;  // ACK
    report.data[14] = subcommand;
    const auto count = std::min<std::size_t>(data.size(), 34);
    if (count > 0) {
      std::memcpy(&report.data[15], data.data(), count);
    }
    report.size = SWITCH_PRO_SUBCOMMAND_REPORT_SIZE;
    return report;
  }

  EncodedReport SwitchProController::make_command_ack(std::uint8_t command) {
    EncodedReport report {};
    report.report_id = SWITCH_PRO_COMMAND_ACK_REPORT_ID;
    report.data[0] = SWITCH_PRO_COMMAND_ACK_REPORT_ID;
    report.data[1] = command;
    report.size = SWITCH_PRO_COMMAND_ACK_REPORT_SIZE;
    return report;
  }

  std::array<std::uint8_t, 34> SwitchProController::read_spi(std::uint32_t address,
                                                             std::uint8_t length) const {
    std::array<std::uint8_t, 34> result {};
    (void)length;

    const auto copy = [&result](std::size_t offset, std::span<const std::uint8_t> source) {
      const auto available = result.size() - std::min(offset, result.size());
      const auto copy_count = std::min(source.size(), available);
      std::memcpy(&result[offset], source.data(), copy_count);
    };

    if (address == 0x603D) {
      const auto left = make_stick_calibration(false);
      const auto right = make_stick_calibration(true);
      copy(0, left);
      copy(9, right);
    } else if (address == 0x8010) {
      const auto left = make_stick_calibration(false);
      const auto right = make_stick_calibration(true);
      result[0] = 0xB2;
      result[1] = 0xA1;
      copy(2, left);
      result[11] = 0xB2;
      result[12] = 0xA1;
      copy(13, right);
    } else if (address == 0x6020) {
      // Accel raw/coeff and gyro raw/coeff, three axes each.
      constexpr std::uint16_t accel_coeff = 16384;
      constexpr std::uint16_t gyro_coeff = 13371;
      for (std::size_t axis = 0; axis < 3; ++axis) {
        write16(&result[axis * 2], 0);
        write16(&result[6 + axis * 2], accel_coeff);
        write16(&result[12 + axis * 2], 0);
        write16(&result[18 + axis * 2], gyro_coeff);
      }
    } else if (address == 0x8026) {
      // No user IMU calibration; the magic value is intentionally absent.
      result.fill(0);
    }

    return result;
  }

}  // namespace apollo::hid
