/**
 * @file include/apollo/hid/profile.hpp
 * @brief Profile metadata shared by the client and the driver.
 */
#pragma once

#include "protocol.hpp"

#include <optional>
#include <span>
#include <string_view>

namespace apollo::hid {

  /**
   * @brief Static description of an implemented virtual controller profile.
   *
   * A profile is only listed by supported_profiles() when its HID report
   * descriptor is available in this build. Target profiles without a
   * descriptor are intentionally omitted until they are implemented.
   */
  /**
   * @brief One HID report format declared by a profile descriptor.
   */
  struct ReportFormat {
    std::uint8_t report_id {};  ///< HID report ID.
    std::uint32_t size {};  ///< Complete report size, including the report ID.
  };

  struct ProfileInfo {
    Profile profile;  ///< Stable profile identifier.
    std::string_view name;  ///< Canonical configuration name.
    std::uint16_t vendor_id;  ///< HID vendor ID.
    std::uint16_t product_id;  ///< HID product ID.
    std::uint16_t version;  ///< HID device version.
    std::span<const std::uint8_t> report_descriptor;  ///< HID report descriptor.
    Capability capabilities;  ///< Capabilities exposed by this profile.
    std::uint8_t input_report_id;  ///< HID report ID of the main input report.
    std::uint32_t input_report_size;  ///< Bytes including the report ID.
    std::uint8_t output_report_id;  ///< Main output report ID, 0 when absent.
    std::uint32_t output_report_size;  ///< Bytes including the report ID, 0 when absent.
    std::span<const ReportFormat> extra_input_reports {};  ///< Additional input reports.
    std::span<const ReportFormat> extra_output_reports {};  ///< Additional output reports.
  };

  /**
   * @brief Check whether an encoded input report matches a profile.
   *
   * The check is deliberately strict: the driver rejects reports whose length
   * or report ID do not match the descriptor it exposed. That prevents a buggy
   * or malicious client from feeding inconsistent HID frames to VHF.
   *
   * @param info Profile metadata.
   * @param report_id Report ID supplied by the client.
   * @param report Complete report, including the report ID.
   * @return True when the report is valid for the profile.
   */
  inline bool is_valid_input_report(const ProfileInfo &info,
                                    std::uint32_t report_id,
                                    std::span<const std::uint8_t> report) noexcept {
    if (info.input_report_size != 0 && !report.empty() &&
        report.size() == info.input_report_size &&
        report_id == info.input_report_id &&
        report[0] == info.input_report_id) {
      return true;
    }
    for (const auto &format : info.extra_input_reports) {
      if (!report.empty() && report.size() == format.size &&
          report_id == format.report_id && report[0] == format.report_id) {
        return true;
      }
    }
    return false;
  }

  /**
   * @brief Size of a declared output report, or 0 when the ID is unknown.
   *
   * @param info Profile metadata.
   * @param report_id HID report ID.
   * @return Complete report size including the report ID.
   */
  inline std::uint32_t output_report_size_for(const ProfileInfo &info,
                                              std::uint32_t report_id) noexcept {
    if (report_id == info.output_report_id) {
      return info.output_report_size;
    }
    for (const auto &format : info.extra_output_reports) {
      if (format.report_id == report_id) {
        return format.size;
      }
    }
    return 0;
  }

  /**
   * @brief Check whether an encoded output report matches one declared format.
   *
   * @param info Profile metadata.
   * @param report_id HID report ID.
   * @param report Complete output report, including the report ID.
   * @return True when the ID and size are declared by the profile.
   */
  inline bool is_valid_output_report(const ProfileInfo &info,
                                     std::uint32_t report_id,
                                     std::span<const std::uint8_t> report) noexcept {
    if (report.empty() || report_id == 0 || report[0] != report_id) {
      return false;
    }
    return output_report_size_for(info, report_id) == report.size();
  }

  /**
   * @brief Look up metadata for an implemented profile.
   *
   * @param profile Profile identifier.
   * @return Metadata, or nullptr when the profile is not implemented.
   */
  const ProfileInfo *profile_info(Profile profile);

  /**
   * @brief List the profiles implemented in this build.
   *
   * @return Stable span of profile metadata.
   */
  std::span<const ProfileInfo> supported_profiles();

  /**
   * @brief Convert a configuration name or alias to a profile.
   *
   * Names are case-insensitive. Aliases such as "ds5" and "x360" are accepted.
   *
   * @param name Profile name.
   * @return Profile identifier, or std::nullopt when unknown.
   */
  std::optional<Profile> profile_from_string(std::string_view name);

  /**
   * @brief Get the canonical configuration name for a profile.
   *
   * @param profile Profile identifier.
   * @return Canonical name, or "unknown".
   */
  std::string_view profile_name(Profile profile);

}  // namespace apollo::hid
