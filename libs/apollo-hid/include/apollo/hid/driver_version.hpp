/**
 * @file include/apollo/hid/driver_version.hpp
 * @brief Non-invasive installed-driver version probing on Windows.
 *
 * Reading the PnP driver version does not open the control interface. That
 * matters for driver 0.1.0.5, whose EvtFileCleanup removes every controller
 * when any client handle closes.
 */
#pragma once

#ifdef _WIN32

  #include <optional>
  #include <string>
  #include <string_view>

namespace apollo::hid {

  /**
   * @brief Parsed Windows driver version.
   */
  struct DriverVersion {
    int major = 0;  ///< Major version.
    int minor = 0;  ///< Minor version.
    int patch = 0;  ///< Patch version.
    int build = 0;  ///< Build version.
  };

  /// Minimum driver build with protocol 2 and per-file cleanup.
  inline constexpr DriverVersion MINIMUM_DRIVER_VERSION {0, 1, 0, 6};

  /**
   * @brief Parse a version substring from a Windows driver version string.
   *
   * @param text Version text such as "0.1.0.6" or "11/21/2026,0.1.0.6".
   * @return Parsed version, or std::nullopt when no version is present.
   */
  std::optional<DriverVersion> parse_driver_version(std::wstring_view text);

  /**
   * @brief Format a driver version for diagnostics.
   *
   * @param version Parsed version.
   * @return Dotted version string.
   */
  std::string format_driver_version(const DriverVersion &version);

  /**
   * @brief Check whether a driver version supports protocol 2.
   *
   * @param version Parsed version.
   * @return True when the driver has protocol 2 and per-file cleanup.
   */
  bool supports_current_protocol(const DriverVersion &version);

  /**
   * @brief Read the installed driver version from the PnP device property.
   *
   * @return Installed version, or std::nullopt when it cannot be read.
   */
  std::optional<DriverVersion> installed_driver_version();

}  // namespace apollo::hid

#endif
