/**
 * @file include/apollo/hid/switch_pro.hpp
 * @brief Portable Nintendo Switch Pro protocol responder.
 *
 * The VHF driver is protocol-agnostic: it forwards input reports and queues
 * output reports. A Switch Pro host (SDL, Steam, a game) expects the virtual
 * controller to answer subcommands and SPI reads, so this class implements the
 * controller firmware side in portable code. The Apollo host feeds output
 * reports here and submits the returned 0x21/0x81 replies.
 */
#pragma once

#include "report.hpp"

#include <array>
#include <cstdint>
#include <optional>
#include <span>

namespace apollo::hid {

  /**
   * @brief Switch Pro controller state machine and report encoder.
   */
  class SwitchProController {
  public:
    /// Create a controller with a locally administered MAC address.
    explicit SwitchProController(std::array<std::uint8_t, 6> mac = {}) noexcept;

    /**
     * @brief Encode the next 0x30 full-state input report.
     *
     * The timer byte advances on every call, matching the real controller.
     *
     * @param state Current gamepad state.
     * @return 64-byte report 0x30.
     */
    EncodedReport encode_state(const GamepadState &state);

    /**
     * @brief Handle one output report from the host.
     *
     * Output 0x01 (rumble + subcommand) and 0x80 (USB proprietary) produce a
     * 0x21 or 0x81 input reply. Output 0x10 only updates rumble state.
     *
     * @param event Driver output event, including its report ID.
     * @return Reply report to submit, or std::nullopt when no reply is needed.
     */
    std::optional<EncodedReport> handle_output(const OutputEvent &event);

    /// Last player-LED pattern requested by the host.
    std::uint8_t player_leds() const noexcept { return player_leds_; }

  private:
    EncodedReport make_subcommand_reply(std::uint8_t subcommand,
                                        std::span<const std::uint8_t> data);
    EncodedReport make_command_ack(std::uint8_t command);
    std::array<std::uint8_t, 34> read_spi(std::uint32_t address, std::uint8_t length) const;

    std::array<std::uint8_t, 6> mac_ {};
    GamepadState last_state_ {};
    std::uint8_t timer_ {};
    std::uint8_t command_number_ {};
    std::uint8_t input_mode_ { SWITCH_PRO_REPORT_ID };
    std::uint8_t player_leds_ {};
    bool imu_enabled_ { true };
    bool vibration_enabled_ { true };
  };

}  // namespace apollo::hid
